/* unit_iface.c -- reading the interface of a unit, and the prelude that
   places the class ids of a unit and of the units it imports. See
   unit_iface.h and docs/internals/unit.md. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "unit_iface.h"
#include "types.h"   /* sp_xmalloc, sp_xstrdup, sp_xrealloc */
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

UnitIface **g_unit_uses = NULL;
int g_unit_nuses = 0;
UnitIface *g_unit_iface = NULL;
char *g_unit_prelude = NULL;
extern int g_unit_base;

static void die(const char *path, const char *why) {
  fprintf(stderr, "spinel: %s: %s\n", path, why);
  exit(1);
}

static char *slurp(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) die(path, "cannot read the interface");
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  char *s = sp_xmalloc((size_t)n + 1);
  size_t got = fread(s, 1, (size_t)n, f);
  s[got] = 0;
  fclose(f);
  return s;
}

static char *app(char *a, const char *b, size_t bn) {
  size_t an = a ? strlen(a) : 0;
  a = sp_xrealloc(a, an + bn + 1);
  memcpy(a + an, b, bn);
  a[an + bn] = 0;
  return a;
}

/* b and a newline */
static char *cat(char *a, const char *b, size_t bn) {
  return app(app(a, b, bn), "\n", 1);
}

/* `Item#price (Integer) -> String`, `Item.make () -> Item` */
static void read_def(UnitIface *u, const char *s, int inline_) {
  const char *sp = strchr(s, ' ');
  size_t hn = sp ? (size_t)(sp - s) : strlen(s);
  const char *hash = NULL;
  for (const char *p = s; p < s + hn; p++) if (*p == '#' || (*p == '.' && !hash)) hash = p;
  if (!hash) die(u->path, "a def line names no method");
  u->m = sp_xrealloc(u->m, sizeof *u->m * (size_t)(u->nm + 1));
  UnitIfaceMethod *m = &u->m[u->nm++];
  memset(m, 0, sizeof *m);
  m->cls = sp_xmalloc((size_t)(hash - s) + 1);
  memcpy(m->cls, s, (size_t)(hash - s));
  m->cls[hash - s] = 0;
  m->single = *hash == '.';
  m->name = sp_xmalloc((size_t)(s + hn - hash));
  memcpy(m->name, hash + 1, (size_t)(s + hn - hash - 1));
  m->name[s + hn - hash - 1] = 0;
  m->sig = sp_xstrdup(sp ? sp + 1 : "");
  m->inline_ = inline_;
}

UnitIface *unit_iface_read(const char *path) {
  char *text = slurp(path);
  UnitIface *u = sp_xmalloc(sizeof *u);
  memset(u, 0, sizeof *u);
  u->path = sp_xstrdup(path);
  u->base = -1;
  char *p = text;
  int first = 1;
  while (*p) {
    char *e = strchr(p, '\n');
    size_t n = e ? (size_t)(e - p) : strlen(p);
    char line[4096];
    if (n >= sizeof line) die(path, "a header line is too long");
    memcpy(line, p, n);
    line[n] = 0;
    if (n && line[n - 1] == '\r') line[--n] = 0;
    p = e ? e + 1 : p + n;
    if (first) {
      if (strcmp(line, "# spinel-iface 1")) die(path, "not an interface of spinel (spinel iface writes one)");
      first = 0;
      continue;
    }
    if (!strcmp(line, "# stub")) { u->stub = sp_xstrdup(p); break; }
    if (!strncmp(line, "#rbs", 4)) { u->rbs = cat(u->rbs, line + (line[4] == ' ' ? 5 : 4), strlen(line + (line[4] == ' ' ? 5 : 4))); continue; }
    if (!strncmp(line, "# unit ", 7)) u->unit = sp_xstrdup(line + 7);
    else if (!strncmp(line, "# base ", 7)) u->base = atoi(line + 7);
    else if (!strcmp(line, "# contract")) u->contract = 1;
    else if (!strncmp(line, "# frozen ", 9)) {
      u->frozen = sp_xrealloc(u->frozen, sizeof *u->frozen * (size_t)(u->nfrozen + 1));
      u->frozen[u->nfrozen++] = sp_xstrdup(line + 9);
    }
    else if (!strncmp(line, "# fingerprint ", 14)) u->fingerprint = sp_xstrdup(line + 14);
    else if (!strncmp(line, "# inline-fingerprint ", 21)) u->inline_fingerprint = sp_xstrdup(line + 21);
    else if (!strncmp(line, "# class ", 8) || !strncmp(line, "# module ", 9)) {
      u->cls = sp_xrealloc(u->cls, sizeof *u->cls * (size_t)(u->ncls + 1));
      u->cls[u->ncls++] = sp_xstrdup(line + 2);
    }
    else if (!strncmp(line, "# def ", 6)) read_def(u, line + 6, 0);
    else if (!strncmp(line, "# inline ", 9)) {
      UnitIfaceMethod *m = NULL;
      char cls[1024];
      const char *h = strpbrk(line + 9, "#.");
      if (h && (size_t)(h - line - 9) < sizeof cls) {
        memcpy(cls, line + 9, (size_t)(h - line - 9));
        cls[h - line - 9] = 0;
        m = unit_iface_method(u, cls, *h == '.', h + 1);
      }
      if (m) m->inline_ = 1;
      else read_def(u, line + 9, 1);
    }
    else if (line[0] == '#' || !line[0]) continue;
    else die(path, "the interface has no `# stub` line");
  }
  free(text);
  if (!u->unit || u->base < 0 || !u->fingerprint || !u->stub)
    die(path, "the interface lacks its unit, base, fingerprint or stub");
  return u;
}

const char *unit_iface_cls_name(const char *decl, char *buf, int cap) {
  const char *s = !strncmp(decl, "class ", 6) ? decl + 6 : !strncmp(decl, "module ", 7) ? decl + 7 : decl;
  int n = 0;
  while (s[n] && s[n] != ' ' && n < cap - 1) { buf[n] = s[n]; n++; }
  buf[n] = 0;
  return buf;
}

UnitIface *unit_use_of_class(const char *name) {
  char b[1024];
  for (int i = 0; i < g_unit_nuses; i++)
    for (int k = 0; k < g_unit_uses[i]->ncls; k++)
      if (!strcmp(unit_iface_cls_name(g_unit_uses[i]->cls[k], b, sizeof b), name)) return g_unit_uses[i];
  return NULL;
}

int unit_iface_frozen(const UnitIface *u, const char *name) {
  for (int i = 0; u && i < u->nfrozen; i++) if (!strcmp(u->frozen[i], name)) return 1;
  return 0;
}

UnitIfaceMethod *unit_iface_method(UnitIface *u, const char *cls, int single, const char *name) {
  for (int i = 0; u && i < u->nm; i++)
    if (u->m[i].single == single && !strcmp(u->m[i].cls, cls) && !strcmp(u->m[i].name, name)) return &u->m[i];
  return NULL;
}

/* n modules: one constant, `name`, and n - 1 modules under it */
static char *pad(char *out, int n, int *k) {
  if (n <= 0) return out;
  char b[64];
  snprintf(b, sizeof b, *k ? "module SpinelUnitPad%d;" : "module SpinelUnitBase;", *k);
  (*k)++;
  out = cat(out, b, strlen(b));
  for (int i = 1; i < n; i++) {
    snprintf(b, sizeof b, "module P%d;end;", i);
    out = cat(out, b, strlen(b));
  }
  return cat(out, "end;", 4);
}

static int by_base(const void *a, const void *b) {
  return (*(UnitIface *const *)a)->base - (*(UnitIface *const *)b)->base;
}

int unit_prelude_build(const char *tmpdir) {
  char *out = NULL;
  /* the classes a builtin library defines before the entry (unit_pad_check) */
  const char *sh = getenv("SPINEL_UNIT_SHIFT");
  int cur = sh ? atoi(sh) : 0, k = 0;
  qsort(g_unit_uses, (size_t)g_unit_nuses, sizeof *g_unit_uses, by_base);
  UnitIface *contract = NULL;
  for (int i = 0; i < g_unit_nuses; i++) {
    UnitIface *u = g_unit_uses[i];
    if (u->contract) {
      if (contract) {
        fprintf(stderr, "spinel: --use %s: a unit checks the units it loads against one contract (%s)\n", u->path, contract->path);
        return 1;
      }
      contract = u;
      continue;
    }
    if (u->base < cur) {
      fprintf(stderr, "spinel: --use %s: the class ids of unit %s (from %d) meet those of the unit before it\n",
              u->path, u->unit, u->base);
      return 1;
    }
    out = pad(out, u->base - cur, &k);
    char path[4096];
    snprintf(path, sizeof path, "%s/spinel-unit-%s-%d.rb", tmpdir, u->unit, (int)getpid());
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "spinel: cannot write %s\n", path); return 1; }
    fputs(u->stub, f);
    fclose(f);
    u->stub_path = sp_xstrdup(path);
    char req[4200];
    snprintf(req, sizeof req, "require_relative \"%s\";", path);
    out = cat(out, req, strlen(req));
    cur = u->base + u->ncls;
  }
  if (g_unit_base < cur) {
    fprintf(stderr, "spinel: --unit-base %d: the ids below %d belong to the units this one imports\n", g_unit_base, cur);
    return 1;
  }
  out = pad(out, g_unit_base - cur, &k);
  for (int i = 0; g_unit_iface && i < g_unit_iface->ncls; i++) {
    out = cat(out, g_unit_iface->cls[i], strlen(g_unit_iface->cls[i]));
    out = cat(out, ";end;", 5);
  }
  /* a contract: its class (never made) and Spinel::Unit.load, after the
     unit's own ids */
  if (contract) {
    char path[4096], req[4200];
    snprintf(path, sizeof path, "%s/spinel-unit-%s-%d.rb", tmpdir, contract->unit, (int)getpid());
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "spinel: cannot write %s\n", path); return 1; }
    fputs(contract->stub, f);
    fclose(f);
    contract->stub_path = sp_xstrdup(path);
    snprintf(req, sizeof req, "require_relative \"%s\";", path);
    out = cat(out, req, strlen(req));
  }
  /* one line: the entry's line numbers stay */
  for (char *q = out; q && *q; q++) if (*q == '\n') *q = ' ';
  g_unit_prelude = out;
  return 0;
}

char *g_unit_ctypes = NULL;
char *g_unit_syms = NULL;
int g_unit_ncls = 0;
extern const char *g_unit_name;

static char *json_str(char *out, const char *s) {
  out = app(out, "\"", 1);
  for (const char *p = s ? s : ""; *p; p++) {
    char b[8];
    if (*p == '"' || *p == '\\') { b[0] = '\\'; b[1] = *p; b[2] = 0; }
    else if (*p == '\t') strcpy(b, "\\t");
    else { b[0] = *p; b[1] = 0; }
    out = app(out, b, strlen(b));
  }
  return app(out, "\"", 1);
}

static char *raw(char *out, const char *s) { return app(out, s, strlen(s)); }

char *unit_manifest_json(const char *abi) {
  char *o = raw(NULL, "{\n  \"unit\": ");
  char b[256];
  o = json_str(o, g_unit_name);
  snprintf(b, sizeof b, ",\n  \"base\": %d,\n  \"ncls\": %d,\n  \"fingerprint\": ", g_unit_base, g_unit_ncls);
  o = raw(o, b);
  o = json_str(o, g_unit_iface ? g_unit_iface->fingerprint : "");
  o = raw(o, ",\n  \"inline_fingerprint\": ");
  o = json_str(o, g_unit_iface && g_unit_iface->inline_fingerprint ? g_unit_iface->inline_fingerprint : "");
  o = raw(o, ",\n  \"abi\": ");
  o = json_str(o, abi);
  o = raw(o, ",\n  \"imports\": [");
  for (int i = 0; i < g_unit_nuses; i++) {
    UnitIface *u = g_unit_uses[i];
    o = raw(o, i ? ",\n    {\"unit\": " : "\n    {\"unit\": ");
    o = json_str(o, u->unit);
    o = raw(o, ", \"fingerprint\": ");
    o = json_str(o, u->fingerprint);
    o = raw(o, ", \"inline_fingerprint\": ");
    o = json_str(o, u->inline_fingerprint ? u->inline_fingerprint : "");
    o = raw(o, u->contract ? ", \"contract\": true}" : "}");   /* (no unit to link) */
  }
  o = raw(o, g_unit_nuses ? "\n  ],\n  \"classes\": [" : "],\n  \"classes\": [");
  for (int i = 0; g_unit_iface && i < g_unit_iface->ncls; i++) {
    o = raw(o, i ? ", " : "");
    o = json_str(o, g_unit_iface->cls[i]);
  }
  o = raw(o, "],\n  \"sigs\": [");
  for (int i = 0; g_unit_iface && i < g_unit_iface->nm; i++) {
    UnitIfaceMethod *m = &g_unit_iface->m[i];
    char *l = NULL;
    l = raw(l, m->cls); l = raw(l, m->single ? "." : "#"); l = raw(l, m->name); l = raw(l, " "); l = raw(l, m->sig);
    o = raw(o, i ? ",\n    " : "\n    ");
    o = json_str(o, l);
    free(l);
  }
  o = raw(o, g_unit_iface && g_unit_iface->nm ? "\n  ],\n  \"symbols\": [" : "],\n  \"symbols\": [");
  { int first = 1;
    for (char *p = g_unit_syms; p && *p;) {
      char *e = strchr(p, '\n');
      size_t n = e ? (size_t)(e - p) : strlen(p);
      char *one = sp_xmalloc(n + 1);
      memcpy(one, p, n); one[n] = 0;
      o = raw(o, first ? "" : ", ");
      first = 0;
      o = json_str(o, one);
      free(one);
      p = e ? e + 1 : p + n;
    } }
  o = raw(o, "],\n  \"ctypes\": [");
  int first = 1;
  for (char *p = g_unit_ctypes; p && *p;) {
    char *e = strchr(p, '\n');
    size_t n = e ? (size_t)(e - p) : strlen(p);
    char line[2048];
    snprintf(line, sizeof line, "%.*s", (int)n, p);
    o = raw(o, first ? "\n    " : ",\n    ");
    first = 0;
    o = json_str(o, line);
    p = e ? e + 1 : p + n;
  }
  o = raw(o, first ? "]\n}\n" : "\n  ]\n}\n");
  return o;
}

/* The prelude's first pad module must take class id 0, or the stubs and
   the unit's classes come out at other ids than their units give them. A
   builtin library the entry mentions (builtins/enumerable.rb) defines its
   modules first; then the compile starts again with that many pads fewer
   (SPINEL_UNIT_SHIFT), which unit_prelude_build reads. */
char **g_unit_argv;
void unit_pad_check(const char *name, int id) {
  if (!g_unit_prelude || strcmp(name, "SpinelUnitBase") || !g_unit_argv) return;
  const char *sh = getenv("SPINEL_UNIT_SHIFT");
  if (id == (sh ? atoi(sh) : 0)) return;
  if (sh) { fprintf(stderr, "spinel: --unit: the class ids moved again (%d); cannot place the unit\n", id); exit(1); }
  char b[32];
  snprintf(b, sizeof b, "%d", id);
  setenv("SPINEL_UNIT_SHIFT", b, 1);
  for (int i = 0; i < g_unit_nuses; i++) if (g_unit_uses[i]->stub_path) remove(g_unit_uses[i]->stub_path);
  fflush(NULL);
  execvp(g_unit_argv[0], g_unit_argv);
  perror("spinel: exec");
  exit(1);
}
