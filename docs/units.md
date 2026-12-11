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

## Limits

- A unit compiled without an interface infers its methods from its own
  calls; give a method that only other units call a call or an RBS type.
- A unit's Ruby globals are its own.
- The class ids of a unit are fixed when it is compiled.
