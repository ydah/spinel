#!/bin/sh
# units_bench.sh -- what a split build (docs/units.md) costs against one
# program, for docs/profiling.md.
#
#   tools/units_bench.sh [-k K]... [SPINEL]      (default: -k 100 -k 400)
#
# Builds the program of test/scale/gen_units.sh K as one file (plain, and
# --incremental) and as four units (spinel link --plan), then times the
# rebuild after each of three edits: a literal in a method body of
# Service0, the declared type of Model0#extra= (the interface changes), and
# the body of the transparent Model0#weight. It prints a Markdown table of
# wall times and which units were compiled again.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
KS=""
while [ $# -gt 0 ]; do
  case "$1" in
    -k) KS="$KS $2"; shift 2 ;;
    *) break ;;
  esac
done
[ -n "$KS" ] || KS="100 400"
SP=${1:-$ROOT/bin/spinel}
T=$(mktemp -d "${TMPDIR:-/tmp}/spinel-units-bench.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT

now() {
  d=$(date +%s.%N)
  case "$d" in *N) date +%s ;; *) echo "$d" ;; esac
}
timed() {
  _log=$1; shift
  _t0=$(now)
  "$@" > "$_log" 2>&1
  rc=$?
  wall=$(awk -v a="$_t0" -v b="$(now)" 'BEGIN { printf "%.1f", b - a }')
  [ $rc = 0 ] || { wall="FAILED"; tail -3 "$_log" | sed 's/^/  /' >&2; }
}
# edit N FILE: make edit N to FILE (the split file or whole.rb)
edit() {
  case $1 in
    1) awk '!d && /m.add\("t#/ { sub(/"t#/, "\"s#"); d = 1 } { print }' "$2" > "$2.new" ;;
    2) awk '/^class Model0 /{f=1} /^class Model1 /{f=0} f && /def extra=: \(Integer \| String\) -> void/ { sub(/String\)/, "String | nil)") } { print }' "$2" > "$2.new" ;;
    3) awk '/^class Model0 /{f=1} /^class Model1 /{f=0} f && /def weight = 2/ { sub(/= 2/, "= 3") } { print }' "$2" > "$2.new" ;;
  esac
  mv "$2.new" "$2"
}

echo "| K | build | cold | literal in a body | interface type | transparent body |"
echo "|---|---|---|---|---|---|"
for K in $KS; do
  D=$T/k$K
  sh "$ROOT/test/scale/gen_units.sh" "$K" "$D"
  cd "$D" || exit 2
  cp whole.rb whole0.rb
  timed plain.log "$SP" whole.rb -o whole
  row="| $K | one file | $wall |"
  for n in 1 2 3; do
    [ $n = 2 ] && { row="$row - |"; continue; }   # (one file has no interface)
    cp whole0.rb whole.rb
    edit $n whole.rb
    timed plain.$n.log "$SP" whole.rb -o whole
    row="$row $wall |"
  done
  echo "$row"
  cp whole0.rb whole.rb
  SPINEL_CACHE_DIR=$D/cache SPINEL_INCREMENTAL_STRICT=1 timed inc.log "$SP" whole.rb --incremental -o inc
  row="| $K | one file, --incremental | $wall |"
  for n in 1 2 3; do
    [ $n = 2 ] && { row="$row - |"; continue; }
    cp whole0.rb whole.rb
    edit $n whole.rb
    SPINEL_CACHE_DIR=$D/cache SPINEL_INCREMENTAL_STRICT=1 timed inc.$n.log "$SP" whole.rb --incremental -o inc
    row="$row $wall |"
  done
  echo "$row"
  cp whole0.rb whole.rb
  "$SP" whole.rb -o whole > /dev/null 2>&1
  timed link.log "$SP" link --plan app.plan -o app
  ./app > app.out; ./whole > whole.out
  cmp -s app.out whole.out || echo "units-bench: K=$K: the split program prints another answer" >&2
  row="| $K | units | $wall |"
  for n in 1 2 3; do
    case $n in 1) edit 1 service.rb ;; 2) edit 2 model.rbs ;; 3) edit 3 model.rb ;; esac
    timed link.$n.log "$SP" link --plan app.plan -o app
    again=$(sed -n 's/^unit \([a-z]*\): compile$/\1/p' link.$n.log | tr '\n' ' ')
    row="$row $wall ($again) |"
  done
  echo "$row"
  cd "$ROOT" || exit 2
done
