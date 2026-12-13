#!/bin/sh
# units_corpus.sh -- run the test programs each built as one unit of a
# program (docs/units.md), outside the gate: a unit shares the runtime of a
# root kernel, so a file-scope state that each translation unit should not
# keep apart shows here (docs/internals/unit.md, "The state of a
# translation unit").
#
# Usage: tools/units_corpus.sh [-j N] [FILE.rb...]   (default: test/*.rb)
# A program with a .stdin or .args file, with no .expected, that spinel
# refuses, or that needs a package's native objects is skipped.
# Prints each failure and the counts; exits 1 when one fails.
# Environment: SPINEL, CC, UNITS_CORPUS_TIMEOUT (seconds, default 10).
set -u
top=$(cd "$(dirname "$0")/.." && pwd)
self=$top/tools/units_corpus.sh
SPINEL=${SPINEL:-$top/bin/spinel}
CC=${CC:-cc}
to=${UNITS_CORPUS_TIMEOUT:-10}
one() {   # FILE: prints PASS, SKIP, or FAIL and why
  f=$1; case $f in /*) ;; *) f=$PWD/$f ;; esac
  n=$(basename "$f" .rb); d=$tmp/$n
  # (promote_*.rb runs only in the promote lane, as in make test)
  case $n in promote_*) echo "SKIP $n"; return ;; esac
  if [ ! -f "$f.expected" ] || [ -f "$f.stdin" ] || [ -f "$f.args" ]; then echo "SKIP $n"; return; fi
  # (a program the compiler refuses as a whole program is no unit test;
  # compiled and run from the top as make test does: __FILE__, $0, paths)
  mkdir -p "$d" && cd "$top" || return
  if ! "$SPINEL" "${f#$top/}" -c --no-line-map --unit u --unit-base 100 -o "$d/u.c" >"$d/log" 2>&1; then echo "SKIP $n"; return; fi
  # (a program that uses threads is a threaded one: its unit, the root and the runtime)
  mt=; grep -q "/\* SPINEL_USES_THREADS \*/" "$d/u.c" && mt=_mt
  # (String#crypt is libcrypt's crypt(3) off Darwin and OpenBSD, as the driver links it)
  crypt=; case $(uname -s) in Darwin|OpenBSD) ;; *) grep -q "sp_str_crypt(" "$d/u.c" && crypt=-lcrypt ;; esac
  if ! $CC -O0 -w ${mt:+-DSP_THREADS} -I"$top/lib" -c "$d/u.c" -o "$d/u.o" 2>"$d/log" ||
     ! $CC "$tmp/root$mt.o" "$tmp/main.o" "$d/u.o" "$top/lib/libspinel_rt$mt.a" $crypt -lm -lpthread -o "$d/a" 2>>"$d/log"; then
    # (a package's native objects, which only the driver links: the first
    # missing symbol is one the program declares extern, or a package's C defines)
    u=$(sed -n 's/.*"_\{0,1\}\(sp_[A-Za-z0-9_]*\)".*/\1/p; s/.*undefined reference to .\(sp_[A-Za-z0-9_]*\).*/\1/p' "$d/log" | head -1)
    if [ -n "$u" ] && { grep -q "^extern [^(]*[ *]$u(" "$d/u.c" || grep -qs "[ *]$u(" "$top"/packages/*/*.c; }; then
      echo "SKIP $n"; rm -rf "$d"; return
    fi
    echo "FAIL $n (cc: $(head -1 "$d/log"))"; rm -rf "$d"; return
  fi
  if command -v timeout >/dev/null 2>&1; then timeout "$to" "$d/a" > "$d/out" 2>/dev/null </dev/null
  else "$d/a" > "$d/out" 2>/dev/null </dev/null; fi
  # (a line's trailing CR dropped on both sides, as make test does: STRIP_CR)
  cr=$(printf "\r")
  LC_ALL=C sed "s/$cr\$//" "$d/out" > "$d/out.n"; LC_ALL=C sed "s/$cr\$//" "$f.expected" > "$d/exp.n"
  if cmp -s "$d/out.n" "$d/exp.n"; then echo "PASS $n"; else echo "FAIL $n (output)"; fi
  rm -rf "$d"
}
# (one program: units_corpus.sh --one TMP FILE, run by the loop below)
if [ "${1-}" = "--one" ]; then tmp=$2; one "$3"; exit 0; fi
jobs=4
if [ "${1-}" = "-j" ]; then jobs=$2; shift 2; fi
[ $# -gt 0 ] || set -- "$top"/test/*.rb
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-ucorpus.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
# the root kernel and the driver, once
: > "$tmp/root.rb"
"$SPINEL" "$tmp/root.rb" -c --no-line-map --ext-init root_init --unit-root -o "$tmp/root.c" >/dev/null 2>&1 &&
  $CC -O0 -w -I"$top/lib" -c "$tmp/root.c" -o "$tmp/root.o" &&
  $CC -O0 -w -DSP_THREADS -I"$top/lib" -c "$tmp/root.c" -o "$tmp/root_mt.o" || { echo "units-corpus: the root kernel does not build"; exit 2; }
printf 'void root_init(void);\nvoid sp_unit_args(int, char **);\nvoid u_init(void);\nvoid sp_unit_main_end(void);\nint main(int argc, char **argv) { root_init(); sp_unit_args(argc, argv); u_init(); sp_unit_main_end(); return 0; }\n' > "$tmp/main.c"
$CC -O0 -w -c "$tmp/main.c" -o "$tmp/main.o" || exit 2
for f in "$@"; do printf '%s\n' "$f"; done | xargs -P "$jobs" -I{} sh "$self" --one "$tmp" {} > "$tmp/results"
grep '^FAIL' "$tmp/results" | sort
p=$(grep -c '^PASS' "$tmp/results"); x=$(grep -c '^FAIL' "$tmp/results"); s=$(grep -c '^SKIP' "$tmp/results")
echo "units-corpus: $p passed, $x failed, $s skipped"
[ "$x" -eq 0 ]
