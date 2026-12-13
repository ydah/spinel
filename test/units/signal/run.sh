#!/bin/sh
# The default SIGTERM handler of a program spinel link builds.
spinel=$1
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-signal.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
cp "$here"/app.rb "$here"/app.plan "$tmp"/
cd "$tmp"
fail() { echo "signal-test: FAIL: $1"; exit 1; }
"$spinel" link --plan app.plan -o app > /dev/null 2>&1 || fail "link"
./app > out 2>&1 &
pid=$!
n=0
while [ ! -f ready ]; do
  n=$((n + 1)); [ $n -gt 100 ] && fail "no ready file"
  sleep 0.1
done
kill -TERM $pid
wait $pid || fail "the signal ended the program"
cmp -s out "$here/expected" || { diff out "$here/expected"; fail "output"; }
echo "signal-test: passed"
