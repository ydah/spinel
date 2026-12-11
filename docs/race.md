# Race detection

`spinel --race prog.rb` builds a program that reports data races: two
threads touch the same instance variable, global, captured local or
container element, at least one writes, and nothing orders them (a Mutex,
a Queue, a `join`).

The detector is not part of Spinel. It is a bridge object that maps the
program's hooks onto ThreadSanitizer, such as
[spinel-race](https://github.com/ydah/spinel-race)'s `build/race.o`. Name it
with `--race=OBJ`, or with `SPINEL_RACE=OBJ` in the environment:

```
$ SPINEL_RACE=../spinel-race/build/race.o spinel --race counter.rb
$ ./counter
spinel-race: data race
  write at counter.rb:8 by Thread.new at counter.rb:17
  previous write at counter.rb:8 by Thread.new at counter.rb:17
  ...
$ echo $?
66
```

`--race` is `--instrument=access` ([the hooks](internals/access.md)),
linked with the event-hooks runtime (`make event-hooks-archive`,
[events](internals/events.md)), the bridge and ThreadSanitizer's runtime
(`-fsanitize=thread` at the link; the program's own C is not compiled with
it). It needs a C compiler with ThreadSanitizer (clang, or gcc on Linux),
and a program that uses `Thread`.

A race shows only when the two accesses run in the same run. Run the
program under several schedules ([reproducible schedules](thread.md#reproducible-schedules)):

```
$ for s in 1 2 3 4 5; do SPINEL_SCHED=random:$s ./prog || break; done
```

A failing run prints the `SPINEL_SCHED=replay:...` string that makes the
same choices again.

`spin test --race --schedules=N` builds each test of a project with
`spinel --race` and runs it under `SPINEL_SCHED=random:1` to `random:N`. A
race report fails the test (`RACE name`, with the report and the schedule).

What is checked: only objects another thread can reach (the `shared` bit,
[access](internals/access.md#sharing-the-shared-bit)); `SPINEL_ACC_ALL=1`
checks every object. Runtime internals (the scheduler, the GC, a Queue's
buffer) are not checked: their own locks order them.

## Reading a report

```
spinel-race: data race
  write at counter.rb:8 by Thread.new at counter.rb:17
    in the method defined at counter.rb:7
  previous write at counter.rb:8 by Thread.new at counter.rb:17
    in the method defined at counter.rb:7
  hint: two threads run this line with nothing ordering them ...
  to run this schedule again: SPINEL_SCHED=replay:1100...
```

The two accesses, each with its line, the `Thread.new` that made its
thread (or "the main thread") and the methods it was called through. The
hint names the usual fix. The exit status is 66 when a race was reported.

## What it does not find

- races inside the runtime (a builtin's own memory) and in C code called
  through FFI;
- races on paths the run did not take: run more schedules;
- an access made before the object was shared: a write before `Thread.new`
  or a push is ordered by them, but a store of an object into a shared
  one inside an expression (not a statement) shares it only at the next
  `Thread.new` or push;
- the elements of a Hash one by one (one address per Hash), and calls on a
  receiver that is not a variable or a constant.

## Cost

A `--race` program runs 25 to 80 times slower than a plain build and takes
3 to 4 times the memory (ThreadSanitizer's shadow memory). Objects no
other thread reaches are not checked, which saves part of that. Numbers:
spinel-race's README.

## Where it runs

macOS (arm64, Apple clang) and Linux (x86-64, clang). Not wasm32 or newlib
targets (no threads), and not with `--gc=none` or C extensions.

## In CI

```
git clone https://github.com/ydah/spinel-race && make -C spinel-race build/race.o
SPINEL_RACE=$PWD/spinel-race/build/race.o spin test --race --schedules=20
```

`make race-test` in the Spinel tree runs `test/race/` the same way
(`SPINEL_RACE` must name the bridge).
