#!/bin/sh
# spinel link: build the plan, rebuild only what a change needs, and refuse
# stale, cyclic or overlapping units. Usage: run.sh SPINEL
set -e
spinel=$1
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-link.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
cp "$here"/*.rb "$here"/*.rbs "$here"/app.plan "$tmp"/
cd "$tmp"
fail() { echo "link-test: FAIL: $1"; exit 1; }
built() { "$spinel" link --plan app.plan -o app 2>&1 | sed -n 's/^unit \([a-z]*\): compile$/\1/p' | tr '\n' ' '; }
[ "$(built)" = "geo shop app " ] || fail "first build"
./app > out && cmp -s out "$here/expected" || fail "output"
[ "$(built)" = "" ] || fail "nothing changed, something was compiled"
sed 's/@items.sum { |i| i.price }/@items.sum(\&:price)/' geo.rb > g && mv g geo.rb
[ "$(built)" = "geo " ] || fail "a body change compiled more than geo"
sed 's/price < 4/price < 5/' geo.rb > g && mv g geo.rb
[ "$(built)" = "geo shop " ] || fail "an inline change did not compile shop again"
./app | tail -1 | grep -q 'true, true' || fail "the inline change did not reach shop"
# a unit compiled against an interface its owner no longer has
sed 's/"unit": "geo", "fingerprint": "./"unit": "geo", "fingerprint": "X/' app.units/shop.unit.json > s && mv s app.units/shop.unit.json
"$spinel" link app.units/geo.unit.json app.units/shop.unit.json app.units/app.unit.json -o app2 2>err && fail "stale accepted"
grep -q "inconsistent assumptions over the interface of geo" err || fail "stale message"
# a cycle and an overlap, from manifests alone
mk() { printf '{\n  "unit": "%s",\n  "base": %s,\n  "ncls": %s,\n  "fingerprint": "f%s",\n  "inline_fingerprint": "",\n  "abi": "x",\n  "imports": [%s],\n  "ctypes": []\n}\n' "$1" "$2" "$3" "$1" "$4" > "$1.unit.json"; : > "$1.c"; }
mk a 100 110 '{"unit": "b", "fingerprint": "fb", "inline_fingerprint": ""}'
mk b 200 210 '{"unit": "a", "fingerprint": "fa", "inline_fingerprint": ""}'
"$spinel" link a.unit.json b.unit.json -o c 2>err && fail "cycle accepted"
grep -q "cycle: a -> b -> a" err || fail "cycle message"
mk a 100 110 ''; mk b 105 120 ''
"$spinel" link a.unit.json b.unit.json -o c 2>err && fail "overlap accepted"
grep -q "class ids of units a" err || fail "overlap message"
# the scale program split in four units (a subclass, an included module, a
# builtin library before the prelude) answers as the one file does
sh "$here/../../scale/gen_units.sh" 3 split
(cd split && "$spinel" link --plan app.plan -o app > /dev/null 2>&1 && "$spinel" whole.rb -o whole > /dev/null 2>&1) || fail "split build"
[ "$(split/app)" = "$(split/whole)" ] || fail "the split program answers differently"
echo "link-test: passed"
