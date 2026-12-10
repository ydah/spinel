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
2. The build. The constant's kind is the one Spinel infers from the right
   side, as without the mark. The code of the right side does not run: the
   C holds the Marshal bytes, loads them where the constant was written,
   converts the value to the constant's kind, and freezes again what was
   frozen.

Marshal keeps the shared and cyclic parts of a value. A value of a class of
the program bakes too.

## What stage 0 may read

A baked value must not hold a value of the build machine. Stage 0 stops the
build when the right side reads one of these:

| Read | Allow it with |
|---|---|
| `ENV["NAME"]` | `--bake-allow=ENV:NAME` |
| `Time.now` | `--bake-allow=time` |
| `rand`, `Random.new` with no seed | `--bake-allow=random` |
| `ARGV`, `$0`, `Dir.pwd`, a relative path | not allowed |
| A file that is not an input | `--bake-input=GLOB` |

A glob of `--bake-input` names files from the directory of the entry file.
Write paths from `__dir__`.

Do not bake a secret. A baked value is in the binary, for anyone with the
binary to read.

The checks replace the functions of the C library that read those values in
the program of stage 0. They do not see `ENV.to_h` or `ENV.each`, which read
the environment directly, or a variable named `SPINEL_*`, which the runtime
reads for its own settings.

`--bake-verify` runs stage 0 twice and stops when the two values differ:
the value then depends on something that is not an input.

## The cache

Stage 0 runs again only when its C, an input file, the compiler, or an
option (`--int-overflow`, `--cc`, `--bake-allow`, `--bake-input`) changes.
The results are under `$SPINEL_CACHE_DIR/bake` (else
`$XDG_CACHE_HOME/spinel/bake`, else `~/.cache/spinel/bake`).
`SPINEL_BAKE_LOG=1` prints `stage 0 cached` when the cache answers.

## Limits

- A constant path write (`Mod::NAME = value`) does not take a mark yet.
- A value Marshal cannot write does not bake (`docs/limitations.md`).
- `object_id` of a baked object differs from a run that computes it.
- The binary holds the Marshal bytes of each value: a large value makes a
  large binary. The build prints the size of each value.
- The load is `Marshal.load` into a general Array or Hash, then a copy into
  the constant's kind. For a big Hash this is slower than building it from
  its text: 58 ms against 21 ms for 100000 words on an Apple M4 Pro. Bake
  a small table, or a value that is slow to compute, not a big dictionary.
- Stage 0 runs on the build machine. With `--target=wasm32-wasi`, an
  Integer of a value that does not fit 32 bits stops the build.

`make bake-test` runs the tests in `test/bake`.
