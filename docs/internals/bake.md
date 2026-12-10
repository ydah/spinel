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
| `sp_IntArray` | `.rodata` | `.data` | Each writer of the elements checks `frozen` first (`sp_IntArray_push`, `_set`, `sort!`, `map!`, `fill`, `reverse!`, `concat`, `delete`, ...). The struct holds `nil_lo` and `nilbits`, which no reader writes, but it lies beside the header. |
| `sp_FloatArray` | `.rodata` | `.data` | As `sp_IntArray`. |
| `sp_StrArray` | `.rodata` after relocation (`__DATA,__const` on macOS) | `.data` | The elements are the handles of static literals, addresses the loader fixes up; the C compiler puts them in a section that becomes read-only after that. A frozen element String refuses its writers (`<<`). |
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
