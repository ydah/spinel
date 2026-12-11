#!/bin/sh
# %a{spinel:frozen}: a unit subclasses another unit's class and reads its
# fields. A field added to the class stops the link of a unit built
# against the old interface; that unit built again links. Usage: run.sh SPINEL
set -e
spinel=$1
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-frozen.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
cp "$here"/*.rb "$here"/*.rbs "$here"/app.plan "$tmp"/
cd "$tmp"
fail() { echo "frozen-test: FAIL: $1"; exit 1; }
"$spinel" link --plan app.plan -o app > log 2>&1 || { sed -n 1,10p log; fail "first build"; }
./app > out && cmp -s out "$here/expected" || { diff -u "$here/expected" out; fail "output"; }
mkdir old && cp app.units/app.c app.units/app.unit.json old/
# one more field in Item
sed 's/    @price = price/    @price = price\n    @stock = 0/' geo.rb > g && mv g geo.rb
sed 's/  @price: Integer/  @price: Integer\n  @stock: Integer/' geo.rbs > g && mv g geo.rbs
"$spinel" link --plan app.plan -o app > log 2>&1 || { sed -n 1,10p log; fail "second build"; }
grep -q "unit app: compile" log || fail "app was not compiled again"
"$spinel" link app.units/geo.unit.json old/app.unit.json -o app2 2>err && fail "the old app linked"
grep -q "inconsistent assumptions over the interface of geo" err || { cat err; fail "message"; }
./app > out && cmp -s out "$here/expected" || { diff -u "$here/expected" out; fail "output after the field"; }
# a subclass of a class that is not frozen is refused
sed 's/^%a{spinel:frozen}$//' geo.rbs > g && mv g geo.rbs
"$spinel" link --plan app.plan -o app > log 2>&1 && fail "a subclass of a class that is not frozen"
grep -q "cannot be subclassed unless its interface gives its layout" log || { sed -n 1,10p log; fail "refusal message"; }
echo "frozen-test: passed"
