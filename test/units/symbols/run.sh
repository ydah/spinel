#!/bin/sh
# Symbols made by the Threads of a unit at once (the root kernel's intern
# takes its lock). Run a few times: a lost entry crashed or answered wrong
# now and then. Usage: run.sh SPINEL
spinel=$1
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-symbols.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
cp "$here"/app.rb "$here"/app.plan "$tmp"/
cd "$tmp"
fail() { echo "symbols-test: FAIL: $1"; exit 1; }
"$spinel" link --plan app.plan -o app > /dev/null 2>&1 || fail "link"
for i in 1 2 3 4 5; do
  ./app > out 2>&1 || fail "run $i crashed"
  cmp -s out "$here/expected" || fail "run $i output"
done
echo "symbols-test: passed"
