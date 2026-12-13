# Units: one runtime, several compiled parts

A unit is a kernel (`--ext-init`) that joins the runtime of the process
it runs in. One heap, one collector, one exception stack, one Symbol table.
`spinel --unit NAME` emits one. The user guide is `docs/units.md`.

A process with units has one root: a kernel compiled with `--unit-root`.
The root keeps the state of the process, the Symbol table and the names
of the builtin classes. The host program calls `root_init()` (the root's
`--ext-init`), then `NAME_init()` of each unit.

## The state of a translation unit

`lib/spinel_rt.h` is included by every generated C file. What it defines,
a unit must not define again. A unit includes the header with
`SPINEL_UNIT`, which implies `SPINEL_EXT_HOST`: every state a host takes
from the kernel, a unit takes from the root.

| State | In a program | In a unit |
|---|---|---|
| Heap, collector, exception and catch stacks, scheduler | `lib/*.c` | the same |
| `sp_argv`, `sp_argf_obj`, `$/`, `ENV`, the pending exception, `_sp_proc_*` | the program's TU | the root's (`SPINEL_EXT_HOST`) |
| `$0`, `$\`, the `at_exit` table and its lock, the catch, break and proc-home counters, the tags of `catch(nil/true/false)` | `static` in the TU | the root's (`SP_UNIT_STATE`); a kernel defines them |
| Symbol table (`sp_sym_to_s`, `sp_sym_intern`) | the TU's | the root's; the unit's literals read `NAME_syms` |
| Class names (`sp_class_to_s`) | the TU's | `NAME_class_to_s` names the unit's classes and asks the process for others |
| Runtime hooks (`sp_class_name_fn`, `sp_obj_inspect_fn`, `sp_obj_to_s_fn`, `sp_obj_cls_name_fn`, `sp_gc_mark_globals_hook`, `sp_user_exc_parent_fn`) | set by `sp_tu_init` | set by the unit's `sp_tu_init`, then passed on by class id (`lib/sp_unit.c`) |
| Method table of `send` (`sp_dsend_install`) | the program's | the unit's, for its class ids (`sp_dsend_install_unit`) |
| Other runtime hooks (`sp_obj_eq_hook`, `sp_obj_hash_hook`, ...) | set by `sp_tu_init` | the unit's while it runs `sp_tu_init`; see Limits |
| Constructors of the header (`SP_CONSTRUCTOR`) | run before `main` | do not run; the unit's init calls the one of the collector |
| Frozen String table, the cache of `Symbol#name`, `instance_exec` binding, regexp state | `static` in the TU | `static` in the unit: a cache, or state that one call uses |

## Symbols

A Symbol literal of a unit is `(sp_sym)NAME_syms[i]`, where `i` is the
compiler's id. `NAME_bind_syms()` fills `NAME_syms` from the names with
the root's `sp_sym_intern_n`, so `:foo` of every unit is one Symbol.

A static initializer cannot read `NAME_syms`. The arrays that hold
Symbols in one (the parameters of a Proc) hold the compiler's ids, and
`NAME_fix_syms()` turns them into the process's. The rows of the unit's
`send` table are sorted again after the same change.

## Class ids

A unit's classes take the ids from `--unit-base N` up. The first line of
code of the entry file starts with `N` empty modules under
`SpinelUnitBase`, which take the ids below `N`. `sp_unit_join` stops the
process when the ids of two units meet. The root's ids start at 0.

A hook of the runtime passes an id to the unit that holds it (a name to
the first unit that knows it, for an exception class), and any other id
to the root's hook.

## Names

The names a kernel exports take the unit's name: `NAME_init`,
`NAME_init_try`, `NAME_class_to_s`, `NAME_ext_methods`, `NAME_ext_send`,
`NAME_ext_send_block`, `NAME_ext_send_kw`, `NAME_exc_subclass_ids`,
`NAME_exc_subclass_count`, `NAME_syms`. The method bodies are `static`.
The header of a unit declares these names and has a guard of its own.

## Loading a unit at run time

A shared object of a unit links no runtime. The host links
`lib/libspinel_rt_unithost.a` (`make runtime-unithost`, the runtime with
its helpers not hidden) whole, with `-force_load` or `--whole-archive`,
and exports its symbols (`-rdynamic`, `-Wl,-export_dynamic` on macOS).
`test/units/runtime_so` is the example. A host with threads links
`lib/libspinel_rt_mt_unithost.a` the same way, and its units are compiled
with `-DSP_THREADS` (`test/units/threads_so`).

Each unit holds its manifest (`NAME_unit_manifest`, the JSON of
NAME.unit.json, which `spinel --unit` appends to its C) and the macros
its C was compiled with (`NAME_unit_cabi`, `SP_UNIT_CABI`: threads and
GC). `Spinel::Unit.load` is `sp_unit_load` (lib/sp_unit.c). It opens the
file with `dlopen`, finds the three symbols by the file's name, compares
the abi of the manifest with the loading unit's, `SP_UNIT_CABI` with its
own, the contract's fingerprint with the one the plugin imported, and
each method of the contract with the plugin's `sigs` (its interface's
`Class#name type` lines). Then it calls `NAME_init`, which joins the unit
and runs its top level, and answers the first class of its interface.

A contract (`interface _X` in RBS, `# contract` in the .iface) has no
class. Its stub is a class `SpinelContract_X` with the contract's methods,
which nothing makes, and `Spinel::Unit.load`, typed as answering it or
Object. A value made from the loaded class is then of unknown class: each
call on it takes the default arm, which is a call by name to the unit
that owns its class (`sp_unit_send`), and `k.new` goes through
`sp_class_value_new_fallback` to `sp_unit_new_hook`. codegen replaces the
stub's body with the call to `sp_unit_load` (`unit_load_body`).

## The other hooks

Every other hook a unit's `sp_tu_init` sets is passed on by class id too
(`SP_UNIT_HOOKS` in `lib/sp_unit.c`): equality, `eql?` and `hash`, `<=>`,
`coerce` and the operators, `succ`, the conversions (`to_a`, `to_str`,
`to_int`, ...), the inspect of a subclass of a builtin, the class
predicates, and the exception hooks (by the exception class's name). A
hook goes to the unit that owns the id, else to the root's, else to any
unit's, whose switch answers an id it does not know as the runtime would
without the hook. In a unit the hooks the generated code keeps `static`
in a program (`sp_obj_eq_hook` and its kind) are the runtime's, so the
unit's own calls go through the same dispatch. `e.message` in a unit
with no exception text of its own asks the owner (`sp_unit_exc_text`).
`test/units/hooks` uses another unit's objects as Hash keys, sorts them,
coerces them and rescues its exception.

## Interfaces and imported classes

`src/unit_iface.c` reads an interface (`spinel iface`, `tools/iface.rb`)
and builds the prelude: one line put before the entry's first line of
code (`sp_unit_pad` in `src/spinel_parse.c`). The prelude pads the class
ids with modules up to each imported unit's base, `require_relative`s
that unit's stub (written to a temporary file) so its classes get the
owner's ids, pads up to the unit's own base, and declares the unit's
public classes in the interface's order. A builtin library the entry
uses (`builtins/enumerable.rb`) defines its modules before the prelude;
`unit_pad_check` sees the first pad at another id and runs the compile
again with that many pads fewer (`SPINEL_UNIT_SHIFT`).

In the importer, every method of a stub class is a forwarder
(`emit_unit_import_method` in `src/codegen.c`): it boxes self and the
arguments, finds the owner's thunk once per class through
`sp_unit_import` and the owner's `NAME_ext_methods` table, calls it and
unboxes the answer by the declared type. The stub's bodies give an
example value of the declared type (`[Item.new("", 0)]`), which the seed
of a container of objects cannot pin; a seeded return of an imported
method holds as declared (`Scope.unit_import`).

A frozen class (`# frozen Item`, `# ivar Item @name String`) has a stub
whose `initialize` assigns each instance variable a value of its type, so
the importer lays the class out as the owner does; the body runs as a
call to the owner's `initialize` (a row of its method table). The stub
has no `new`, so a subclass allocates its own objects. A method of the
owner called on a subclass's object finds its thunk in the table of the
frozen class (`NAME_ext_methods` answers no table for the subclass's id),
and the owner's `sp_class_superclass` asks the unit that owns an id it
does not know (`sp_unit_rec.superclass`), so the thunk's class check
passes. `unit_layout_line` writes the struct of each frozen class into
the manifest (`Item@layout`), and `spinel link` refuses two layouts.

`unit_check` (codegen) refuses a subclass of another unit's class that is not frozen, a
method added to one, a transparent method that reads an instance
variable, and an owner whose methods do not match its interface.
`unit_ctypes` lists the C types at the boundary for the manifest, which
`spinel link` (`tools/link.rb`) compares.

## Typed calls and the call plan

An opaque method whose interface slots are all scalars (Integer, Float,
String, Symbol, bool) or classes of its owner has a typed entry in the
owner, `OWNER_t_K` (K: the method's index in the interface), with the C
types of its slots (`emit_unit_typed_entries`). The importer's forwarder
calls it for an object of the class itself and takes the boxed thunk for
any other (a subclass). The importer writes `Class#name@typed` with its C
types in the manifest; `spinel link` refuses a typed call whose C types
differ from the owner's.

The call plan names an imported method (`CallPlan.imp_use`, the unit's
index in `g_unit_uses`, and `imp_index`, the method's in its interface).
`--plan-check` compares each call's plan with the stub it reaches
(`cplan_check_imports`): a disagreement is a `cplan-conflict`, the rest
are counted as `cplan-served: import N`.

## Fingerprints

`spinel iface` (`tools/iface.rb`) reads the RBS by its syntax only. Each
type is normalized: runs of white space become one space and a leading
`::` is dropped (`norm_sig`). `initialize` becomes the singleton `new`
answering the class, except in a frozen class. The interface fingerprint
is the SHA-256 of these lines joined by newlines:

- each class or module, in the order of the file (the order of its ids):
  `class Item < Base`, with ` inline` for a transparent module and
  ` frozen` for a frozen class;
- each instance variable of a frozen class, in order: `ivar Item @name String`;
- each method, sorted: `Item#price () -> Integer`, `Item.make (Integer) -> Item`,
  with ` inline` for a transparent one.

Comments, blank lines, `include`, `extend`, `type` and the instance
variables of a class that is not frozen do not count. The inline
fingerprint is the SHA-256 of the sources of the transparent items
(`--src`), in the order of the interface.

## The link

`spinel link` (`tools/link.rb`) writes `APP.units/link-root.rb`, an empty
root kernel compiled with `--ext-init root_init --unit-root`, and
`link-main.c`:

```c
void root_init(void); void sp_unit_args(int argc, char **argv); int sp_unit_main_end(void); void sp_unit_main_begin(void);
void geo_init(void); void shop_init(void); void app_init(void);
int main(int argc, char **argv) {
  root_init(); sp_unit_args(argc, argv); sp_unit_main_begin();   /* signal handlers */
  geo_init(); shop_init(); app_init();   /* the order of the imports */
  return sp_unit_main_end();   /* the exit drain and the at_exit hooks */
}
```

Each `NAME_init` binds the unit's Symbols to the root's, saves the
runtime's hooks, runs the unit's `sp_tu_init`, joins (`sp_unit_join`)
and runs the unit's top level. The objects are the root, the driver and
the units; `libspinel_rt.a` (or the whole unithost runtime with
`--dynamic`). When a unit uses threads, every object is compiled with
`-DSP_THREADS` and the `_mt` runtime is linked. Before linking it compares, from the manifests, the
fingerprints each unit imported with its owner's, the abi strings, the
class id ranges, the import order (no cycle), and the C types of each
imported method (`ctypes`, and `@typed` and `@layout` lines exactly).

## Limits

- A call on a value of unknown class goes to the owner of another unit's
  object (`sp_unit_send`): a call to a name no class of the unit defines,
  and the default arm of a switch over the unit's own classes (a reader,
  a method, a writer), and `k.new` on a class value (through
  `sp_class_value_new_fallback`). The arms of a multiple assignment
  (`a.x, b.y =`), and `k.new` where the unit types `k` as its own classes
  only, still raise NoMethodError for another unit's class.
- A Range of another unit's objects is walked by the unit's own walker.
- A unit with no interface infers its methods from its own calls only: a
  method nothing in the unit calls takes its parameters as any value.
- The class ids are fixed when the unit is compiled. A link or a load
  that finds two units with overlapping ids stops; compile one again with
  another `--unit-base`. Moving the base to link time needs every class
  id the compiler writes to go through one helper.
- A unit's Ruby globals (`$x`) are its own.
