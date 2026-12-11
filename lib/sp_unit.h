/* sp_unit.h -- the units of a process (spinel --unit, docs/internals/unit.md).
 *
 * A unit is a kernel that shares the runtime of the process it joins: one
 * heap, one exception stack, one Symbol table (the root kernel's). Its
 * classes take the ids from its base up (--unit-base). When it joins, the
 * hooks its sp_tu_init set are taken off the runtime, and the runtime's
 * hooks pass a class id of the unit to the unit's.
 */
#ifndef SP_UNIT_H
#define SP_UNIT_H

#include "sp_gc.h"

#define SP_UNIT_NHOOKS 64   /* (at least SP_UH_N in lib/sp_unit.c) */

typedef struct sp_Unit {
  const char *name;
  int base, ncls;   /* the unit's class ids: [base, ncls) */
  const char *(*class_name)(sp_Class);
  sp_RbVal (*obj_inspect)(int, void *, int *);
  sp_RbVal (*obj_to_s)(int, void *, int *);
  const char *(*obj_cls_name)(int);
  void (*mark_globals)(void);
  const char *(*exc_parent)(const char *);
  struct sp_Unit *next;
  void *h[SP_UNIT_NHOOKS];   /* the other hooks (lib/sp_unit.c, SP_UNIT_HOOKS) */
  /* NAME_ext_send (--ext-class), or NULL */
  int (*send)(sp_RbVal recv, const char *name, int argc, const sp_RbVal *argv, sp_RbVal *out);
} sp_Unit;

/* The hooks before a unit's sp_tu_init runs. */
typedef struct {
  const char *(*class_name)(sp_Class);
  sp_RbVal (*obj_inspect)(int, void *, int *);
  sp_RbVal (*obj_to_s)(int, void *, int *);
  const char *(*obj_cls_name)(int);
  void (*mark_globals)(void);
  const char *(*exc_parent)(const char *);
  void *h[SP_UNIT_NHOOKS];
} sp_UnitHooks;

void sp_unit_save(sp_UnitHooks *h);
/* u joins: its hooks are the ones set since sp_unit_save(h). Stops the
   process when its class ids meet another unit's. */
void sp_unit_join(sp_Unit *u, const sp_UnitHooks *h);
/* The unit whose class ids hold cls_id, or NULL (the root's). */
sp_Unit *sp_unit_of(sp_int cls_id);
/* A class name for a unit's sp_class_to_s: the one of the process. */
const char *sp_unit_class_name(sp_Class c);

/* A call to a method the calling unit defines nowhere: the unit that owns
   the receiver's class answers it, else NoMethodError as before. */
sp_RbVal sp_unit_send(const char *name, sp_RbVal recv, int argc, const sp_RbVal *argv);

/* e.message (message) or e.to_s of an exception a unit's code holds, when
   the unit has no exception text of its own: the unit that owns e's class
   answers (the exception text hooks), else the stored message. */
sp_RbVal sp_unit_exc_text(void *e, int message);

/* The rows of a unit's method table (--ext-class), as its header has them. */
#ifndef SP_EXT_METHOD_T
#define SP_EXT_METHOD_T 1
typedef sp_RbVal (*sp_ext_thunk)(sp_RbVal self, int argc, const sp_RbVal *argv);
typedef struct { const char *name; int argc; int owner; int singleton; sp_ext_thunk fn; int block; int kw; } sp_ext_method;
#endif
/* The thunk of a method another unit imports (spinel --use): the row of
   name, singleton and argc in rows, the table of the receiver's class.
   Raises NoMethodError when it has none. */
sp_ext_thunk sp_unit_import(const sp_ext_method *rows, sp_RbVal recv, const char *name, int argc, int singleton);

#endif
