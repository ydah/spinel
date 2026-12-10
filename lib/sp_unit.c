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

static sp_Unit *sp_units;
static sp_UnitHooks sp_unit_root;   /* the root's hooks, before the first unit */
static int sp_unit_rooted;

sp_Unit *sp_unit_of(sp_int cls_id) {
  for (sp_Unit *u = sp_units; u; u = u->next)
    if (cls_id >= u->base && cls_id < u->ncls) return u;
  return NULL;
}

static const char *sp_unit_d_class_name(sp_Class c) {
  if (c.name) return c.name;
  sp_Unit *u = sp_unit_of(c.cls_id);
  const char *(*f)(sp_Class) = u && u->class_name ? u->class_name : sp_unit_root.class_name;
  return f ? f(c) : sp_str_empty;
}
static sp_RbVal sp_unit_d_obj_inspect(int id, void *p, int *found) {
  sp_Unit *u = sp_unit_of(id);
  sp_RbVal (*f)(int, void *, int *) = u && u->obj_inspect ? u->obj_inspect : sp_unit_root.obj_inspect;
  if (f) return f(id, p, found);
  *found = 0;
  return sp_box_nil();
}
static sp_RbVal sp_unit_d_obj_to_s(int id, void *p, int *found) {
  sp_Unit *u = sp_unit_of(id);
  sp_RbVal (*f)(int, void *, int *) = u && u->obj_to_s ? u->obj_to_s : sp_unit_root.obj_to_s;
  if (f) return f(id, p, found);
  *found = 0;
  return sp_box_nil();
}
static const char *sp_unit_d_obj_cls_name(int id) {
  sp_Unit *u = sp_unit_of(id);
  const char *(*f)(int) = u && u->obj_cls_name ? u->obj_cls_name : sp_unit_root.obj_cls_name;
  return f ? f(id) : NULL;
}
static void sp_unit_d_mark_globals(void) {
  if (sp_unit_root.mark_globals) sp_unit_root.mark_globals();
  for (sp_Unit *u = sp_units; u; u = u->next)
    if (u->mark_globals) u->mark_globals();
}
/* An exception class is known by its name: the first unit that knows it
   answers its parent, else the root. */
static const char *sp_unit_d_exc_parent(const char *name) {
  for (sp_Unit *u = sp_units; u; u = u->next)
    if (u->exc_parent) {
      const char *p = u->exc_parent(name);
      if (p) return p;
    }
  return sp_unit_root.exc_parent ? sp_unit_root.exc_parent(name) : NULL;
}

void sp_unit_save(sp_UnitHooks *h) {
  h->class_name = sp_class_name_fn;
  h->obj_inspect = sp_obj_inspect_fn;
  h->obj_to_s = sp_obj_to_s_fn;
  h->obj_cls_name = sp_obj_cls_name_fn;
  h->mark_globals = sp_gc_mark_globals_hook;
  h->exc_parent = sp_user_exc_parent_fn;
}

/* (a hook the unit did not set stays as it was) */
#define SP_UNIT_TAKE(field, hook, disp) \
  do { if (hook != h->field) { u->field = hook; hook = disp; } else u->field = NULL; } while (0)

void sp_unit_join(sp_Unit *u, const sp_UnitHooks *h) {
  if (!sp_unit_rooted) { sp_unit_root = *h; sp_unit_rooted = 1; }
  for (sp_Unit *o = sp_units; o; o = o->next)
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
  u->next = sp_units;
  sp_units = u;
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
