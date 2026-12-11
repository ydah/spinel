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
  if [ ! -f "$f.expected" ] || [ -f "$f.stdin" ] || [ -f "$f.args" ]; then echo "SKIP $n"; return; fi
  # (a program the compiler refuses as a whole program is no unit test)
  mkdir -p "$d" && cd "$(dirname "$f")" || return
  if ! "$SPINEL" "$f" -c --no-line-map --unit u --unit-base 100 -o "$d/u.c" >"$d/log" 2>&1; then echo "SKIP $n"; return; fi
  if ! $CC -O0 -w -I"$top/lib" -c "$d/u.c" -o "$d/u.o" 2>"$d/log" ||
     ! $CC "$tmp/root.o" "$tmp/main.o" "$d/u.o" "$top/lib/libspinel_rt.a" -lm -lpthread -o "$d/a" 2>>"$d/log"; then
    # (a package's native objects, which only the driver links)
    if grep -q "Undefined symbols\|undefined reference" "$d/log" && grep -q "extern [^(]*sp_[A-Z][A-Za-z]*_[a-z]" "$d/u.c"; then
      echo "SKIP $n"; rm -rf "$d"; return
    fi
    echo "FAIL $n (cc: $(head -1 "$d/log"))"; rm -rf "$d"; return
  fi
  if command -v timeout >/dev/null 2>&1; then timeout "$to" "$d/a" > "$d/out" 2>/dev/null </dev/null
  else "$d/a" > "$d/out" 2>/dev/null </dev/null; fi
  if cmp -s "$d/out" "$f.expected"; then echo "PASS $n"; else echo "FAIL $n (output)"; fi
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
  $CC -O0 -w -I"$top/lib" -c "$tmp/root.c" -o "$tmp/root.o" || { echo "units-corpus: the root kernel does not build"; exit 2; }
printf 'void root_init(void);\nvoid sp_unit_args(int, char **);\nvoid u_init(void);\nint main(int argc, char **argv) { root_init(); sp_unit_args(argc, argv); u_init(); return 0; }\n' > "$tmp/main.c"
$CC -O0 -w -c "$tmp/main.c" -o "$tmp/main.o" || exit 2
for f in "$@"; do printf '%s\n' "$f"; done | xargs -P "$jobs" -I{} sh "$self" --one "$tmp" {} > "$tmp/results"
grep '^FAIL' "$tmp/results" | sort
p=$(grep -c '^PASS' "$tmp/results"); x=$(grep -c '^FAIL' "$tmp/results"); s=$(grep -c '^SKIP' "$tmp/results")
echo "units-corpus: $p passed, $x failed, $s skipped"
[ "$x" -eq 0 ]
