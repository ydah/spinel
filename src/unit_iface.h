/* unit_iface.h -- the interface of a unit (`spinel iface`, docs/units.md).
 *
 * An interface file holds header lines, then Ruby stubs:
 *   # spinel-iface 1
 *   # unit NAME
 *   # base N
 *   # fingerprint HEX            the opaque items' types
 *   # inline-fingerprint HEX     the transparent items' sources
 *   # class Item < Base          a class or module, in the order of its id
 *   # module Geo
 *   # contract                   only `interface _X`: no class (Spinel::Unit.load)
 *   # frozen Item                %a{spinel:frozen}: other units may subclass it
 *   # ivar Item @name String     its instance variables, in order
 *   # def Item#price () -> Integer     a public method and its type
 *   # def Item.make (Integer) -> Item  (a singleton method)
 *   # inline Item#cheap?          a transparent method: the stub has its source
 *   #rbs ...                      the interface as RBS, a line each
 *   # stub
 *   <Ruby: a stub of each class, the transparent sources whole>
 */
#ifndef SPINEL_UNIT_IFACE_H
#define SPINEL_UNIT_IFACE_H

typedef struct {
  char *cls;      /* the class's path */
  int single;     /* a singleton method */
  char *name;
  char *sig;      /* `(Integer) -> String` */
  int inline_;    /* transparent: compiled by the importer */
} UnitIfaceMethod;

typedef struct {
  char *path;
  char *unit;
  int base;
  char *fingerprint, *inline_fingerprint;
  char **cls;     /* `Item < Base`, `module Geo`: as the header writes them */
  int ncls;
  UnitIfaceMethod *m;
  int nm;
  char *rbs;      /* the #rbs lines */
  char *stub;     /* the Ruby after `# stub` */
  char *stub_path;   /* --use: where the stub was written */
  int contract;   /* `# contract`: an RBS interface that Spinel::Unit.load checks */
  char **frozen;  /* `# frozen Item`: a class whose layout the interface gives */
  int nfrozen;
} UnitIface;

/* Read an interface file; exits with a message when it is not one. */
UnitIface *unit_iface_read(const char *path);

/* The interfaces this compile imports (--use), sorted by base, and the
   unit's own (--iface), or NULL. */
extern UnitIface **g_unit_uses;
extern int g_unit_nuses;
extern UnitIface *g_unit_iface;
/* The text the entry file's first line of code starts with: the modules
   that pad the class ids, the stubs of the imported units at their ids,
   and the declarations of the unit's own public classes at its base. */
extern char *g_unit_prelude;
/* Build g_unit_prelude from g_unit_base, g_unit_uses and g_unit_iface;
   writes each stub to a file of tmpdir. 0 on success. */
int unit_prelude_build(const char *tmpdir);
/* The class name of a header line (`Item < Base` -> `Item`), in buf. */
const char *unit_iface_cls_name(const char *decl, char *buf, int cap);
/* The import that declares class path `name`, or NULL. */
UnitIface *unit_use_of_class(const char *name);
/* Is class path `name` of iface u frozen (its layout in the interface)? */
int unit_iface_frozen(const UnitIface *u, const char *name);
/* The method of iface u: class path, singleton, name; NULL if none. */
UnitIfaceMethod *unit_iface_method(UnitIface *u, const char *cls, int single, const char *name);

/* What codegen tells the manifest (NAME.unit.json): the C types at the
   boundary (unit_ctypes in codegen.c) and the number of class ids. */
extern char *g_unit_ctypes;
extern char *g_unit_syms;   /* the unit's Symbol names, a line each */
extern int g_unit_ncls;
/* The manifest of the unit, as JSON; facts the driver knows go in abi. */
char *unit_manifest_json(const char *abi);
/* the compile's argv, and the check comp_class_new makes of the first pad */
extern char **g_unit_argv;
void unit_pad_check(const char *name, int id);

#endif
