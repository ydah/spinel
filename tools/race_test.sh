#!/bin/sh
# Runs each test/race/*.rb built with `spinel --race` under the schedules
# SPINEL_SCHED=random:1..N (N: RACE_SCHEDULES, default 20). X.race lists the
# places the reports name, sorted; an empty one says no run may report.
# SPINEL_RACE names the detector's bridge object (make race-test).
set -u
cd "$(dirname "$0")/.." || exit 1
[ -n "${SPINEL_RACE:-}" ] || { echo "race-test: set SPINEL_RACE to a detector's bridge object (spinel-race's build/race.o)"; exit 2; }
n=${RACE_SCHEDULES:-20}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/sp_racetest.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
[ $# -gt 0 ] || set -- test/race/*.rb
pass=0 fail=0
for rb in "$@"; do
  name=$(basename "$rb" .rb)
  if ! (cd test/race && ../../spinel --race "$name.rb" -o "$tmp/$name") >"$tmp/build" 2>&1; then
    echo "FAIL $rb (build)"; tail -5 "$tmp/build"; fail=$((fail + 1)); continue
  fi
  : >"$tmp/err"
  s=1
  while [ "$s" -le "$n" ]; do
    (cd test/race && SPINEL_SCHED=random:$s "$tmp/$name") >/dev/null 2>"$tmp/err" </dev/null
    grep -q '^spinel-race:' "$tmp/err" && break
    s=$((s + 1))
  done
  sed -En 's/^  (previous )?(read|write) at ([^ ]*) by .*/\3/p' "$tmp/err" | sort -u >"$tmp/race"
  if cmp -s "$tmp/race" "test/race/$name.race" &&
     { [ ! -s "$tmp/race" ] || grep -q 'SPINEL_SCHED=replay:' "$tmp/err"; }; then
    pass=$((pass + 1))
  else
    echo "FAIL $rb"; diff "test/race/$name.race" "$tmp/race"; head -20 "$tmp/err"
    fail=$((fail + 1))
  fi
done
echo "race-test: $pass passed, $fail failed"
[ "$fail" -eq 0 ]
