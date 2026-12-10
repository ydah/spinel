#!/bin/sh
# Runs threaded tests under SPINEL_SCHED=random:SEED for a range of seeds
# and compares each run's output with test.rb.expected. A run that differs
# prints its seed and, when an exception ended it, its replay string.
#   tools/sched_seeds.sh [-n SEEDS] test.rb ...   (default 20 seeds)
set -u
cd "$(dirname "$0")/.." || exit 1
seeds=20
if [ "${1:-}" = -n ]; then seeds=$2; shift 2; fi
tmp=$(mktemp -d "${TMPDIR:-/tmp}/sp_seeds.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
runs=0 bad=0
for rb in "$@"; do
  [ -f "$rb.expected" ] || continue
  [ -f "$rb.args" ] || [ -f "$rb.stdin" ] && continue
  name=$(basename "$rb" .rb)
  ./spinel "$rb" -o "$tmp/$name" >/dev/null 2>&1 || continue
  s=1
  while [ "$s" -le "$seeds" ]; do
    SPINEL_SCHED=random:$s perl -e 'alarm 20; exec @ARGV' "$tmp/$name" \
      >"$tmp/out" 2>"$tmp/err" </dev/null
    runs=$((runs + 1))
    if ! cmp -s "$tmp/out" "$rb.expected"; then
      bad=$((bad + 1))
      echo "$rb seed $s: $(grep -o 'SPINEL_SCHED=replay:[0-9a-zA-Z]*' "$tmp/err" || echo 'output differs')"
    fi
    s=$((s + 1))
  done
done
echo "sched-seeds: $runs runs, $bad differ"
