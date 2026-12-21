# Build-time constant initialization

A constant with the comment `# spinel: bake` on the line before it gets its
value at build time. Spinel runs the right side once, while it builds, and
puts the value into the binary. The program does not compute the value at
startup, and it does not need the files the value came from.

```ruby
# lib/kana.rb
module Kana
  def self.read(path)
    h = {}
    File.readlines(path, chomp: true).each { |l| k, v = l.split("\t"); h[k] = v }
    h
  end

  # spinel: bake
  TABLE = read(File.join(__dir__, "../data/kana.tsv")).freeze
end
```

```sh
spinel app.rb --bake-input='data/*.tsv'
```

CRuby and Fluxpinel read the mark as a comment, so the same source computes
the value at startup there.

In a spin project, `spin.toml` declares the inputs and what stage 0 may
read, and `spin build` passes them on. A change of an input file builds the
program again.

```toml
[bake]
inputs = ["data/*.tsv"]   # globs from the root of the project
allow = ["ENV:LANG"]
```

## Where a mark can go

- The mark is on the line right before the write of a constant
  (`NAME = value`), at the top level or in the body of a class or module.
  A mark before anything else is an error.
- The file of a marked constant holds definitions only: `class`, `module`,
  `def`, constant writes, `require`, `require_relative`, `attr_*`,
  `include`, `extend` and the visibility calls. Any other statement is an
  error. Stage 0 loads the file, and a statement such as `puts` would run at
  build time.

## How it works

1. Stage 0. Spinel writes a program that loads the files with marks, and
   writes each marked constant with `Marshal.dump`, and the `frozen?` flag of
   each object in it. Spinel compiles the program (`--bake-stage0`) and runs
   it. An exception there stops the build with its backtrace. What stage 0
   prints shows in the log of the build.
2. The build. The constant takes the kind of its value, the kind a literal
   of the value would take: an Array of Integers alone is an Integer Array,
   a Hash of Strings to Integers a Hash of that kind, an Array with a nil or
   of mixed classes a general Array, an object of a class of the program
   that class. This kind can be narrower or wider than what Spinel infers
   from the right side. The right side is typed, but its code does not run.
   `--emit-types` shows the kind. Another assignment of the constant that
   makes its kind wider stops the build.
   Spinel reads the Marshal bytes back, and writes the value in one of three
   ways, which the build prints for each constant:
   - `static`: a frozen Array of Integers, of Floats, or of frozen Strings
     in UTF-8 is a static object in the binary. Nothing runs at startup, and
     its elements lie in read-only memory (docs/internals/bake.md). Each
     String is an object of its own, as in CRuby: not the literal of its
     text, nor an equal String of another constant.
   - `Hash of Strings to Integers`: such a Hash is built at startup straight
     from its keys and values.
   - `marshal`: any other value. The C holds the Marshal bytes, loads them
     where the constant was written, converts the value to the constant's
     kind, and freezes again what was frozen.

Marshal keeps the shared and cyclic parts of a value. A value of a class of
the program bakes too.

`--bake-mode=marshal` writes every value as Marshal bytes, and
`--bake-mode=static` prints why a value cannot be static. The default,
`auto`, takes `static` whenever the value allows it: it was the faster and
the smaller in each measurement, from 1000 to 10000000 elements
(spinel-bake, `bench/bake/m0.md`).

## What stage 0 may read

A baked value must not hold a value of the build machine. Stage 0 stops the
build when the right side reads one of these, with the constant and a code
of the specification of spinel-bake (`docs/spec.md` there):

| Read | Code | Allow it with |
|---|---|---|
| A file that is not an input, its attributes, a directory listing, a relative path; a write | SB0201 | `--bake-input=GLOB` |
| `ENV["NAME"]` | SB0202 | `--bake-allow=ENV:NAME` |
| `Time.now`, the real-time clock | SB0203 | `--bake-allow=time` |
| `rand`, `Random.new` with no seed, `/dev/urandom` | SB0204 | `--bake-allow=random` |
| `Dir.pwd`, `Dir.home`, the user database | SB0205 | not allowed |
| `ARGV`, `$0` | SB0206 | not allowed |
| The host name | SB0207 | not allowed |
| A command (`system`, a backquote, `spawn`) | SB0208 | not allowed |
| The network | SB0209 | not allowed |

The root of the program is the nearest directory above the entry file that
holds `spin.toml`, else the directory of the entry file. A file with a mark
must be under it (SB0105). A glob of `--bake-input` names files from the
root; a directory takes all the files under it. Write paths from `__dir__`.

Do not bake a secret. A baked value is in the binary, for anyone with the
binary to read.

The guard is `lib/spinel_bake_guard.c`, the same file as the guard of
spinel-bake. Stage 0 links it, and it replaces the functions of the C
library that read those values. Stage 0 runs in an empty directory with no
environment but the variables named `SPINEL_*` and those of
`--bake-allow=ENV:NAME`.

A read that does not go through the C library is not seen, so stage 0 runs
twice and stops when the two values of a constant differ (SB0210): the
value depends on something that is not an input. A constant that read an
allowed time or random number is left out of that comparison.
`--bake-verify` runs stage 0 even when the cache holds its values.

## The cache

Stage 0 runs again only when its C, the guard, an input file, the compiler,
or an option (`--int-overflow`, `--cc`, `--bake-allow`, `--bake-input`) changes.
The results are under `$SPINEL_CACHE_DIR/bake` (else
`$XDG_CACHE_HOME/spinel/bake`, else `~/.cache/spinel/bake`).
`SPINEL_BAKE_LOG=1` prints `stage 0 cached` when the cache answers.

## Which constants to bake

`spinel bake --suggest app.rb [-- ARGS]` builds the program with a timer
around each constant write, runs it once with ARGS, and lists the
constants worth a mark: each took 1 ms or more, read nothing of the build
machine, and lies in a file of definitions only. For the others it says
why not. It does not add a mark.

```
candidates:
      14.550 ms  Dict::WORDS  lib/dict.rb:9  (reads data/words.txt: declare it with --bake-input)
not candidates:
       0.019 ms  Conf::USER  lib/conf.rb:2: reads the build machine: ENV["USER"] is read
```

## Limits

- A constant path write (`Mod::NAME = value`) does not take a mark yet.
- A value the compiler cannot read back (a Hash with a default value, a
  Struct) takes the kind Spinel infers from the right side, and loads by
  `Marshal.load`. A Hash keeps its default value, if it is of the kind of
  the values (an Integer for a Hash of Integers).
- A value Marshal cannot write does not bake (`docs/limitations.md`).
- `object_id` of a baked object differs from a run that computes it.
- The binary holds each value: a large value makes a large binary. The
  build prints the size of each value.
- A `marshal` value is loaded by `Marshal.load` into a general Array or
  Hash, then copied into the constant's kind. For a big nested value this
  can be slower than computing it from its text. A Hash of Strings to
  Integers and a static Array avoid that load.
- A static Array is one object for each run of its write: a write that runs
  twice (in a loop) gives the same object twice, where CRuby makes two.
- Stage 0 runs on the build machine. With `--target=wasm32-wasi`, an
  Integer of a value that does not fit 32 bits stops the build.

`make bake-test` runs the tests in `test/bake`.
