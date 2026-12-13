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

typedef struct sp_unit_rec {
  const char *name;
  int base, ncls;   /* the unit's class ids: [base, ncls) */
  const char *(*class_name)(sp_Class);
  sp_RbVal (*obj_inspect)(int, void *, int *);
  sp_RbVal (*obj_to_s)(int, void *, int *);
  const char *(*obj_cls_name)(int);
  void (*mark_globals)(void);
  const char *(*exc_parent)(const char *);
  struct sp_unit_rec *next;
  void *h[SP_UNIT_NHOOKS];   /* the other hooks (lib/sp_unit.c, SP_UNIT_HOOKS) */
  /* NAME_ext_send (--ext-class), or NULL */
  int (*send)(sp_RbVal recv, const char *name, int argc, const sp_RbVal *argv, sp_RbVal *out);
  /* the superclass of a class of the unit (a subclass of another unit's
     frozen class asks here), or NULL */
  sp_Class (*superclass)(sp_Class);
  /* the unit's exception classes (sp_exc_subclass_ids) */
  const sp_int *exc_ids, *exc_n;
} sp_unit_rec;

/* The hooks before a unit's sp_tu_init runs. */
typedef struct {
  const char *(*class_name)(sp_Class);
  sp_RbVal (*obj_inspect)(int, void *, int *);
  sp_RbVal (*obj_to_s)(int, void *, int *);
  const char *(*obj_cls_name)(int);
  void (*mark_globals)(void);
  const char *(*exc_parent)(const char *);
  void *h[SP_UNIT_NHOOKS];
} sp_unit_hooks;

void sp_unit_save(sp_unit_hooks *h);
/* u joins: its hooks are the ones set since sp_unit_save(h). Stops the
   process when its class ids meet another unit's. */
void sp_unit_join(sp_unit_rec *u, const sp_unit_hooks *h);
/* The unit whose class ids hold cls_id, or NULL (the root's). */
sp_unit_rec *sp_unit_of(sp_int cls_id);
/* A class name for a unit's sp_class_to_s: the one of the process. */
const char *sp_unit_class_name(sp_Class c);

/* A call to a method the calling unit defines nowhere: the unit that owns
   the receiver's class answers it, else NoMethodError as before. */
sp_RbVal sp_unit_send(const char *name, sp_RbVal recv, int argc, const sp_RbVal *argv);

/* e.message (message) or e.to_s of an exception a unit's code holds, when
   the unit has no exception text of its own: the unit that owns e's class
   answers (the exception text hooks), else the stored message. */
sp_RbVal sp_unit_exc_text(void *e, int message);

/* What a unit and the process that loads it must agree on beyond the
   manifest's abi: the macros the C was compiled with. */
#if defined(SP_THREADS)
#define SP_UNIT_CABI_MT "threads"
#else
#define SP_UNIT_CABI_MT "no threads"
#endif
#if defined(SP_GC_NONE)
#define SP_UNIT_CABI_GC "no gc"
#else
#define SP_UNIT_CABI_GC "gc"
#endif
#define SP_UNIT_CABI SP_UNIT_CABI_MT "; " SP_UNIT_CABI_GC

/* ARGV of a program of units (spinel link's main): argv less argv[0] */
void sp_unit_args(int argc, char **argv);

/* the end of spinel link's main, after the units' top levels: the exit
   drain and the at_exit hooks (the root kernel's); main returns its status */
int sp_unit_main_end(void);
/* the start of that main, after sp_unit_args: the default signal handlers
   (the root kernel's) */
void sp_unit_main_begin(void);

/* Spinel::Unit.load(path): open the unit at path (NAME.so, libNAME.so),
   check its manifest against self (the loading unit's: the abi) and the
   contract (`UNIT FINGERPRINT` then `_X#name sig` lines), join it, run its
   top level and answer its first class. Raises LoadError when the unit
   cannot be opened or does not match; loading a unit again answers the
   same class. */
sp_Class sp_unit_load(const char *path, const char *self, const char *contract);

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
