# Static objects: where their parts can live

Method 2 of build-time constant initialization (docs/bake.md) writes a
frozen object as a C initializer, so no code builds it at startup. This
page says which parts of such an object the runtime writes, and so where
each part can lie: in read-only memory (`.rodata`; `__TEXT,__const` on
macOS) or in writable memory (`.data`).

## The header

Every static object has a GC header (`SP_STATIC_GC_HDR`, lib/sp_types.h)
that links to itself. The header is in `.data`, for every kind:
`sp_gc_mark` writes the mark stamp into `h->marked` when a major mark
reaches the object (lib/sp_gc.c). A minor mark does not write it (`old`).

## The kinds

| Kind | Elements | Header and struct | Why |
|---|---|---|---|
| String (a frozen literal) | `.rodata` | `.data` | The bytes and their `sp_str_hdr` are const (`fzl_emit_defs`): the hash and the 7-bit flag are written at build time, and nothing writes a frozen String's bytes. The handle holds the GC header. |
| String (a baked one, B4) | `.data` | `.data` | An object of its own (`emit_static_string`), as a baked String is another object than the literal of its text. One definition holds the handle and the bytes, which point at each other, so it is not const. Nothing writes a frozen String's bytes. |
| `sp_IntArray` | `.rodata` | `.data` | Each writer of the elements checks `frozen` first (`sp_IntArray_push`, `_set`, `sort!`, `map!`, `fill`, `reverse!`, `concat`, `delete`, ...). The struct holds `nil_lo` and `nilbits`, which no reader writes, but it lies beside the header. |
| `sp_FloatArray` | `.rodata` | `.data` | As `sp_IntArray`. |
| `sp_StrArray` | `.rodata` after relocation (`__DATA,__const` on macOS) | `.data` | The elements are the handles of static Strings, addresses the loader fixes up; the C compiler puts them in a section that becomes read-only after that. A frozen element String refuses its writers (`<<`). |
| `sp_PolyArray`, Hashes, objects | - | - | Not a target: a boxed element can be any object, a Hash builds an index, and an object has its own writers (attr writers, instance variables). |

## The evidence

- The elements are `static const` arrays (`emit_static_array`,
  src/codegen_stmt.c). The linker puts them in read-only pages, so a write
  to one is a SIGSEGV. `nm -m` on the object file of a program shows
  `_sd` (the elements) in `__TEXT,__const` for Integers and Floats, in
  `__DATA,__const` for Strings, and `_so` (header and struct) in
  `__DATA,__data`.
- test/static_frozen_array_const.rb runs the readers (`sum`, `sort`,
  `bsearch`, `map`, `each_slice`, `hash`, `dup`, `join`, ...) and the
  writers (`<<`, `[]=`, `sort!`, `map!`, `pop`, `shift`, `unshift`,
  `clear`, `fill`, `reverse!`, `concat`, `delete`) on all three kinds of
  Array, then `GC.start`. The readers answer as CRuby does, each writer
  raises FrozenError, and nothing faults. It passes with
  `SPINEL_GC_VERIFY=1 SPINEL_GC_STRESS=2` too.
- The 12 tests of the corpus whose C has a static Array (of 150 that
  freeze an Array literal) give their expected output, with and without
  `SPINEL_GC_VERIFY=1 SPINEL_GC_STRESS=2`.

A test build with `mprotect` (the procedure's B2.2) is not needed: the
elements are in read-only pages in every build.

## Which constants are static

- B3: a constant whose value is `[e, ...].freeze`, each `e` an Integer, a
  Float or a String literal, the kind of the constant's Array. A literal
  elsewhere is not: it makes a new Array each time it runs.
- B4: a constant marked `# spinel: bake` whose value is deeply frozen and an
  Array of those kinds (docs/bake.md, `--bake-mode`).

## Which way a baked value takes (B5)

The table of spinel-bake (`bench/bake/modes.rb`) measured both ways on an
Array of Integers and an Array of Floats, frozen, of each size (Apple M4
Pro, a loaded machine: the startup times vary by a few ms).

| Rows | Way | Build (s) | Binary (KiB) | Startup (ms) | Peak RSS (KiB) |
|---|---|---|---|---|---|
| 1000 | marshal | 0.4 | 522 | 5.37 | 2224 |
| 1000 | static | 0.3 | 488 | 5.88 | 1824 |
| 100000 | marshal | 3.5 | 2301 | 23.95 | 17472 |
| 100000 | static | 1.2 | 2053 | 8.38 | 3392 |
| 1000000 | marshal | 19.9 | 18264 | 188.69 | 109168 |
| 1000000 | static | 7.8 | 16264 | 21.39 | 17440 |
| 10000000 | marshal | 69.9 | 177773 | 654.68 | 1151776 |
| 10000000 | static | 22.6 | 157986 | 26.82 | 158064 |

A static object builds faster, makes a smaller binary, and uses less
memory at every size; it starts as fast at 1000 rows and much faster above.
So `--bake-mode=auto` takes `static` whenever the value allows it, with no
lower bound on the size.

## A board (B6)

Not done on a board: the host has no board, and its arm-none-eabi-gcc has
no newlib headers. On the host, the map of the program's sections says what
a board's linker map would: for the table of 100000 rows with
`--bake-mode=static`, `nm -m` shows the elements (`_sd`) in
`__TEXT,__const` and the two objects (`_so`) in `__DATA,__data`; the
`__DATA,__data` section grows by 192 bytes over the marshal build, whose
Marshal bytes also lie in `__TEXT,__const` but are copied to the heap at
startup (the peak RSS above). On a board the elements go to flash and the
headers to RAM.

Stage 0 of a build for a board or for wasm is built with the host's
compiler (`cc`), so that it runs on the build machine.

## A Hash (B7)

The dictionary of spinel-bake (`Dict::WORDS`, a frozen Hash of 100000
Strings to Integers; Apple M4 Pro, the median of 31 runs, measured three
times):

| Build | Startup (ms) |
|---|---|
| the original (reads the text, builds the Hash) | 20.1 |
| baked, `--bake-mode=marshal` (`Marshal.load`, then a copy) | 60.0 |
| baked, `auto` (the Hash built straight from its pairs) | 10.9 |

`Marshal.load` makes a general Hash of boxed values first, and the copy
into `Hash[String, Integer]` makes a second one: that is what made the
marshal build slower than the original. `auto` writes the keys as one
static text, their lengths and the values as static arrays, and builds the
typed Hash from them at startup (`emit_baked_str_int_hash`,
src/codegen_stmt.c). It starts in about half the time of the original.

What is left of those 10.9 ms, split by a program that does the same two
steps under spinel (the best of 5):

| Step | Time (ms) |
|---|---|
| make the 100000 keys (a frozen String each) | 1.7 |
| insert them into the Hash: hash each key, probe, store (the index) | 5.5 |

The index is most of it. Static pairs with the index built at the first
read on the heap (the middle way of the design's open question) would only
move those 5.5 ms to the first read. The decision:

- Now: the straight build above, for a Hash of Strings to Integers. Other
  Hashes take the marshal way.
- Next, a design of its own: a frozen Hash whose index is built at build
  time too. The keys are static String literals, whose hash the compiler
  already computes (`fzl_emit_defs` writes it into each header), so the
  compiler can lay out `keys`, `vals` and `order` of `sp_StrIntHash` as
  static arrays at the runtime's capacity and probe order. It needs the
  runtime's hash and probe to be a fixed contract between the compiler and
  the runtime, and a static object kind for the Hash (its arrays are
  freed by `sp_StrIntHash_fin`, which a static object never reaches).

## The kind of a baked constant (A7)

The analysis gives a baked constant the kind of its value, not the kind of
its right side. `infer_type` answers the right side's node with the kind of
the value stage 0 wrote (`an_baked_value_type`, `analyze_const.c`), so
every pass that reads the write, and the counted setters, see that kind.
The nodes inside the right side keep their own kinds; codegen emits none
of them.

| Value | Kind |
|---|---|
| nil, true or false, Integer, Bignum, Float, String, Symbol | the scalar's |
| Range of Integers, Floats or Strings (an end may be nil) | `range`, `float_range`, `str_range` |
| Array of Integers, of Floats or of Strings alone | `int_array`, `float_array`, `str_array` |
| any other Array (empty, a nil, mixed, nested, objects) | `poly_array`; an Array of one class of the program is narrowed later as any is |
| Hash of String keys | `str_int_hash`, `str_str_hash`, else `str_poly_hash` |
| Hash of Integer keys | `int_int_hash`, `int_str_hash`, else `poly_poly_hash` |
| Hash of Symbol keys | `sym_poly_hash` |
| any other Hash | `poly_poly_hash` |
| object of a class of the program | that class |
| anything else | `poly` |

Codegen refuses a baked constant whose slot another assignment made of
another kind (A7.4): the slot would not hold the value stage 0 computed.
A pass after the fixpoint that changes the kind (the narrowing of object
Arrays) is not an assignment; the load converts the value to that kind.
`test/bake/types.rb` holds a value of each kind, and `make bake-test`
compares its `--emit-types` with `test/bake/types.kinds`.
