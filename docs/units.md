# Units

A unit is a part of a program that Spinel compiles on its own and that
shares the runtime of the process it joins: one heap, one collector, one
exception stack, one Symbol table. Values cross between units as they
are: a String, an Array or an object of a unit is the same object on the
other side. The internals are in `docs/internals/unit.md`.

## A program of units

A program of units has a root kernel and one or more units:

```sh
spinel root.rb -c --ext-init root_init --unit-root -o root.c
spinel geo.rb  -c --unit geo  --unit-base 100 --ext-class all -o geo.c
spinel shop.rb -c --unit shop --unit-base 200 --ext-class all -o shop.c
cc -c -Ilib root.c geo.c shop.c host.c
cc root.o geo.o shop.o host.o lib/libspinel_rt.a -lm -o app
```

- `--unit-root` makes the root keep the Symbol table and the class names
  of the process. The root can be an empty Ruby file.
- `--unit NAME` names the unit. Its init is `NAME_init`, and every name
  it exports starts with `NAME_` (`NAME_ext_send`, `NAME_class_to_s`, ...),
  so two units can have classes and methods of the same names.
- `--unit-base N` gives the unit's classes the ids from `N` up. The ids
  of two units must not meet: the process stops at the second init if
  they do. The root's ids start at 0, so pick a base above the root's
  number of classes.

The host calls `root_init()`, then the init of each unit, then the
methods of the units through `NAME_ext_send` (`--ext-class`, see
`docs/spin.md`). `test/units/runtime/host.c` is an example.

An exception raised in one unit is rescued in another by its class or
by an ancestor (`rescue StandardError`). A `throw` reaches its `catch`
across units. A Symbol is one Symbol in every unit. `at_exit` hooks of
every unit run when the host exits.

## Units that use each other's classes

A unit can call the classes of another unit by their interface, an RBS
file. Write the interface of the unit that owns the classes, and build
the units with `spinel link`:

```rbs
# geo.rbs
class Item
  def initialize: (String, Integer) -> void
  def price: () -> Integer
  %a{spinel:inline}
  def cheap?: () -> bool
end
```

```
# app.plan: unit NAME FILE BASE [iface=RBS] [use=A,B] [src=F,G]
unit geo  geo.rb  100 iface=geo.rbs
unit shop shop.rb 300 use=geo
```

```sh
spinel link --plan app.plan -o app
```

`spinel link` runs these steps, which can also be run by hand:

1. `spinel iface geo.rbs --unit geo --base 100 --src geo.rb -o geo.iface`
   reads the RBS alone (no inference) and writes the interface: the
   classes, the method types, a fingerprint of them, a fingerprint of
   the transparent items, and a Ruby stub of the classes.
2. `spinel geo.rb -c --unit geo --unit-base 100 --iface geo.iface -o geo.c`
   compiles the owner. The interface seeds its method types; a method
   whose body answers another type, a missing or private method, or a
   wrong number of parameters stops the compile.
3. `spinel shop.rb -c --unit shop --unit-base 300 --use geo.iface -o shop.c`
   compiles a unit that uses the classes. They get the ids the owner
   gives them, and their types are the declared ones. A call to one of
   their methods goes to the owner's method, found once per class.
4. Each compile writes `NAME.unit.json`, its manifest. `spinel link
   geo.unit.json shop.unit.json -o app` checks the manifests and links.
   It stops when a unit was compiled against an interface its owner no
   longer has, when two units were built by different compilers or with
   another `--int-overflow`, when the units import each other in a
   cycle, when their class ids meet, or when two sides lay a value out
   differently. It runs the units' top levels in the order of their
   imports.

With `--plan`, a unit is compiled again only when its sources change or
the fingerprint of an interface it uses changes. A change to a method
body that keeps the interface compiles only the owner.

A method marked `%a{spinel:inline}` is transparent: its source goes into
the interface, and a unit that uses it compiles it in. A change to it
compiles its users again. A transparent method must not read an instance
variable.

What an interface does not take:

- an overload, a union return, an optional, rest or keyword parameter;
- a block, except in a transparent method;
- a subclass of another unit's class, unless the class is frozen (below);
- a method added to another unit's class.

A class marked `%a{spinel:frozen}` puts its layout in the interface: its
instance variables, with their types, in the order its `initialize`
assigns them. Another unit may subclass it and read and write those
instance variables; its `initialize` is in the interface, and a subclass
calls it with `super`.

```rbs
%a{spinel:frozen}
class Item
  @name: String
  @price: Integer
  def initialize: (String, Integer) -> void
  def label: () -> String
end
```

The layout is part of the fingerprint: adding an instance variable stops
the link of a unit built against the old interface until it is built
again. `spinel link` also compares the C layout both sides give the class.
An instance variable that may be nil cannot be frozen.
`test/units/frozen` is the example.

`Hash[Symbol, String]` crosses as the Symbol-keyed Hash both units use.

## Loading a unit at run time

A unit can be a shared object that the host loads with `dlopen`:

```sh
cc -fPIC -c -Ilib shop.c -o shop.o
cc -shared -undefined dynamic_lookup shop.o -o shop.so   # Linux: cc -shared
make runtime-unithost
cc host.c root.o geo.o -Wl,-export_dynamic \
   -Wl,-force_load,lib/libspinel_rt_unithost.a -lm -o app   # Linux: -rdynamic -Wl,--whole-archive ...
```

The shared object links no runtime; it calls the host's. The host links
the whole runtime and exports it.

A host with threads builds every unit and itself with `-DSP_THREADS`
(a shared object with `-DSP_THREADS -fPIC`) and links
`lib/libspinel_rt_mt_unithost.a`, also made by `make runtime-unithost`,
with `-lpthread`. `test/units/threads_so` loads a unit while a thread of
another unit runs.

### Spinel::Unit.load

A program loads a plugin with `Spinel::Unit.load(path)`. The program
declares what a plugin is with an RBS interface, a contract:

```rbs
# api.rbs
interface _Plugin
  def title: () -> String
  def run: (Integer) -> Integer
end
```

```ruby
# host.rb
k = Spinel::Unit.load("./hello.so")   # the plugin's first class
o = k.new
puts o.title
p o.run(3)
```

```sh
spinel iface api.rbs --unit api --base 0 -o api.iface
spinel host.rb -c --unit host --unit-base 100 --ext-class all --use api.iface -o host.c
spinel link host.unit.json --dynamic -o host
# a plugin: an interface of its own, built against the contract
spinel iface hello.rbs --unit hello --base 200 -o hello.iface
spinel hello.rb -c --unit hello --unit-base 200 --ext-class all \
  --iface hello.iface --use api.iface -o hello.c
cc -fPIC -Ilib -c hello.c && cc -shared -undefined dynamic_lookup hello.o -o hello.so
```

`spinel link --dynamic` links the whole runtime and exports it. The
plugin's file is named after its unit (`hello.so` or `libhello.so`).
`load` raises LoadError, and runs nothing of the plugin, when

- the file is missing, or is not a unit of that name;
- the plugin was built by another compiler, with another
  `--int-overflow` or Integer, with or without threads or the GC, unlike
  the program;
- the plugin was built against another version of the contract
  (`inconsistent assumptions over the interface of api`);
- its first class lacks a method of the contract with the same type
  (`Bad does not implement _Plugin#run (Integer) -> Integer`);
- its class ids meet those of a unit already loaded.

Loading the same plugin again answers the same class. A program checks
its plugins against one contract. `test/units/plugin` is the example.

## Limits

- A unit compiled without an interface infers its methods from its own
  calls; give a method that only other units call a call or an RBS type.
- A unit's Ruby globals are its own.
- The class ids of a unit are fixed when it is compiled.
- A call to another unit's method is not inlined. One whose slots are
  scalars or the owner's classes passes its C types (`OWNER_t_K`); any
  other boxes its arguments and its answer.
- A hook that no class id selects (a conversion, an exception's text)
  answers with the last unit's version.
- A plugin's objects are typed as the contract's class or Object in the
  program; each call on them is a call by name (`sp_unit_send`).
