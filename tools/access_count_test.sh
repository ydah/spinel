#!/bin/sh
# Builds test/instrument_access/*.rb with --instrument=access and the
# counting demo (tools/access_count.c) and checks the program's output
# followed by the counts against test.rb.expected (make instrument-access-test).
set -u
cd "$(dirname "$0")/.." || exit 1
CC=${CC:-cc}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/sp_acctest.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
[ $# -gt 0 ] || set -- test/instrument_access/*.rb
pass=0 fail=0
for rb in "$@"; do
  name=$(basename "$rb" .rb)
  if ! (cd "$(dirname "$rb")" && ../../spinel --instrument=access -c "$name.rb" -o "$tmp/$name.c") >/dev/null 2>"$tmp/$name.err"; then
    echo "FAIL $rb (spinel)"; cat "$tmp/$name.err"; fail=$((fail + 1)); continue
  fi
  ./spinel --instrument=access --print-build "$rb" >"$tmp/$name.recipe" 2>/dev/null
  flags=$(awk '$1 == "cflag" || $1 == "define" { printf " %s", $2 }
               $1 == "include" { printf " -I%s", $2 }' "$tmp/$name.recipe")
  libs=$(awk '$1 == "runtime" || $1 == "lib" || $1 == "object" || $1 == "link" { printf " %s", $2 }' "$tmp/$name.recipe")
  if ! $CC -O1 $flags -w "$tmp/$name.c" tools/access_count.c $libs -o "$tmp/$name" 2>>"$tmp/$name.err"; then
    echo "FAIL $rb (cc)"; tail -5 "$tmp/$name.err"; fail=$((fail + 1)); continue
  fi
  SPINEL_WORKERS=1 perl -e 'alarm 30; exec @ARGV' "$tmp/$name" >"$tmp/$name.out" 2>&1 </dev/null
  if cmp -s "$tmp/$name.out" "$rb.expected"; then
    pass=$((pass + 1))
  else
    echo "FAIL $rb"; diff "$rb.expected" "$tmp/$name.out" | head -10
    fail=$((fail + 1))
  fi
done
echo "instrument-access-test: $pass passed, $fail failed"
[ "$fail" -eq 0 ]
