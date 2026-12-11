/* Build-time constant initialization: stage 0 (bake.h, docs/bake.md).

   Stage 0 is a program that loads the files with marks and writes each
   marked constant with Marshal.dump, and its frozen? flags. The driver
   compiles it with this compiler (--bake-stage0), runs it, and keeps the
   bytes for codegen. The results are cached by the C of stage 0, the
   inputs, the compiler and the options. */
#include "bake.h"
#include "sha256.h"
#include "node_table.h"
#include <errno.h>
#include <glob.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct { char *p; size_t len, cap; } BkBuf;

static void bb_putn(BkBuf *b, const char *s, size_t n) {
  if (b->len + n + 1 > b->cap) {
    b->cap = (b->len + n + 1) * 2;
    b->p = realloc(b->p, b->cap);
    if (!b->p) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  }
  memcpy(b->p + b->len, s, n);
  b->len += n;
  b->p[b->len] = '\0';
}
static void bb_puts(BkBuf *b, const char *s) { bb_putn(b, s, strlen(s)); }
static void bb_printf(BkBuf *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static void bb_printf(BkBuf *b, const char *fmt, ...) {
  char tmp[8192];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
  va_end(ap);
  if (n >= (int)sizeof tmp) n = (int)sizeof tmp - 1;
  bb_putn(b, tmp, (size_t)n);
}
/* s as a C string literal, or (q '\'') a Ruby single-quoted one */
static void bb_q(BkBuf *b, const char *s, char q) {
  bb_putn(b, &q, 1);
  for (; *s; s++) {
    if (*s == q || *s == '\\') bb_puts(b, "\\");
    bb_putn(b, s, 1);
  }
  bb_putn(b, &q, 1);
}
static void bb_quoted(BkBuf *b, const char *s) { bb_q(b, s, '"'); }
/* s quoted for sh */
static void bb_shq(BkBuf *b, const char *s) {
  bb_puts(b, "'");
  for (; *s; s++) {
    if (*s == '\'') bb_puts(b, "'\\''");
    else bb_putn(b, s, 1);
  }
  bb_puts(b, "'");
}

static unsigned char *bk_read(const char *path, size_t *len) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  BkBuf b = {0};
  char tmp[65536];
  size_t r;
  while ((r = fread(tmp, 1, sizeof tmp, f)) > 0) bb_putn(&b, tmp, r);
  fclose(f);
  if (!b.p) bb_puts(&b, "");
  *len = b.len;
  return (unsigned char *)b.p;
}

static int bk_write(const char *path, const void *p, size_t n) {
  FILE *f = fopen(path, "wb");
  if (!f) return 0;
  int ok = fwrite(p, 1, n, f) == n;
  return fclose(f) == 0 && ok;
}

static void bk_mkdirs(const char *dir) {
  char tmp[PATH_MAX];
  snprintf(tmp, sizeof tmp, "%s", dir);
  for (char *s = tmp + 1; *s; s++)
    if (*s == '/') { *s = '\0'; mkdir(tmp, 0777); *s = '/'; }
  mkdir(tmp, 0777);
}

/* The directory of the work of stage 0: under the cache root of
   --incremental (SPINEL_CACHE_DIR, XDG_CACHE_HOME, HOME), else TMPDIR */
static void bk_root(char *out, size_t sz) {
  const char *e;
  if ((e = getenv("SPINEL_CACHE_DIR")) && *e) snprintf(out, sz, "%s/bake", e);
  else if ((e = getenv("XDG_CACHE_HOME")) && *e) snprintf(out, sz, "%s/spinel/bake", e);
  else if ((e = getenv("HOME")) && *e) snprintf(out, sz, "%s/.cache/spinel/bake", e);
  else snprintf(out, sz, "%s/spinel-bake", (e = getenv("TMPDIR")) && *e ? e : "/tmp");
}

/* The directory a relative --bake-input names its files from: the entry's */
static void bk_base(const char *source, char *out, size_t sz) {
  char *abs = realpath(source, NULL);
  snprintf(out, sz, "%s", abs ? abs : source);
  free(abs);
  char *sl = strrchr(out, '/');
  if (sl) *sl = '\0';
  else snprintf(out, sz, ".");
}

/* Run cmd under sh; its stdout and stderr into out. The exit status. */
static int bk_run(const char *cmd, BkBuf *out) {
  BkBuf full = {0};
  bb_puts(&full, cmd);
  bb_puts(&full, " 2>&1");
  FILE *p = popen(full.p, "r");
  free(full.p);
  if (!p) return -1;
  char tmp[4096];
  size_t r;
  while ((r = fread(tmp, 1, sizeof tmp, p)) > 0) bb_putn(out, tmp, r);
  if (!out->p) bb_puts(out, "");
  int st = pclose(p);
  return st;
}

static void bk_log(const char *what, const char *text) {
  for (const char *s = text; s && *s;) {
    const char *nl = strchr(s, '\n');
    size_t n = nl ? (size_t)(nl - s) : strlen(s);
    fprintf(stderr, "spinel: %s: %.*s\n", what, (int)n, s);
    s = nl ? nl + 1 : s + n;
  }
}

/* The options of a compile of stage 0 */
static void bk_stage0_opts(BkBuf *b, const char *base, const char *int_overflow, const char *cc_cmd) {
  /* (-g: a backtrace has the program's lines) */
  bb_puts(b, " --bake-stage0 -g --int-overflow=");
  bb_shq(b, int_overflow);
  bb_puts(b, " --cc=");
  bb_shq(b, cc_cmd);
  for (int i = 0; i < g_bake_nallow; i++) { bb_puts(b, " --bake-allow="); bb_shq(b, g_bake_allow[i]); }
  /* (stage 0's entry is in the work directory: a relative glob goes from
     the entry's directory) */
  for (int i = 0; i < g_bake_ninputs; i++) {
    char pat[PATH_MAX * 2];
    int rel = g_bake_inputs[i][0] != '/';
    snprintf(pat, sizeof pat, "%s%s%s", rel ? base : "", rel ? "/" : "", g_bake_inputs[i]);
    /* (the guard matches a file's real path: the glob's directory is real too) */
    char *sl = strrchr(pat, '/'), dirreal[PATH_MAX];
    if (sl && sl != pat) {
      *sl = '\0';
      if (realpath(pat, dirreal)) { *sl = '/'; snprintf(pat, sizeof pat, "%s%s", dirreal, strrchr(g_bake_inputs[i], '/') ? strrchr(g_bake_inputs[i], '/') : sl); }
      else *sl = '/';
    }
    bb_puts(b, " --bake-input=");
    bb_shq(b, pat);
  }
}

static void bk_hash_file(Sha256 *s, const char *path) {
  size_t n = 0;
  unsigned char *d = bk_read(path, &n);
  sha256_update(s, path, strlen(path) + 1);
  if (d) sha256_update(s, d, n);
  sha256_update(s, "\n--\n", 4);
  free(d);
}

/* Read the results of a run in dir into the marks; 0 when one is missing */
static int bk_load(const char *dir) {
  for (int i = 0; i < g_nbake; i++) {
    char p[PATH_MAX];
    size_t n = 0, fn = 0;
    snprintf(p, sizeof p, "%s/%d.marshal", dir, i);
    unsigned char *d = bk_read(p, &n);
    snprintf(p, sizeof p, "%s/%d.frozen", dir, i);
    unsigned char *f = bk_read(p, &fn);
    if (!d || !f) { free(d); free(f); return 0; }
    free(g_bake[i].data);
    free(g_bake[i].frozen);
    g_bake[i].data = d;
    g_bake[i].len = n;
    g_bake[i].frozen = (char *)f;
  }
  return 1;
}

/* A failed run of stage 0. A guard's SecurityError (bake_stage0_guards) is
   told at the line of the program that raised it, with the constant marked
   last above that line; another failure as stage 0 printed it. Paths under
   the current directory are shown from it. */
static void bk_report_failure(const char *log) {
  char cwd[PATH_MAX];
  size_t cl = getcwd(cwd, sizeof cwd) ? strlen(cwd) : 0;
  BkBuf t = {0};
  for (const char *s = log; *s;) {
    if (cl && strncmp(s, cwd, cl) == 0 && s[cl] == '/') s += cl + 1;
    else bb_putn(&t, s++, 1);
  }
  if (!t.p) bb_puts(&t, "");
  const char *err = strstr(t.p, " (SecurityError)");
  /* (the first frame of the program's own, past the guard's and the runtime's) */
  const char *from = err ? strstr(err, "\tfrom ") : NULL;
  while (from) {
    const char *eol = strchr(from, '\n'), *b0 = strstr(from, "bake0.rb"), *co = strchr(from + 6, ':');
    if (!eol) eol = from + strlen(from);
    if ((!b0 || b0 > eol) && co && co < eol && co[1] >= '0' && co[1] <= '9') break;
    from = strstr(from + 1, "\tfrom ");
  }
  if (err && from) {
    const char *ls = err;
    while (ls > t.p && ls[-1] != '\n') ls--;
    const char *msg = strstr(ls, "': ");
    msg = msg && msg < err ? msg + 3 : ls;
    from += 6;
    const char *colon = strchr(from, ':');
    int line = colon ? atoi(colon + 1) : 0;
    const char *name = NULL;
    int best = 0;
    for (int i = 0; colon && i < g_nbake; i++) {
      size_t pl = strlen(g_bake[i].shown);
      if (pl == (size_t)(colon - from) && strncmp(g_bake[i].shown, from, pl) == 0 &&
          g_bake[i].line <= line && g_bake[i].line > best) { best = g_bake[i].line; name = g_bake[i].name; }
    }
    fprintf(stderr, "spinel: %.*s:%d: %s%s%.*s\n", colon ? (int)(colon - from) : 0, from, line,
            name ? name : "", name ? ": " : "", (int)(err - msg), msg);
  }
  else {
    /* (a raise of stage 0's own code: its message alone) */
    const char *eol = strchr(t.p, '\n'), *b0 = strstr(t.p, "bake0.rb:"), *m = strstr(t.p, "': ");
    if (eol && b0 && b0 < eol && m && m < eol)
      fprintf(stderr, "spinel: stage 0 of `# spinel: bake` failed: %.*s\n", (int)(eol - m - 3), m + 3);
    else fprintf(stderr, "spinel: stage 0 of `# spinel: bake` failed: %s", t.p);
  }
  free(t.p);
}

int bake_stage0(const char *argv0, const char *source, const char *int_overflow, const char *cc_cmd) {
  if (!g_nbake) return 0;
  char self[PATH_MAX], root[PATH_MAX], base[PATH_MAX], dir[PATH_MAX], path[PATH_MAX + 64];
  if (strchr(argv0, '/') && realpath(argv0, self)) {}
  else snprintf(self, sizeof self, "%s", argv0);
  bk_root(root, sizeof root);
  bk_base(source, base, sizeof base);

  /* The work of one entry has a place of its own, the same each build, so
     that the C of stage 0 is the same each build.
     ponytail: two builds of one entry at once share it; a lock if that matters. */
  char key[65];
  sha256_hex(base, strlen(base), key);
  snprintf(dir, sizeof dir, "%s/src/%.16s", root, key);
  bk_mkdirs(dir);
  char out[PATH_MAX + 8];
  snprintf(out, sizeof out, "%s/out", dir);
  bk_mkdirs(out);

  /* A3: the program of stage 0 */
  BkBuf rb = {0};
  bb_puts(&rb, "# Generated by spinel: stage 0 of `# spinel: bake` (docs/bake.md).\n");
  for (int i = 0; i < g_nbake; i++) {
    int seen = 0;
    for (int k = 0; k < i; k++) if (strcmp(g_bake[k].path, g_bake[i].path) == 0) seen = 1;
    if (seen) continue;
    bb_puts(&rb, "require_relative ");
    bb_q(&rb, g_bake[i].path, '\'');
    bb_puts(&rb, "\n");
  }
  bb_puts(&rb,
    "def __spinel_bake_frozen(v, out, seen)\n"
    "  if v.is_a?(Array) || v.is_a?(Hash)\n"
    "    return out if seen.key?(v.object_id)\n"
    "    seen[v.object_id] = true\n"
    "  end\n"
    "  out << (v.frozen? ? \"1\" : \"0\")\n"
    "  if v.is_a?(Array)\n"
    "    v.each { |e| __spinel_bake_frozen(e, out, seen) }\n"
    "  elsif v.is_a?(Hash)\n"
    "    v.each { |k, x| __spinel_bake_frozen(k, out, seen); __spinel_bake_frozen(x, out, seen) }\n"
    "  end\n"
    "  out\n"
    "end\n");
  /* A10: stage 0 runs on the build machine; a target whose Integer is 32
     bits (--target=wasm32-wasi) cannot hold a wider one */
  if (sp_target_int_bits == 32) {
    bb_puts(&rb,
      "def __spinel_bake_fits32(v, name)\n"
      "  if v.is_a?(Integer)\n"
      "    raise RangeError, \"#{name} holds #{v}, which does not fit the 32-bit Integer of the target\" if v > 2147483647 || v < -2147483648\n"
      "  elsif v.is_a?(Array)\n"
      "    v.each { |e| __spinel_bake_fits32(e, name) }\n"
      "  elsif v.is_a?(Hash)\n"
      "    v.each { |k, x| __spinel_bake_fits32(k, name); __spinel_bake_fits32(x, name) }\n"
      "  end\n"
      "end\n");
    for (int i = 0; i < g_nbake; i++)
      bb_printf(&rb, "__spinel_bake_fits32(%s, \"%s\")\n", g_bake[i].name, g_bake[i].name);
  }
  for (int i = 0; i < g_nbake; i++) {
    char f[PATH_MAX + 32];
    snprintf(f, sizeof f, "%s/%d.marshal", out, i);
    bb_puts(&rb, "File.binwrite(");
    bb_q(&rb, f, '\'');
    bb_printf(&rb, ", Marshal.dump(%s))\n", g_bake[i].name);
    snprintf(f, sizeof f, "%s/%d.frozen", out, i);
    bb_puts(&rb, "File.write(");
    bb_q(&rb, f, '\'');
    bb_printf(&rb, ", __spinel_bake_frozen(%s, +\"\", {}))\n", g_bake[i].name);
  }
  char rb_path[PATH_MAX + 16];
  snprintf(rb_path, sizeof rb_path, "%s/bake0.rb", dir);
  if (!bk_write(rb_path, rb.p, rb.len)) { fprintf(stderr, "spinel: cannot write %s\n", rb_path); return 1; }
  free(rb.p);

  /* A9: the key: the C of stage 0, the inputs, the compiler, the options */
  BkBuf cmd = {0}, log = {0};
  bb_shq(&cmd, self);
  bb_puts(&cmd, " ");
  bb_shq(&cmd, rb_path);
  bb_puts(&cmd, " -c --force -o ");
  snprintf(path, sizeof path, "%s/bake0.c", dir);
  bb_shq(&cmd, path);
  bk_stage0_opts(&cmd, base, int_overflow, cc_cmd);
  int st = bk_run(cmd.p, &log);
  free(cmd.p);
  if (st != 0) {
    fprintf(stderr, "spinel: stage 0 of `# spinel: bake` does not compile:\n%s", log.p);
    free(log.p);
    return 1;
  }
  free(log.p);
  Sha256 s;
  sha256_init(&s);
  bk_hash_file(&s, path);
  for (int i = 0; i < g_bake_ninputs; i++) {
    glob_t gl;
    char pat[PATH_MAX * 2];
    snprintf(pat, sizeof pat, "%s%s%s", g_bake_inputs[i][0] == '/' ? "" : base,
             g_bake_inputs[i][0] == '/' ? "" : "/", g_bake_inputs[i]);
    if (glob(pat, 0, NULL, &gl) == 0) {
      for (size_t k = 0; k < gl.gl_pathc; k++) bk_hash_file(&s, gl.gl_pathv[k]);
      globfree(&gl);
    }
  }
  for (int i = 0; i < g_bake_nallow; i++) sha256_update(&s, g_bake_allow[i], strlen(g_bake_allow[i]) + 1);
  sha256_update(&s, self, strlen(self) + 1);
  { struct stat sb; if (stat(self, &sb) == 0) sha256_update(&s, &sb.st_mtime, sizeof sb.st_mtime); }
  sha256_update(&s, int_overflow, strlen(int_overflow) + 1);
  sha256_update(&s, cc_cmd, strlen(cc_cmd) + 1);
  unsigned char dg[32];
  sha256_final(&s, dg);
  char cache[PATH_MAX + 128];
  int cl = snprintf(cache, sizeof cache, "%s/out/", root);
  for (int i = 0; i < 32 && cl < (int)sizeof cache - 3; i++) cl += snprintf(cache + cl, sizeof cache - (size_t)cl, "%02x", dg[i]);
  if (!g_bake_verify && bk_load(cache)) {
    if (getenv("SPINEL_BAKE_LOG")) fprintf(stderr, "spinel: bake: stage 0 cached\n");
    return 0;
  }

  /* A4: build stage 0 and run it */
  char bin[PATH_MAX + 16];
  snprintf(bin, sizeof bin, "%s/bake0", dir);
  cmd = (BkBuf){0};
  log = (BkBuf){0};
  bb_shq(&cmd, self);
  bb_puts(&cmd, " ");
  bb_shq(&cmd, rb_path);
  bb_puts(&cmd, " -o ");
  bb_shq(&cmd, bin);
  bk_stage0_opts(&cmd, base, int_overflow, cc_cmd);
  st = bk_run(cmd.p, &log);
  free(cmd.p);
  if (st != 0) {
    fprintf(stderr, "spinel: stage 0 of `# spinel: bake` does not build:\n%s", log.p);
    free(log.p);
    return 1;
  }
  free(log.p);
  unsigned char **first = NULL;
  size_t *first_len = NULL;
  for (int run = 0; run < (g_bake_verify ? 2 : 1); run++) {
    cmd = (BkBuf){0};
    log = (BkBuf){0};
    bb_shq(&cmd, bin);
    st = bk_run(cmd.p, &log);
    free(cmd.p);
    if (st != 0) {
      bk_report_failure(log.p);
      free(log.p);
      return 1;
    }
    if (run == 0) bk_log("bake: stage 0", log.p);
    free(log.p);
    if (!bk_load(out)) { fprintf(stderr, "spinel: stage 0 of `# spinel: bake` wrote no value\n"); return 1; }
    /* A10: --bake-verify: two runs give the same bytes */
    if (g_bake_verify && run == 0) {
      first = calloc((size_t)g_nbake, sizeof *first);
      first_len = calloc((size_t)g_nbake, sizeof *first_len);
      for (int i = 0; i < g_nbake; i++) {
        first[i] = malloc(g_bake[i].len + 1);
        memcpy(first[i], g_bake[i].data, g_bake[i].len);
        first_len[i] = g_bake[i].len;
      }
    }
    if (g_bake_verify && run == 1)
      for (int i = 0; i < g_nbake; i++)
        if (first_len[i] != g_bake[i].len || memcmp(first[i], g_bake[i].data, g_bake[i].len) != 0) {
          fprintf(stderr, "spinel: %s:%d: --bake-verify: two runs of stage 0 give two values of %s; "
                          "the value depends on something other than its inputs\n",
                  g_bake[i].shown, g_bake[i].line, g_bake[i].name);
          return 1;
        }
  }
  bk_mkdirs(cache);
  for (int i = 0; i < g_nbake; i++) {
    snprintf(path, sizeof path, "%s/%d.marshal", cache, i);
    bk_write(path, g_bake[i].data, g_bake[i].len);
    snprintf(path, sizeof path, "%s/%d.frozen", cache, i);
    bk_write(path, g_bake[i].frozen, strlen(g_bake[i].frozen));
  }
  return 0;
}

const BakeConst *bake_find(const char *shown, int line) {
  if (!shown) return NULL;
  for (int i = 0; i < g_nbake; i++)
    if (g_bake[i].line == line && g_bake[i].data && strcmp(g_bake[i].shown, shown) == 0) return &g_bake[i];
  return NULL;
}

int bake_value(const BakeConst *bc, Mv *v, const char **err) {
  BakeConst *m = (BakeConst *)bc;   /* (the cache only) */
  if (!m->vread) {
    m->vread = bake_marshal_read(m->data, m->len, m->frozen, &m->v, &m->verr) ? 1 : -1;
    if (m->vread < 0 && !m->verr) m->verr = strdup("the bytes are unreadable");
  }
  *v = m->v;
  if (err) *err = m->verr;
  return m->vread > 0;
}

/* A5: stage 0 refuses what would put a value of the build machine into the
   binary: an environment variable, the clock, an unseeded random number,
   the current directory, a file that is not an input. Stage 0's program
   defines each of those libc functions itself (by its symbol, so that the
   runtime's calls reach it); the definition raises SecurityError where the
   Ruby code asked, or calls the libc function. The runtime's own settings
   (SPINEL_*) are read as before. */
/* The guards, and the timers of `spinel bake --suggest`. record: note what
   the guards would refuse, on stderr, against the constants being
   computed, and go on (the suggest build); else refuse it (stage 0). */
static const char *bk_guards(int record) {
  static BkBuf g;
  if (g.p) return g.p;
  bb_printf(&g, "\nstatic const int sp_bake_record = %d;", record);
  bb_puts(&g,
    "\n/* ---- stage 0 of `# spinel: bake`: the guards (src/bake.c) ---- */\n"
    "#include <dlfcn.h>\n#include <limits.h>\n#include <fcntl.h>\n#include <fnmatch.h>\n#include <stdarg.h>\n#include <time.h>\n"
    "#define SP_BK_S2(x) #x\n#define SP_BK_S(x) SP_BK_S2(x)\n"
    "#define SP_BK_SYM(n) __asm__(SP_BK_S(__USER_LABEL_PREFIX__) n)\n"
    "static const char *const sp_bake_allow[] = { ");
  for (int i = 0; i < g_bake_nallow; i++) { bb_quoted(&g, g_bake_allow[i]); bb_puts(&g, ", "); }
  bb_puts(&g, "NULL };\nstatic const char *const sp_bake_inputs[] = { ");
  for (int i = 0; i < g_bake_ninputs; i++) { bb_quoted(&g, g_bake_inputs[i]); bb_puts(&g, ", "); }
  bb_puts(&g,
    "NULL };\n"
    "static int sp_bk_sg_stack[64], sp_bk_sg_top;\n"
    "static struct timespec sp_bk_sg_t0[64];\n"
    "static void sp_bk_sg_note(const char *kind, const char *what) {\n"
    "  for (int i = 0; i < sp_bk_sg_top && i < 64; i++) fprintf(stderr, \"spinel-bake-%s %d %s\\n\", kind, sp_bk_sg_stack[i], what);\n"
    "}\n"
    "void sp_bk_sg_begin(int i) {\n"
    "  if (sp_bk_sg_top < 64) { sp_bk_sg_stack[sp_bk_sg_top] = i; clock_gettime(CLOCK_MONOTONIC, &sp_bk_sg_t0[sp_bk_sg_top]); }\n"
    "  sp_bk_sg_top++;\n"
    "}\n"
    "void sp_bk_sg_end(int i) {\n"
    "  struct timespec t;\n"
    "  clock_gettime(CLOCK_MONOTONIC, &t);\n"
    "  if (--sp_bk_sg_top < 64)\n"
    "    fprintf(stderr, \"spinel-bake-time %d %.9f\\n\", i, (double)(t.tv_sec - sp_bk_sg_t0[sp_bk_sg_top].tv_sec) +\n"
    "            (double)(t.tv_nsec - sp_bk_sg_t0[sp_bk_sg_top].tv_nsec) / 1e9);\n"
    "}\n"
    "static int sp_bake_allowed(const char *what, const char *name) {\n"
    "  size_t n = strlen(what);\n"
    "  for (int i = 0; sp_bake_allow[i]; i++) {\n"
    "    if (strncmp(sp_bake_allow[i], what, n) != 0) continue;\n"
    "    if (!name ? sp_bake_allow[i][n] == 0\n"
    "              : sp_bake_allow[i][n] == ':' && strcmp(sp_bake_allow[i] + n + 1, name) == 0) return 1;\n"
    "  }\n"
    "  return 0;\n"
    "}\n"
    "static void sp_bake_refuse(const char *what, const char *how) {\n"
    "  if (sp_bake_record) { (void)how; sp_bk_sg_note(\"env\", what); return; }\n"
    "  sp_raise_cls(\"SecurityError\", sp_sprintf(\"%s at build time (stage 0 of `# spinel: bake`); %s\", what, how));\n"
    "}\n"
    "char *sp_bake_getenv(const char *name) SP_BK_SYM(\"getenv\");\n"
    "char *sp_bake_getenv(const char *name) {\n"
    "  static char *(*real)(const char *);\n"
    "  if (!real) real = (char *(*)(const char *))dlsym(RTLD_NEXT, \"getenv\");\n"
    "  if (strncmp(name, \"SPINEL_\", 7) != 0 && !sp_bake_allowed(\"ENV\", name))\n"
    "    sp_bake_refuse(sp_sprintf(\"ENV[\\\"%s\\\"] is read\", name), sp_sprintf(\"allow it with --bake-allow=ENV:%s\", name));\n"
    "  return real(name);\n"
    "}\n"
    "time_t sp_bake_time(time_t *t) SP_BK_SYM(\"time\");\n"
    "time_t sp_bake_time(time_t *t) {\n"
    "  static time_t (*real)(time_t *);\n"
    "  if (!real) real = (time_t (*)(time_t *))dlsym(RTLD_NEXT, \"time\");\n"
    "  if (!sp_bake_allowed(\"time\", NULL) && !sp_bake_allowed(\"random\", NULL))\n"
    "    sp_bake_refuse(\"the clock is read (Time.now, or an unseeded Random)\", \"allow it with --bake-allow=time or random\");\n"
    "  return real(t);\n"
    "}\n"
    "int sp_bake_clock_gettime(clockid_t id, struct timespec *ts) SP_BK_SYM(\"clock_gettime\");\n"
    "int sp_bake_clock_gettime(clockid_t id, struct timespec *ts) {\n"
    "  static int (*real)(clockid_t, struct timespec *);\n"
    "  if (!real) real = (int (*)(clockid_t, struct timespec *))dlsym(RTLD_NEXT, \"clock_gettime\");\n"
    "  if (id == CLOCK_REALTIME && !sp_bake_allowed(\"time\", NULL))\n"
    "    sp_bake_refuse(\"the clock is read (Time.now)\", \"allow it with --bake-allow=time\");\n"
    "  return real(id, ts);\n"
    "}\n"
    "char *sp_bake_getcwd(char *buf, size_t size) SP_BK_SYM(\"getcwd\");\n"
    "char *sp_bake_getcwd(char *buf, size_t size) {\n"
    "  static char *(*real)(char *, size_t);\n"
    "  if (!real) real = (char *(*)(char *, size_t))dlsym(RTLD_NEXT, \"getcwd\");\n"
    "  sp_bake_refuse(\"the current directory is read (Dir.pwd, or a relative path)\", \"use a path from __dir__\");\n"
    "  return sp_bake_record ? real(buf, size) : NULL;\n"
    "}\n"
    "static void sp_bake_open_check(const char *path, int writes) {\n"
    "  if (writes) return;\n"
    "  if (path[0] != '/') { sp_bake_refuse(sp_sprintf(\"%s is opened by a relative path\", path), \"use a path from __dir__\"); return; }\n"
    "  if (sp_bake_record) { sp_bk_sg_note(\"input\", path); return; }\n"
    "  char real[PATH_MAX];\n"
    "  const char *p = realpath(path, real) ? real : path;\n"
    "  for (int i = 0; sp_bake_inputs[i]; i++)\n"
    "    if (fnmatch(sp_bake_inputs[i], p, FNM_PATHNAME) == 0) return;\n"
    "  sp_bake_refuse(sp_sprintf(\"%s is read and is not an input\", path), \"declare it with --bake-input=GLOB\");\n"
    "}\n"
    "#define SP_BK_FOPEN(fn, sym) \\\n"
    "  FILE *fn(const char *path, const char *mode) SP_BK_SYM(sym); \\\n"
    "  FILE *fn(const char *path, const char *mode) { \\\n"
    "    static FILE *(*real)(const char *, const char *); \\\n"
    "    if (!real) real = (FILE *(*)(const char *, const char *))dlsym(RTLD_NEXT, \"fopen\"); \\\n"
    "    sp_bake_open_check(path, mode[0] != 'r' || strchr(mode, '+') != NULL); \\\n"
    "    return real(path, mode); \\\n"
    "  }\n"
    "SP_BK_FOPEN(sp_bake_fopen, \"fopen\")\n"
    "#ifdef __APPLE__\n"
    "SP_BK_FOPEN(sp_bake_fopen_x, \"fopen$DARWIN_EXTSN\")\n"
    "#endif\n"
    "int sp_bake_open(const char *path, int flags, ...) SP_BK_SYM(\"open\");\n"
    "int sp_bake_open(const char *path, int flags, ...) {\n"
    "  static int (*real)(const char *, int, ...);\n"
    "  if (!real) real = (int (*)(const char *, int, ...))dlsym(RTLD_NEXT, \"open\");\n"
    "  int mode = 0;\n"
    "  if (flags & O_CREAT) { va_list ap; va_start(ap, flags); mode = va_arg(ap, int); va_end(ap); }\n"
    "  sp_bake_open_check(path, (flags & O_ACCMODE) != O_RDONLY);\n"
    "  return real(path, flags, mode);\n"
    "}\n");
  return g.p;
}
const char *bake_stage0_guards(void) { return bk_guards(0); }
const char *bake_suggest_runtime(void) { return bk_guards(1); }

/* A5: stage 0 refuses ARGV and $0 in the program's own files: their values
   at build time say nothing of a run. */
int bake_stage0_refusals(const void *table) {
  const NodeTable *nt = table;
  static const struct { NodeKind k; const char *name; } bad[] = {
    { NK_ConstantReadNode, "ARGV" }, { NK_GlobalVariableReadNode, "$0" },
    { NK_GlobalVariableReadNode, "$PROGRAM_NAME" }, { NK_GlobalVariableReadNode, "$*" } };
  for (size_t b = 0; b < sizeof bad / sizeof bad[0]; b++) {
    int n = 0;
    const int *ids = nt_nodes_of_kind(nt, bad[b].k, &n);
    for (int i = 0; i < n; i++) {
      const char *nm = nt_str(nt, ids[i], "name");
      int fid = (int)nt_int(nt, ids[i], "node_file", -1);
      if (!nm || strcmp(nm, bad[b].name) != 0 || nt_file_tier(nt, fid) != SP_LIB_NONE) continue;
      fprintf(stderr, "spinel: %s:%lld: %s is read at build time (stage 0 of `# spinel: bake`); "
                      "its value there says nothing of a run\n",
              nt_file_path(nt, fid), nt_int(nt, ids[i], "node_line", 0), nm);
      return 1;
    }
  }
  return 0;
}

/* ---- `spinel bake --suggest` (A11) */

int bake_suggest_index(const char *shown, int line) {
  for (int i = 0; shown && i < g_nbake_sg; i++)
    if (g_bake_sg[i].line == line && strcmp(g_bake_sg[i].shown, shown) == 0) return i;
  return -1;
}

int bake_suggest_write_list(void) {
  FILE *f = fopen(g_bake_suggest, "w");
  if (!f) { fprintf(stderr, "spinel: cannot write %s\n", g_bake_suggest); return 1; }
  for (int i = 0; i < g_nbake_sg; i++)
    fprintf(f, "%s\t%s\t%d\t%d\n", g_bake_sg[i].name, g_bake_sg[i].shown, g_bake_sg[i].line, g_bake_sg[i].nondef);
  fclose(f);
  return 0;
}

typedef struct { char *name, *file; int line, nondef; double secs; char *env; BkBuf inputs; } BkSg;

/* path, shown from the current directory when it lies under it */
static const char *bk_from_cwd(const char *path) {
  static char cwd[PATH_MAX];
  size_t n = getcwd(cwd, sizeof cwd) ? strlen(cwd) : 0;
  return n && strncmp(path, cwd, n) == 0 && path[n] == '/' ? path + n + 1 : path;
}

/* Build the program with a timer around each constant write, run it, and
   list the constants worth a mark: each took 1 ms or more, read nothing
   of the build machine, and lies in a file of definitions only (A2). */
int bake_suggest_main(int argc, char **argv) {
  int a = 2;
  if (a < argc && strcmp(argv[a], "--suggest") == 0) a++;
  if (a >= argc || argv[a][0] == '-') {
    fprintf(stderr, "usage: spinel bake --suggest FILE.rb [OPTIONS] [-- ARGS]\n");
    return 1;
  }
  const char *src = argv[a++];
  char self[PATH_MAX];
  if (!(strchr(argv[0], '/') && realpath(argv[0], self))) snprintf(self, sizeof self, "%s", argv[0]);
  char tmp[PATH_MAX];
  const char *td = getenv("TMPDIR");
  snprintf(tmp, sizeof tmp, "%s/spinel-suggest.XXXXXX", td && *td ? td : "/tmp");
  if (!mkdtemp(tmp)) { fprintf(stderr, "spinel: cannot make a temporary directory\n"); return 1; }
  BkBuf cmd = {0}, log = {0};
  bb_shq(&cmd, self);
  bb_puts(&cmd, " ");
  bb_shq(&cmd, src);
  bb_printf(&cmd, " -o %s/sg --bake-suggest-build=%s/list", tmp, tmp);
  for (; a < argc && strcmp(argv[a], "--") != 0; a++) { bb_puts(&cmd, " "); bb_shq(&cmd, argv[a]); }
  int st = bk_run(cmd.p, &log);
  free(cmd.p);
  if (st != 0) { fprintf(stderr, "spinel: bake --suggest: the program does not build:\n%s", log.p); return 1; }
  free(log.p);
  cmd = (BkBuf){0};
  bb_printf(&cmd, "%s/sg", tmp);
  for (a++; a < argc; a++) { bb_puts(&cmd, " "); bb_shq(&cmd, argv[a]); }
  bb_printf(&cmd, " >/dev/null 2>%s/err </dev/null", tmp);
  st = system(cmd.p);
  free(cmd.p);

  char path[PATH_MAX + 16];
  snprintf(path, sizeof path, "%s/list", tmp);
  size_t ln = 0;
  unsigned char *list = bk_read(path, &ln);
  BkSg *sg = NULL;
  int n = 0;
  for (char *l = (char *)list; l && *l;) {
    char *nl = strchr(l, '\n');
    if (nl) *nl = 0;
    char *f[4] = { l, NULL, NULL, NULL };
    for (int k = 1; k < 4 && f[k - 1]; k++) { char *t = strchr(f[k - 1], '\t'); if (t) { *t = 0; f[k] = t + 1; } }
    if (f[3]) {
      sg = realloc(sg, (size_t)(n + 1) * sizeof *sg);
      sg[n++] = (BkSg){ f[0], f[1], atoi(f[2]), atoi(f[3]), -1, NULL, {0} };
    }
    l = nl ? nl + 1 : l + strlen(l);
  }
  snprintf(path, sizeof path, "%s/err", tmp);
  size_t en = 0;
  unsigned char *err = bk_read(path, &en);
  for (char *l = (char *)err; l && *l;) {
    char *nl = strchr(l, '\n');
    if (nl) *nl = 0;
    int i = -1, off = 0;
    char kind[16];
    if (sscanf(l, "spinel-bake-%15[a-z] %d %n", kind, &i, &off) == 2 && i >= 0 && i < n && off > 0) {
      char *what = l + off;
      if (!strcmp(kind, "time")) sg[i].secs = atof(what);
      else if (!strcmp(kind, "env") && !sg[i].env) sg[i].env = what;
      else if (!strcmp(kind, "input")) {
        char rp[PATH_MAX];
        const char *p = bk_from_cwd(realpath(what, rp) ? rp : what);
        if (!sg[i].inputs.p || !strstr(sg[i].inputs.p, p)) { bb_puts(&sg[i].inputs, sg[i].inputs.p ? ", " : ""); bb_puts(&sg[i].inputs, p); }
      }
    }
    l = nl ? nl + 1 : l + strlen(l);
  }
  printf("candidates:\n");
  int none = 1;
  for (int i = 0; i < n; i++) {
    if (sg[i].nondef || sg[i].env || sg[i].secs < 0.001) continue;
    none = 0;
    printf("  %10.3f ms  %s  %s:%d", sg[i].secs * 1000, sg[i].name, sg[i].file, sg[i].line);
    if (sg[i].inputs.p) printf("  (reads %s: declare it with --bake-input)", sg[i].inputs.p);
    printf("\n");
  }
  if (none) printf("  (none)\n");
  printf("not candidates:\n");
  for (int i = 0; i < n; i++) {
    if (!(sg[i].nondef || sg[i].env || sg[i].secs < 0.001)) continue;
    char t[32] = "-";
    if (sg[i].secs >= 0) snprintf(t, sizeof t, "%.3f ms", sg[i].secs * 1000);
    printf("  %13s  %s  %s:%d: ", t, sg[i].name, sg[i].file, sg[i].line);
    if (sg[i].nondef) printf("%s:%d is not a definition; move the constant to a file of definitions only\n", sg[i].file, sg[i].nondef);
    else if (sg[i].env) printf("reads the build machine: %s\n", sg[i].env);
    else if (sg[i].secs < 0) printf("not reached\n");
    else printf("too fast\n");
  }
  for (int i = 0; i < n; i++) free(sg[i].inputs.p);
  free(sg); free(list); free(err);
  cmd = (BkBuf){0};
  bb_puts(&cmd, "rm -rf ");
  bb_shq(&cmd, tmp);
  if (system(cmd.p) != 0) {}
  free(cmd.p);
  return 0;
}
