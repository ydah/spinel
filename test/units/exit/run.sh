#!/bin/sh
# The end of a program spinel link builds is a whole program's end: the
# threads not run yet run, the at_exit hooks run while the others live and
# set the exit status, then those threads are ended. Usage: run.sh SPINEL
spinel=$1
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-exit.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
cp "$here"/app.rb "$here"/app.plan "$tmp"/
cd "$tmp"
fail() { echo "exit-test: FAIL: $1"; exit 1; }
"$spinel" link --plan app.plan -o app > /dev/null 2>&1 || fail "link"
./app > out; rc=$?
cmp -s out "$here/expected" || { diff out "$here/expected"; fail "output"; }
[ $rc -eq 7 ] || fail "exit status $rc, not the hook's 7"
# a root kernel an older compiler left, without sp_unit_main_end, is built again
sed '/^int sp_unit_main_end(void) {/,/^}/d' app.units/link-root.c > root.c && mv root.c app.units/link-root.c
echo old > app.units/link-root.key
rm -f app
"$spinel" link --plan app.plan -o app > /dev/null 2>&1 || fail "link over an older root"
./app > out; rc=$?
cmp -s out "$here/expected" && [ $rc -eq 7 ] || fail "the program over an older root"
echo "exit-test: passed"
