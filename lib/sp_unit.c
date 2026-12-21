/* lib/sp_unit.c -- the units of a process (sp_unit.h).

   The runtime has one hook of each kind. The root kernel sets them first;
   each unit that joins sets its own in its sp_tu_init, and sp_unit_join
   takes them off again. In their place go the functions below, which pass
   a class id of a unit to that unit's hook and any other id to the root's.
   A program with no unit never calls into this file, so it does not link
   it. */
#define SPINEL_EXT_HOST 1
#include "sp_compat.h"
#undef SP_CONSTRUCTOR
#define SP_CONSTRUCTOR SP_UNUSED
#define sp_sym_to_s sp_unit_rt_sym_to_s
#define sp_class_to_s sp_unit_rt_class_to_s
#define sp_sym_intern sp_unit_rt_sym_intern
#define sp_sym_intern_n sp_unit_rt_sym_intern_n
#include "spinel_rt.h"
#include "sp_unit.h"
#ifndef _WIN32
#include <dlfcn.h>
#endif

static sp_unit_rec *sp_units;
static sp_unit_hooks sp_unit_root;   /* the root's hooks, before the first unit */
static int sp_unit_rooted;

sp_unit_rec *sp_unit_of(sp_int cls_id) {
  cls_id = sp_rtclass_site(cls_id);   /* a Class.new class is its site's unit's */
  if (cls_id >= SP_SCLASS_OFF) cls_id -= SP_SCLASS_OFF;   /* a singleton class is its class's unit's */
  for (sp_unit_rec *u = sp_units; u; u = u->next)
    if (cls_id >= u->base && cls_id < u->ncls) return u;
  return NULL;
}

static const char *sp_unit_d_class_name(sp_Class c) {
  if (c.name) return c.name;
  sp_unit_rec *u = sp_unit_of(c.cls_id);
  const char *(*f)(sp_Class) = u && u->class_name ? u->class_name : sp_unit_root.class_name;
  return f ? f(c) : sp_str_empty;
}
static sp_RbVal sp_unit_d_obj_inspect(int id, void *p, int *found) {
  sp_unit_rec *u = sp_unit_of(id);
  sp_RbVal (*f)(int, void *, int *) = u && u->obj_inspect ? u->obj_inspect : sp_unit_root.obj_inspect;
  if (f) return f(id, p, found);
  *found = 0;
  return sp_box_nil();
}
static sp_RbVal sp_unit_d_obj_to_s(int id, void *p, int *found) {
  sp_unit_rec *u = sp_unit_of(id);
  sp_RbVal (*f)(int, void *, int *) = u && u->obj_to_s ? u->obj_to_s : sp_unit_root.obj_to_s;
  if (f) return f(id, p, found);
  *found = 0;
  return sp_box_nil();
}
static const char *sp_unit_d_obj_cls_name(int id) {
  sp_unit_rec *u = sp_unit_of(id);
  const char *(*f)(int) = u && u->obj_cls_name ? u->obj_cls_name : sp_unit_root.obj_cls_name;
  return f ? f(id) : NULL;
}
static void sp_unit_d_mark_globals(void) {
  if (sp_unit_root.mark_globals) sp_unit_root.mark_globals();
  for (sp_unit_rec *u = sp_units; u; u = u->next)
    if (u->mark_globals) u->mark_globals();
}
/* An exception class is known by its name: the first unit that knows it
   answers its parent, else the root. */
static const char *sp_unit_d_exc_parent(const char *name) {
  for (sp_unit_rec *u = sp_units; u; u = u->next)
    if (u->exc_parent) {
      const char *p = u->exc_parent(name);
      if (p) return p;
    }
  return sp_unit_root.exc_parent ? sp_unit_root.exc_parent(name) : NULL;
}


/* The other hooks a unit's sp_tu_init sets, each passed on by the class id
   its arguments carry (K: an int id; V: a value's cls_id; C: a class; E:
   an exception class's name, or an exception object). A hook goes to the
   unit that owns the id; else to the root's; else to any unit's, whose
   switch answers an id it does not know as the runtime would without it. */
#define SP_UNIT_VKEY(v) ((sp_int)(v).cls_id)
#define SP_UNIT_OKEY(a, b) ((a).tag == SP_TAG_OBJ ? (a).cls_id : (b).cls_id)
#define SP_UNIT_HOOKS(X) \
  X(blank_slate,       sp_blank_slate_fn,        int,            (int id, const char *m),                         (id, m),                 K, id) \
  X(class_kind_of_name, sp_class_kind_of_name_fn, int,           (int id, const char *nm),                        (id, nm),                K, id) \
  X(class_le_id,       sp_class_le_id_fn,        int,            (int id, int sup),                               (id, sup),               K, id) \
  X(cls_reopen,        sp_cls_reopen_fn,         int,            (int id),                                        (id),                    K, id) \
  X(cls_visible,       sp_cls_visible_fn,        int,            (int id),                                        (id),                    K, id) \
  X(obj_conv,          sp_obj_conv_fn,           int,            (int id, void *p, int w, sp_RbVal *o),           (id, p, w, o),           K, id) \
  X(obj_is_data,       sp_obj_is_data_fn,        int,            (int id),                                        (id),                    K, id) \
  X(obj_to_int,        sp_obj_to_int_fn,         sp_int,         (int id, void *p, int *ok),                      (id, p, ok),             K, id) \
  X(obj_to_path,       sp_obj_to_path_fn,        const char *,   (int id, void *p),                               (id, p),                 K, id) \
  X(obj_to_str,        sp_obj_to_str_fn,         sp_RbVal,       (int id, void *p, int *f),                       (id, p, f),              K, id) \
  X(rtclass_frozen,    sp_rtclass_frozen_fn,     unsigned char *, (sp_int id),                                    (id),                    K, id) \
  X(obj_eql,           sp_obj_eql_hook_lib,      sp_bool,        (int id, void *a, void *b),                      (id, a, b),              K, id) \
  X(obj_hash,          sp_obj_hash_hook_lib,     sp_int,         (int id, void *p),                               (id, p),                 K, id) \
  X(obj_comparable,    sp_obj_comparable_hook_lib, sp_bool,      (int id),                                        (id),                    K, id) \
  X(array_user_inspect, sp_array_user_inspect_fn, const char *,  (sp_RbVal v),                                    (v),                     K, SP_UNIT_VKEY(v)) \
  X(hash_user_inspect, sp_hash_user_inspect_fn,  const char *,   (sp_RbVal v),                                    (v),                     K, SP_UNIT_VKEY(v)) \
  X(str_user_inspect,  sp_str_user_inspect_fn,   const char *,   (sp_RbVal v),                                    (v),                     K, SP_UNIT_VKEY(v)) \
  X(bsub_cls,          sp_bsub_cls_fn,           int,            (sp_RbVal v),                                    (v),                     K, SP_UNIT_VKEY(v)) \
  X(class_cmp,         sp_class_cmp_fn,          sp_RbVal,       (sp_RbVal a, sp_RbVal b),                        (a, b),                  K, SP_UNIT_VKEY(a)) \
  X(obj_deconstruct,   sp_obj_deconstruct_fn,    sp_RbVal,       (sp_RbVal v),                                    (v),                     K, SP_UNIT_VKEY(v)) \
  X(obj_dig,           sp_obj_dig_fn,            sp_RbVal,       (sp_RbVal v, sp_int n, const sp_RbVal *a, int *f), (v, n, a, f),          K, SP_UNIT_VKEY(v)) \
  X(obj_each_a,        sp_obj_each_a_fn,         sp_RbVal,       (sp_RbVal v),                                    (v),                     K, SP_UNIT_VKEY(v)) \
  X(obj_each_gen,      sp_obj_each_gen_fn,       sp_RbVal,       (sp_RbVal v),                                    (v),                     K, SP_UNIT_VKEY(v)) \
  X(obj_rtclass,       sp_obj_rtclass_fn,        sp_int,         (sp_RbVal v),                                    (v),                     K, SP_UNIT_VKEY(v)) \
  X(obj_struct_values, sp_obj_struct_values_fn,  sp_RbVal,       (sp_RbVal v),                                    (v),                     K, SP_UNIT_VKEY(v)) \
  X(obj_to_a,          sp_obj_to_a_fn,           sp_RbVal,       (sp_RbVal v),                                    (v),                     K, SP_UNIT_VKEY(v)) \
  X(obj_to_ary,        sp_obj_to_ary_fn,         sp_RbVal,       (sp_RbVal v),                                    (v),                     K, SP_UNIT_VKEY(v)) \
  X(obj_to_h,          sp_obj_to_h_fn,           sp_RbVal,       (sp_RbVal v),                                    (v),                     K, SP_UNIT_VKEY(v)) \
  X(obj_to_hash,       sp_obj_to_hash_fn,        sp_RbVal,       (sp_RbVal v),                                    (v),                     K, SP_UNIT_VKEY(v)) \
  X(obj_to_json,       sp_obj_to_json_fn,        const char *,   (sp_RbVal v, void *w),                           (v, w),                  K, SP_UNIT_VKEY(v)) \
  X(obj_with,          sp_obj_with_fn,           sp_RbVal,       (sp_RbVal v, sp_RbVal k),                        (v, k),                  K, SP_UNIT_VKEY(v)) \
  X(obj_yields_pair,   sp_obj_yields_pair_fn,    int,            (sp_RbVal v),                                    (v),                     K, SP_UNIT_VKEY(v)) \
  X(user_to_io,        sp_user_to_io_hook,       sp_File *,      (sp_RbVal v),                                    (v),                     K, SP_UNIT_VKEY(v)) \
  X(user_write,        sp_user_write_hook,       sp_bool,        (sp_RbVal v, int n, sp_RbVal *a),                (v, n, a),               K, SP_UNIT_VKEY(v)) \
  X(exc_super_text,    sp_exc_super_text_fn,     const char *,   (sp_RbVal v, sp_RbVal nm),                       (v, nm),                 K, SP_UNIT_VKEY(v)) \
  X(obj_cmp,           sp_obj_cmp_hook_lib,      sp_int,         (sp_RbVal a, sp_RbVal b, sp_bool *c),            (a, b, c),               K, SP_UNIT_OKEY(a, b)) \
  X(obj_eq,            sp_obj_eq_hook_lib,       sp_bool,        (sp_RbVal a, sp_RbVal b),                        (a, b),                  K, SP_UNIT_OKEY(a, b)) \
  X(obj_succ,          sp_obj_succ_hook_lib,     sp_RbVal,       (sp_RbVal v, int pr, sp_bool *ok),               (v, pr, ok),             K, SP_UNIT_VKEY(v)) \
  X(poly_is_a,         sp_poly_is_a_hook_lib,    int,            (sp_RbVal v, sp_Class c),                        (v, c),                  K, SP_UNIT_VKEY(v)) \
  X(bsub_dup,          sp_bsub_dup_hook_lib,     sp_RbVal,       (sp_RbVal v, int k, sp_bool *ok),                (v, k, ok),              K, SP_UNIT_VKEY(v)) \
  X(user_binop,        sp_user_binop_hook_lib,   sp_RbVal,       (const char *op, sp_RbVal a, sp_RbVal b, sp_bool *h), (op, a, b, h),      K, SP_UNIT_OKEY(a, b)) \
  X(user_eql,          sp_user_eql_hook_lib,     sp_RbVal,       (const char *op, sp_RbVal a, sp_RbVal b, sp_bool *h), (op, a, b, h),      K, SP_UNIT_OKEY(a, b)) \
  X(user_coerce,       sp_user_coerce_hook_lib,  sp_RbVal,       (const char *op, sp_RbVal r, sp_RbVal o, sp_bool *h), (op, r, o, h),      K, SP_UNIT_OKEY(o, r)) \
  X(orange_walk,       sp_orange_walk_lib,       sp_PolyArray *, (const sp_ObjRange *r),                          (r),                     K, SP_UNIT_OKEY(r->first, r->last)) \
  X(class_display,     sp_class_display_fn,      const char *,   (sp_Class c),                                    (c),                     K, (sp_int)c.cls_id) \
  X(class_is_module,   sp_class_is_module_fn,    int,            (sp_Class c),                                    (c),                     K, (sp_int)c.cls_id) \
  X(class_user_inspect, sp_class_user_inspect_fn, sp_RbVal,      (sp_Class c, int *f),                            (c, f),                  K, (sp_int)c.cls_id) \
  X(class_user_to_s,   sp_class_user_to_s_fn,    sp_RbVal,       (sp_Class c, int *f),                            (c, f),                  K, (sp_int)c.cls_id) \
  X(class_user_to_str, sp_class_user_to_str_fn,  sp_RbVal,       (sp_Class c, int *f),                            (c, f),                  K, (sp_int)c.cls_id) \
  X(class_user_to_hash, sp_class_user_to_hash_fn, sp_RbVal,      (sp_Class c, int *f),                            (c, f),                  K, (sp_int)c.cls_id) \
  X(class_inspect_name, sp_class_inspect_name_fn, const char *,  (sp_Class c),                                    (c),                     K, (sp_int)c.cls_id) \
  X(bivar_nstatic,     sp_bivar_nstatic_fn,      int64_t,        (const void *p, int id),                         (p, id),                 K, id) \
  X(builtin_display,   sp_builtin_display_fn,    sp_RbVal,       (sp_RbVal v, int i, int *f),                     (v, i, f),               K, SP_UNIT_VKEY(v)) \
  X(user_exc_layout,   sp_user_exc_layout_fn,    size_t,         (const char *nm, void (**i)(void *)),            (nm, i),                 E, nm) \
  X(user_exc_mod_match, sp_user_exc_mod_match_fn, int,           (const char *nm, const char *md),                (nm, md),                E, nm) \
  X(user_exc_modules,  sp_user_exc_modules_fn,   const char *const *, (const char *nm),                           (nm),                    E, nm) \
  X(user_exc_new,      sp_user_exc_new_fn,       void *,         (const char *nm, sp_int n, const sp_RbVal *a),   (nm, n, a),              E, nm) \
  X(user_exc_reinit,   sp_user_exc_reinit_fn,    void *,         (const char *nm, const char *m, void *o),        (nm, m, o),              E, nm) \
  X(user_exc_message,  sp_user_exc_message_fn,   const char *,   (sp_Exception *e),                               (e),                     E, e->cls_name) \
  X(user_exc_to_s,     sp_user_exc_to_s_fn,      const char *,   (sp_Exception *e),                               (e),                     E, e->cls_name) \
  X(exc_ivar_get,      sp_exc_ivar_get_fn,       int,            (void *e, const char *iv, sp_RbVal *o),          (e, iv, o),              E, ((sp_Exception *)e)->cls_name)
#define SP_UNIT_VHOOKS(X) \
  X(user_aset,         sp_user_aset_hook_lib,    (sp_RbVal r, sp_RbVal k, sp_RbVal v, sp_bool *h), (r, k, v, h),   K, SP_UNIT_VKEY(r)) \
  X(user_init_copy,    sp_user_init_copy_hook_lib, (sp_RbVal a, sp_RbVal b, int k), (a, b, k),                   K, SP_UNIT_VKEY(a)) \
  X(user_exc_ivinit,   sp_user_exc_ivinit_fn,    (void *e),                         (e),                         E, ((sp_Exception *)e)->cls_name) \
  X(exc_bivar_copy,    sp_exc_bivar_copy_fn,     (void *a, void *b),                (a, b),                      E, ((sp_Exception *)a)->cls_name)

enum {
#define SP_UNIT_IX(n, ...) SP_UH_##n,
  SP_UNIT_HOOKS(SP_UNIT_IX) SP_UNIT_VHOOKS(SP_UNIT_IX)
#undef SP_UNIT_IX
  SP_UH_N
};

static void *sp_unit_pick(int i, sp_unit_rec *u) {
  if (u && u->h[i]) return u->h[i];
  if (sp_unit_root.h[i]) return sp_unit_root.h[i];
  for (u = sp_units; u; u = u->next) if (u->h[i]) return u->h[i];
  return NULL;
}
/* the unit that has an exception class of that name, or NULL */
static sp_unit_rec *sp_unit_of_exc(const char *name) {
  for (sp_unit_rec *u = sp_units; u && name; u = u->next)
    if (u->exc_parent && u->exc_parent(name)) return u;
  return NULL;
}
#define SP_UNIT_OWNER_K(key) sp_unit_of(key)
#define SP_UNIT_OWNER_E(key) sp_unit_of_exc(key)
#define SP_UNIT_D(n, hook, ret, params, args, kind, key) \
  static ret sp_unit_d_##n params { \
    ret (*fn_) params = (ret (*) params)sp_unit_pick(SP_UH_##n, SP_UNIT_OWNER_##kind(key)); \
    return fn_ args; \
  }
#define SP_UNIT_DV(n, hook, params, args, kind, key) \
  static void sp_unit_d_##n params { \
    void (*fn_) params = (void (*) params)sp_unit_pick(SP_UH_##n, SP_UNIT_OWNER_##kind(key)); \
    fn_ args; \
  }
SP_UNIT_HOOKS(SP_UNIT_D)
SP_UNIT_VHOOKS(SP_UNIT_DV)
_Static_assert(SP_UH_N <= SP_UNIT_NHOOKS, "SP_UNIT_NHOOKS");

void sp_unit_save(sp_unit_hooks *h) {
  h->class_name = sp_class_name_fn;
  h->obj_inspect = sp_obj_inspect_fn;
  h->obj_to_s = sp_obj_to_s_fn;
  h->obj_cls_name = sp_obj_cls_name_fn;
  h->mark_globals = sp_gc_mark_globals_hook;
  h->exc_parent = sp_user_exc_parent_fn;
#define SP_UNIT_SAVE1(n, hook, ...) h->h[SP_UH_##n] = (void *)hook;
  SP_UNIT_HOOKS(SP_UNIT_SAVE1) SP_UNIT_VHOOKS(SP_UNIT_SAVE1)
#undef SP_UNIT_SAVE1
}

/* (a hook the unit did not set stays as it was) */
#define SP_UNIT_TAKE(field, hook, disp) \
  do { if (hook != h->field) { u->field = hook; hook = disp; } else u->field = NULL; } while (0)

/* an exception class of a unit, for the runtime's table of the root's */
static int sp_unit_exc_sub(sp_int id) {
  sp_unit_rec *u = sp_unit_of(id);
  for (sp_int i = 0; u && u->exc_ids && i < *u->exc_n; i++)
    if (u->exc_ids[i] == id) return 1;
  return 0;
}

/* `k.new` on another unit's class: its owner makes the object */
static int sp_unit_new(sp_RbVal cls, sp_int argc, const sp_RbVal *av, sp_RbVal *out) {
  sp_unit_rec *u = sp_unit_of(cls.cls_id);
  return u && u->send && u->send(cls, "new", (int)argc, av, out);
}

void sp_unit_join(sp_unit_rec *u, const sp_unit_hooks *h) {
  if (!sp_unit_rooted) { sp_unit_root = *h; sp_unit_rooted = 1; }
  for (sp_unit_rec *o = sp_units; o; o = o->next)
    if (u->base < o->ncls && o->base < u->ncls) {
      fprintf(stderr, "spinel: unit %s: its class ids %d..%d meet those of unit %s (%d..%d); "
                      "compile one with another --unit-base\n",
              u->name, u->base, u->ncls - 1, o->name, o->base, o->ncls - 1);
      exit(1);
    }
  SP_UNIT_TAKE(class_name, sp_class_name_fn, sp_unit_d_class_name);
  SP_UNIT_TAKE(obj_inspect, sp_obj_inspect_fn, sp_unit_d_obj_inspect);
  SP_UNIT_TAKE(obj_to_s, sp_obj_to_s_fn, sp_unit_d_obj_to_s);
  SP_UNIT_TAKE(obj_cls_name, sp_obj_cls_name_fn, sp_unit_d_obj_cls_name);
  SP_UNIT_TAKE(mark_globals, sp_gc_mark_globals_hook, sp_unit_d_mark_globals);
  SP_UNIT_TAKE(exc_parent, sp_user_exc_parent_fn, sp_unit_d_exc_parent);
#define SP_UNIT_TAKE1(n, hook, ...) \
  if ((void *)hook != h->h[SP_UH_##n]) { u->h[SP_UH_##n] = (void *)hook; hook = sp_unit_d_##n; } \
  else u->h[SP_UH_##n] = NULL;
  SP_UNIT_HOOKS(SP_UNIT_TAKE1) SP_UNIT_VHOOKS(SP_UNIT_TAKE1)
#undef SP_UNIT_TAKE1
  u->next = sp_units;
  sp_units = u;
  sp_unit_new_hook = sp_unit_new;
  sp_exc_subclass_more_fn = sp_unit_exc_sub;
}

/* A unit's sp_class_to_s names its own classes, and asks here for any
   other: a class of the root or of another unit. */
const char *sp_unit_class_name(sp_Class c) {
  static SP_TLS int busy;   /* (an id of the asking unit that it has no name for) */
  if (busy) return sp_str_empty;
  busy = 1;
  const char *r = sp_class_name_fn ? sp_class_name_fn(c) : sp_str_empty;
  busy = 0;
  return r;
}

sp_RbVal sp_unit_send(const char *name, sp_RbVal recv, int argc, const sp_RbVal *argv) {
  sp_unit_rec *u = recv.tag == SP_TAG_OBJ || recv.tag == SP_TAG_CLASS ? sp_unit_of(recv.cls_id) : NULL;
  sp_RbVal out = sp_box_nil();
  if (u && u->send && u->send(recv, name, argc, argv, &out)) return out;
  sp_raise_nomethod(sp_nomethod_msg_args(name, recv, argc, argv));
  return out;
}

/* The string value of "key" in a manifest, in buf; "" when none. */
static const char *sp_unit_jstr(const char *j, const char *key, char *buf, size_t cap) {
  char k[64];
  snprintf(k, sizeof k, "\"%s\": \"", key);
  const char *p = strstr(j, k);
  size_t n = 0;
  if (p)
    for (p += strlen(k); *p && *p != '"' && n + 1 < cap; p++) {
      if (*p == '\\' && p[1]) p++;
      buf[n++] = *p;
    }
  buf[n] = 0;
  return buf;
}
static int sp_unit_jint(const char *j, const char *key) {
  char k[64];
  snprintf(k, sizeof k, "\"%s\": ", key);
  const char *p = strstr(j, k);
  return p ? atoi(p + strlen(k)) : -1;
}

static void sp_unit_refuse(const char *path, const char *why) {
  sp_raise_cls("LoadError", sp_sprintf("%s: %s", path, why));
}

sp_Class sp_unit_load(const char *path, const char *self, const char *contract) {
#ifdef _WIN32
  sp_unit_refuse(path, "loading a unit is not supported on this platform");
  return (sp_Class){0, NULL};
#else
  /* the unit's name: the file's, less a `lib` and the extensions */
  const char *bn = strrchr(path, '/');
  bn = bn ? bn + 1 : path;
  if (!strncmp(bn, "lib", 3)) bn += 3;
  char name[256];
  size_t nn = strcspn(bn, ".");
  if (nn == 0 || nn >= sizeof name) sp_unit_refuse(path, "no unit name in the file name");
  memcpy(name, bn, nn);
  name[nn] = 0;
  FILE *f = fopen(path, "rb");
  if (!f) sp_unit_refuse(path, "no such file");
  fclose(f);
  void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!h) sp_unit_refuse(path, dlerror());
  char sym[300];
  snprintf(sym, sizeof sym, "%s_unit_manifest", name);
  const char *m = (const char *)dlsym(h, sym);
  snprintf(sym, sizeof sym, "%s_unit_cabi", name);
  const char *cabi = (const char *)dlsym(h, sym);
  snprintf(sym, sizeof sym, "%s_init", name);
  void (*init)(void) = (void (*)(void))dlsym(h, sym);
  if (!m || !cabi || !init) sp_unit_refuse(path, sp_sprintf("not a unit named %s (spinel --unit %s)", name, name));
  char a[512], b[512];
  if (strcmp(sp_unit_jstr(m, "abi", a, sizeof a), sp_unit_jstr(self, "abi", b, sizeof b)))
    sp_unit_refuse(path, sp_sprintf("the unit was built for another program: %s, not %s", a, b));
  if (strcmp(cabi, SP_UNIT_CABI))
    sp_unit_refuse(path, sp_sprintf("the unit was compiled with %s, the program with %s", cabi, SP_UNIT_CABI));
  if (!sp_unit_jstr(m, "fingerprint", a, sizeof a)[0])
    sp_unit_refuse(path, "the unit has no interface (spinel --iface)");
  int base = sp_unit_jint(m, "base"), ncls = sp_unit_jint(m, "ncls");
  for (sp_unit_rec *o = sp_units; o; o = o->next) {
    if (!strcmp(o->name, name) && o->base == base) return (sp_Class){base, NULL};
    if (base < o->ncls && o->base < ncls)
      sp_unit_refuse(path, sp_sprintf("its class ids %d..%d meet those of unit %s (%d..%d)",
                                      base, ncls - 1, o->name, o->base, o->ncls - 1));
  }
  /* the contract: the interface the unit was built against, and the
     methods its first class must have */
  const char *nl = strchr(contract, '\n');
  char kname[256], kfp[128];
  if (!nl || sscanf(contract, "%255s %127s", kname, kfp) != 2) sp_unit_refuse(path, "a contract without its fingerprint");
  const char *imp = sp_sprintf("{\"unit\": \"%s\", \"fingerprint\": \"", kname);
  const char *ip = strstr(m, imp);
  if (ip && strncmp(ip + strlen(imp), kfp, strlen(kfp)))
    sp_unit_refuse(path, sp_sprintf("inconsistent assumptions over the interface of %s: the unit was "
                                    "built against another version of it", kname));
  char first[256];
  { const char *c0 = strstr(m, "\"classes\": [\"");
    size_t fn = 0;
    if (c0) {
      c0 += strlen("\"classes\": [\"");
      if (!strncmp(c0, "class ", 6)) c0 += 6; else if (!strncmp(c0, "module ", 7)) c0 += 7;
      while (c0[fn] && c0[fn] != '"' && c0[fn] != ' ' && fn + 1 < sizeof first) { first[fn] = c0[fn]; fn++; }
    }
    first[fn] = 0;
    if (!fn) sp_unit_refuse(path, "the unit's interface has no class"); }
  for (const char *l = nl + 1; *l;) {
    const char *e = strchr(l, '\n');
    size_t n = e ? (size_t)(e - l) : strlen(l);
    const char *hs = strpbrk(l, "#.");
    if (hs && hs < l + n) {
      const char *want = sp_sprintf("\"%s%.*s\"", first, (int)(l + n - hs), hs);
      if (!strstr(m, want))
        sp_unit_refuse(path, sp_sprintf("%s does not implement %.*s", first, (int)n, l));
    }
    l = e ? e + 1 : l + n;
  }
  init();
  return (sp_Class){base, NULL};
#endif
}

void sp_unit_args(int argc, char **argv) {
  sp_argv.len = argc > 1 ? argc - 1 : 0;
  sp_argv.data = (const char **)malloc(sizeof(const char *) * (size_t)(argc > 1 ? argc - 1 : 1));
  for (int i = 0; i < argc - 1; i++) sp_argv.data[i] = sp_str_retained(sp_str_dup_external(argv[i + 1]));
}

/* the end of main: the threads that have not run yet run, as after a
   program's last statement; a raise one sends main comes here */
void sp_unit_main_end(void) {
  sp_sched_drain_runnable();
}

sp_RbVal sp_unit_exc_text(void *e, int message) {
  const char *(*f)(sp_Exception *) = message ? sp_user_exc_message_fn : sp_user_exc_to_s_fn;
  if (f) return sp_box_str_new(f((sp_Exception *)e));
  return sp_exc_message_idbox((sp_Exception *)e);
}

sp_ext_thunk sp_unit_import(const sp_ext_method *rows, sp_RbVal recv, const char *name, int argc, int singleton) {
  for (const sp_ext_method *m = rows; m && m->name; m++) {
    if (m->singleton != singleton || m->block || m->kw || strcmp(m->name, name)) continue;
    if (m->argc < 0 ? argc >= -m->argc - 1 : argc == m->argc) return m->fn;
  }
  sp_raise_nomethod(sp_sprintf("undefined method '%s' for %s of another unit", name, sp_poly_class_name(recv)));
  return NULL;
}
