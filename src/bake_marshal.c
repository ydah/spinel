/* The Marshal bytes of a baked constant read back into a compile-time
   value, Mv (bake.h, ct_value.h). Format 4.8, as CRuby and the runtime of
   spinel write it: nil, true, false, Integer (Fixnum and Bignum), Float,
   String (with its encoding), Symbol, Array, Hash, Range, and an object of
   a class of the program. A second reference to an object (a link) answers
   the same Mv: an Array, Hash or object shares its storage `a`, a String its
   bytes `s`. A cycle reads back as one. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bake.h"
#include "types.h"

typedef struct {
  const unsigned char *p, *e;
  const char *fz;          /* the frozen? flags left (bake.c's walk) */
  int nofz;                /* inside an object's instance variables: no flag */
  Mv *obj; int nobj, cobj; /* the objects met, by Marshal's index */
  char **sym; int nsym, csym;
  char *err;
} MR;

static int mr_fail(MR *r, const char *msg) {
  if (!r->err) r->err = sp_xstrdup(msg);
  return 0;
}
static int mr_byte(MR *r, int *c) {
  if (r->p >= r->e) return mr_fail(r, "the bytes end early");
  *c = *r->p++;
  return 1;
}
/* Marshal's packed integer */
static int mr_long(MR *r, long long *out) {
  int c;
  if (!mr_byte(r, &c)) return 0;
  signed char b = (signed char)c;
  if (b == 0) { *out = 0; return 1; }
  if (b >= 5) { *out = b - 5; return 1; }
  if (b <= -5) { *out = b + 5; return 1; }
  long long x = 0;
  int n = b > 0 ? b : -b;
  for (int i = 0; i < n; i++) {
    if (!mr_byte(r, &c)) return 0;
    x |= (long long)c << (8 * i);
  }
  if (b < 0) x -= 1LL << (8 * n);
  *out = x;
  return 1;
}
static int mr_bytes(MR *r, const char **s, size_t *n) {
  long long len;
  if (!mr_long(r, &len)) return 0;
  if (len < 0 || len > r->e - r->p) return mr_fail(r, "a length past the end");
  *s = (const char *)r->p; *n = (size_t)len;
  r->p += len;
  return 1;
}
static int mr_frozen(MR *r) {
  if (r->nofz || !r->fz || !*r->fz) return 0;
  return *r->fz++ == '1';
}
static int mr_add_obj(MR *r, Mv v) {
  SP_VEC_ENSURE(r->obj, r->cobj, r->nobj + 1, 64);
  r->obj[r->nobj] = v;
  return r->nobj++;
}
static int mr_symbol(MR *r, char **out) {
  int c;
  if (!mr_byte(r, &c)) return 0;
  if (c == ';') {
    long long i;
    if (!mr_long(r, &i)) return 0;
    if (i < 0 || i >= r->nsym) return mr_fail(r, "a link to no Symbol");
    *out = r->sym[i];
    return 1;
  }
  int enc = c == 'I';
  if (enc && !mr_byte(r, &c)) return 0;
  if (c != ':') return mr_fail(r, "not a Symbol where one belongs");
  const char *s; size_t n;
  if (!mr_bytes(r, &s, &n)) return 0;
  char *t = sp_xmalloc(n + 1);
  memcpy(t, s, n); t[n] = 0;
  SP_VEC_ENSURE(r->sym, r->csym, r->nsym + 1, 64);
  r->sym[r->nsym++] = t;
  if (enc) {   /* the encoding of a Symbol: E true */
    long long k;
    if (!mr_long(r, &k)) return 0;
    for (long long j = 0; j < k; j++) {
      char *nm; int b;
      if (!mr_symbol(r, &nm) || !mr_byte(r, &b)) return 0;
    }
  }
  *out = t;
  return 1;
}
static int mr_value(MR *r, Mv *out);
/* the value of instance variables k: read, no flags */
static int mr_ivar_value(MR *r, Mv *out) {
  r->nofz++;
  int ok = mr_value(r, out);
  r->nofz--;
  return ok;
}
static int mr_value(MR *r, Mv *out) {
  int c;
  if (!mr_byte(r, &c)) return 0;
  Mv v = mv_nil();
  switch (c) {
  case '0': v.frozen = mr_frozen(r); break;
  case 'T': v.k = MV_TRUE; v.frozen = mr_frozen(r); break;
  case 'F': v.k = MV_FALSE; v.frozen = mr_frozen(r); break;
  case 'i': v.k = MV_INT; v.frozen = mr_frozen(r); if (!mr_long(r, &v.i)) return 0; break;
  case ':': case ';': {
    r->p--;
    char *s;
    if (!mr_symbol(r, &s)) return 0;
    v = mv_str(s, strlen(s), MV_SYM);
    v.frozen = mr_frozen(r);
    break;
  }
  case '@': {
    long long i;
    if (!mr_long(r, &i)) return 0;
    if (i < 0 || i >= r->nobj) return mr_fail(r, "a link to no object");
    v = r->obj[i];
    /* the walk of bake.c counts each visit of an object but a second one
       of an Array or Hash */
    if (v.k != MV_ARR && v.k != MV_HASH) (void)mr_frozen(r);
    break;
  }
  case 'f': {
    const char *s; size_t n;
    v.k = MV_FLOAT; v.frozen = mr_frozen(r);
    if (!mr_bytes(r, &s, &n)) return 0;
    char t[64];
    snprintf(t, sizeof t, "%.*s", (int)(n < 63 ? n : 63), s);
    v.f = !strcmp(t, "inf") ? INFINITY : !strcmp(t, "-inf") ? -INFINITY : !strcmp(t, "nan") ? NAN : strtod(t, NULL);
    mr_add_obj(r, v);
    break;
  }
  case 'l': {
    int sign;
    long long words;
    v.k = MV_BIG; v.frozen = mr_frozen(r);
    if (!mr_byte(r, &sign) || !mr_long(r, &words)) return 0;
    if (words < 0 || words * 2 > r->e - r->p) return mr_fail(r, "a Bignum past the end");
    v.i = sign == '-' ? -1 : 1;
    v.slen = (size_t)words * 2;
    v.s = sp_xmalloc(v.slen + 1);
    memcpy(v.s, r->p, v.slen);
    r->p += v.slen;
    mr_add_obj(r, v);
    break;
  }
  case '"': {
    const char *s; size_t n;
    int fz = mr_frozen(r);
    if (!mr_bytes(r, &s, &n)) return 0;
    v = mv_str(s, n, MV_STR);
    v.frozen = fz;
    v.i = 1;   /* no encoding: binary */
    mr_add_obj(r, v);
    break;
  }
  case 'I': {   /* an object, then its encoding */
    int idx = r->nobj;
    if (!mr_value(r, &v)) return 0;
    long long k;
    if (!mr_long(r, &k)) return 0;
    for (long long j = 0; j < k; j++) {
      char *nm; Mv x;
      if (!mr_symbol(r, &nm) || !mr_ivar_value(r, &x)) return 0;
      /* E true: UTF-8; E false: US-ASCII; encoding: another */
      if (!strcmp(nm, "E")) v.i = x.k == MV_TRUE ? 0 : 2;
      else if (!strcmp(nm, "encoding")) v.i = 3;
      else return mr_fail(r, "an instance variable on a String");
    }
    if (idx < r->nobj) r->obj[idx] = v;
    break;
  }
  case '[': {
    long long n;
    v.k = MV_ARR; v.frozen = mr_frozen(r);
    if (!mr_long(r, &n)) return 0;
    if (n < 0 || n > r->e - r->p) return mr_fail(r, "an Array past the end");
    v.n = (int)n;
    v.a = sp_xcalloc((size_t)n + 1, sizeof(Mv));
    int idx = mr_add_obj(r, v);
    for (long long i = 0; i < n; i++) if (!mr_value(r, &v.a[i])) return 0;
    r->obj[idx] = v;
    break;
  }
  case '{': {
    long long n;
    v.k = MV_HASH; v.frozen = mr_frozen(r);
    if (!mr_long(r, &n)) return 0;
    if (n < 0 || n > r->e - r->p) return mr_fail(r, "a Hash past the end");
    v.n = (int)n;
    v.a = sp_xcalloc((size_t)n * 2 + 1, sizeof(Mv));
    int idx = mr_add_obj(r, v);
    for (long long i = 0; i < 2 * n; i++) if (!mr_value(r, &v.a[i])) return 0;
    r->obj[idx] = v;
    break;
  }
  case 'o': {
    char *cls;
    long long n;
    v.k = MV_OBJ; v.frozen = mr_frozen(r);
    if (!mr_symbol(r, &cls) || !mr_long(r, &n)) return 0;
    if (n < 0 || n > r->e - r->p) return mr_fail(r, "an object past the end");
    v.s = cls; v.slen = strlen(cls); v.n = (int)n;
    v.a = sp_xcalloc((size_t)n * 2 + 1, sizeof(Mv));
    int idx = mr_add_obj(r, v);
    for (long long i = 0; i < n; i++) {
      char *nm;
      if (!mr_symbol(r, &nm)) return 0;
      v.a[2 * i] = mv_str(nm, strlen(nm), MV_SYM);
      if (!mr_ivar_value(r, &v.a[2 * i + 1])) return 0;
    }
    /* a Range: its begin, its end, and whether it leaves the end out */
    if (!strcmp(cls, "Range") && n == 3) {
      Mv rg = v;
      rg.k = MV_RANGE; rg.s = NULL; rg.slen = 0; rg.n = 2;
      rg.a = sp_xcalloc(3, sizeof(Mv));
      for (int i = 0; i < 3; i++) {
        const char *nm = v.a[2 * i].s;
        Mv x = v.a[2 * i + 1];
        if (!strcmp(nm, "excl")) rg.i = x.k == MV_TRUE;
        else if (!strcmp(nm, "begin")) rg.a[0] = x;
        else if (!strcmp(nm, "end")) rg.a[1] = x;
      }
      v = rg;
    }
    r->obj[idx] = v;
    break;
  }
  default: {
    char m[64];
    snprintf(m, sizeof m, "a value of type '%c' (0x%02x), which a baked value does not hold", c >= 32 && c < 127 ? c : '?', c);
    return mr_fail(r, m);
  }
  }
  *out = v;
  return 1;
}

int bake_marshal_read(const unsigned char *p, size_t n, const char *frozen, Mv *out, char **err) {
  MR r;
  memset(&r, 0, sizeof r);
  r.p = p; r.e = p + n; r.fz = frozen;
  int ok = 1;
  if (n < 2 || p[0] != 4 || p[1] != 8) ok = mr_fail(&r, "not Marshal 4.8");
  else {
    r.p += 2;
    ok = mr_value(&r, out);
    if (ok && r.p != r.e) ok = mr_fail(&r, "bytes after the value");
  }
  free(r.obj);
  free(r.sym);
  if (!ok && err) *err = r.err;
  else free(r.err);
  return ok;
}

/* ---- printing, for the test (--bake-read-marshal) */
typedef struct { const void **p; int n, cap; } Seen;
static int seen_index(Seen *s, const void *k) {
  for (int i = 0; i < s->n; i++) if (s->p[i] == k) return i;
  return -1;
}
/* the decimal digits of a Bignum's magnitude */
static void big_dec(Mv v, MvBuf *b) {
  size_t n = v.slen;
  unsigned char *m = sp_xmalloc(n + 1);
  memcpy(m, v.s, n);
  char *d = sp_xmalloc(n * 3 + 2);
  size_t nd = 0;
  for (;;) {
    int zero = 1;
    unsigned rem = 0;
    for (size_t i = n; i-- > 0;) {
      unsigned cur = rem * 256 + m[i];
      m[i] = (unsigned char)(cur / 10);
      rem = cur % 10;
      if (m[i]) zero = 0;
    }
    d[nd++] = (char)('0' + rem);
    if (zero) break;
  }
  if (v.i < 0) mvb_puts(b, "-");
  while (nd) mvb_putn(b, &d[--nd], 1);
  free(m); free(d);
}
static void mv_print(Mv v, MvBuf *b, Seen *seen, Seen *shared) {
  char t[64];
  const void *id = v.k == MV_STR ? (const void *)v.s : (v.k == MV_ARR || v.k == MV_HASH || v.k == MV_OBJ) ? (const void *)v.a : NULL;
  if (id) {
    int i = seen_index(seen, id);
    if (i >= 0) {   /* the second reference to an object: its label */
      int j = seen_index(shared, id);
      snprintf(t, sizeof t, "#%d", j);
      mvb_puts(b, t);
      return;
    }
    SP_VEC_ENSURE(seen->p, seen->cap, seen->n + 1, 16);
    seen->p[seen->n++] = id;
    int j = seen_index(shared, id);
    if (j >= 0) { snprintf(t, sizeof t, "#%d=", j); mvb_puts(b, t); }
  }
  switch (v.k) {
  case MV_FLOAT:
    if (isnan(v.f)) mvb_puts(b, "NaN");
    else if (isinf(v.f)) mvb_puts(b, v.f > 0 ? "Infinity" : "-Infinity");
    else {
      snprintf(t, sizeof t, "%.17g", v.f);
      if (!strpbrk(t, ".e")) strcat(t, ".0");
      mvb_puts(b, t);
    }
    break;
  case MV_BIG: big_dec(v, b); break;
  case MV_RANGE:
    mvb_puts(b, "(");
    mv_print(v.a[0], b, seen, shared);
    mvb_puts(b, v.i ? "..." : "..");
    mv_print(v.a[1], b, seen, shared);
    mvb_puts(b, ")");
    break;
  case MV_OBJ:
    mvb_puts(b, "#<");
    mvb_puts(b, v.s);
    for (int i = 0; i < v.n; i++) {
      mvb_puts(b, i ? ", " : " ");
      mvb_puts(b, v.a[2 * i].s);
      mvb_puts(b, "=");
      mv_print(v.a[2 * i + 1], b, seen, shared);
    }
    mvb_puts(b, ">");
    break;
  case MV_ARR:
    mvb_puts(b, "[");
    for (int i = 0; i < v.n; i++) { if (i) mvb_puts(b, ", "); mv_print(v.a[i], b, seen, shared); }
    mvb_puts(b, "]");
    break;
  case MV_HASH:
    mvb_puts(b, "{");
    for (int i = 0; i < v.n; i++) {
      if (i) mvb_puts(b, ", ");
      mv_print(v.a[2 * i], b, seen, shared);
      mvb_puts(b, " => ");
      mv_print(v.a[2 * i + 1], b, seen, shared);
    }
    mvb_puts(b, "}");
    break;
  default: mv_inspect(v, b); break;
  }
  if (v.frozen && v.k != MV_INT && v.k != MV_SYM && v.k != MV_NIL && v.k != MV_TRUE && v.k != MV_FALSE &&
      v.k != MV_FLOAT && v.k != MV_BIG)
    mvb_puts(b, ".freeze");
}
/* the objects referenced twice, in the order they are first met */
static void mv_shared(Mv v, Seen *seen, Seen *shared) {
  const void *id = v.k == MV_STR ? (const void *)v.s : (v.k == MV_ARR || v.k == MV_HASH || v.k == MV_OBJ || v.k == MV_RANGE) ? (const void *)v.a : NULL;
  if (!id) return;
  if (seen_index(seen, id) >= 0) {
    if (seen_index(shared, id) < 0) { SP_VEC_ENSURE(shared->p, shared->cap, shared->n + 1, 16); shared->p[shared->n++] = id; }
    return;
  }
  SP_VEC_ENSURE(seen->p, seen->cap, seen->n + 1, 16);
  seen->p[seen->n++] = id;
  int m = v.k == MV_HASH || v.k == MV_OBJ ? 2 * v.n : v.n;
  for (int i = 0; i < m; i++) mv_shared(v.a[i], seen, shared);
}
void bake_mv_print(Mv v, MvBuf *b) {
  Seen seen = {0}, shared = {0}, seen2 = {0};
  mv_shared(v, &seen, &shared);
  mv_print(v, b, &seen2, &shared);
  free(seen.p); free(shared.p); free(seen2.p);
}

/* --bake-read-marshal FILE [FLAGS]: the value FILE holds, printed */
int bake_read_marshal_main(const char *path, const char *flags) {
  FILE *f = fopen(path, "rb");
  if (!f) { fprintf(stderr, "spinel: cannot read %s\n", path); return 1; }
  MvBuf in = {0};
  char buf[65536];
  size_t k;
  while ((k = fread(buf, 1, sizeof buf, f)) > 0) mvb_putn(&in, buf, k);
  fclose(f);
  Mv v;
  char *err = NULL;
  if (!bake_marshal_read((const unsigned char *)in.p, in.len, flags, &v, &err)) {
    fprintf(stderr, "spinel: %s: %s\n", path, err ? err : "unreadable");
    return 1;
  }
  MvBuf out = {0};
  bake_mv_print(v, &out);
  printf("%s\n", out.p ? out.p : "");
  return 0;
}
