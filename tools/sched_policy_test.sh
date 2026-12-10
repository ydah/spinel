#!/bin/sh
# Runs each test/sched_policy/*.rb under the SPINEL_SCHED settings listed in
# test.rb.sched, ten times each. The ten runs have to print the same, and the
# runs of all the settings, each after a "== SETTING" line, have to equal
# test.rb.expected (make sched-policy-test).
set -u
cd "$(dirname "$0")/.." || exit 1
tmp=$(mktemp -d "${TMPDIR:-/tmp}/sp_schedtest.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
[ $# -gt 0 ] || set -- test/sched_policy/*.rb
pass=0 fail=0
for rb in "$@"; do
  name=$(basename "$rb" .rb)
  if ! ./spinel "$rb" -o "$tmp/$name" >/dev/null 2>"$tmp/$name.err"; then
    echo "FAIL $rb (spinel)"; cat "$tmp/$name.err"; fail=$((fail + 1)); continue
  fi
  : >"$tmp/$name.out"
  ok=1
  while read -r sched; do
    echo "== $sched" >>"$tmp/$name.out"
    SPINEL_SCHED=$sched "$tmp/$name" >"$tmp/run0" 2>&1
    for i in 1 2 3 4 5 6 7 8 9; do
      SPINEL_SCHED=$sched "$tmp/$name" >"$tmp/run" 2>&1
      cmp -s "$tmp/run0" "$tmp/run" || { echo "FAIL $rb: $sched printed differently in run $i"; ok=0; break; }
    done
    cat "$tmp/run0" >>"$tmp/$name.out"
  done <"$rb.sched"
  if [ $ok = 1 ] && cmp -s "$tmp/$name.out" "$rb.expected"; then pass=$((pass + 1))
  else
    [ $ok = 1 ] && { echo "FAIL $rb"; diff "$rb.expected" "$tmp/$name.out" | head -20; }
    fail=$((fail + 1))
  fi
done
echo "sched-policy-test: $pass passed, $fail failed"
[ "$fail" -eq 0 ]
