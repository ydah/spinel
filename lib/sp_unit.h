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
} sp_Unit;

/* The hooks before a unit's sp_tu_init runs. */
typedef struct {
  const char *(*class_name)(sp_Class);
  sp_RbVal (*obj_inspect)(int, void *, int *);
  sp_RbVal (*obj_to_s)(int, void *, int *);
  const char *(*obj_cls_name)(int);
  void (*mark_globals)(void);
  const char *(*exc_parent)(const char *);
} sp_UnitHooks;

void sp_unit_save(sp_UnitHooks *h);
/* u joins: its hooks are the ones set since sp_unit_save(h). Stops the
   process when its class ids meet another unit's. */
void sp_unit_join(sp_Unit *u, const sp_UnitHooks *h);
/* The unit whose class ids hold cls_id, or NULL (the root's). */
sp_Unit *sp_unit_of(sp_int cls_id);
/* A class name for a unit's sp_class_to_s: the one of the process. */
const char *sp_unit_class_name(sp_Class c);

#endif
