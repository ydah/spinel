#!/bin/sh
# Spinel::Unit.load: a host that declares `interface _Plugin` loads two
# plugins that implement it; a plugin built against another version of
# the contract, one whose class lacks a method of it, a file that is no
# unit, a missing file and a unit compiled without a GC raise LoadError. Usage: run.sh SPINEL
set -e
spinel=$1
here=$(cd "$(dirname "$0")" && pwd)
lib=$(cd "$(dirname "$spinel")/../lib" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-plugin.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
cp "$here"/*.rb "$here"/*.rbs "$tmp"/
cd "$tmp"
fail() { echo "plugin-test: FAIL: $1"; exit 1; }
case $(uname -s) in Darwin) shared="-shared -undefined dynamic_lookup" ;; *) shared="-shared" ;; esac
q() { "$@" > log 2>&1 || { sed -n 1,10p log; fail "$*"; }; }
q "$spinel" iface api.rbs --unit api --base 0 -o api.iface
q "$spinel" iface api2.rbs --unit api --base 0 -o api2.iface
q "$spinel" host.rb -c --no-line-map --unit host --unit-base 100 --ext-class all --use api.iface -o host.c
q "$spinel" link host.unit.json --dynamic -o host
plugin() {   # NAME BASE CONTRACT
  q "$spinel" iface "$1.rbs" --unit "$1" --base "$2" -o "$1.iface"
  use=""; [ "$3" = - ] || use="--use $3.iface"
  q "$spinel" "$1.rb" -c --no-line-map --unit "$1" --unit-base "$2" --ext-class all --iface "$1.iface" $use -o "$1.c"
  q cc -O1 -w -fPIC -I"$lib" -c "$1.c" -o "$1.o"
  q cc $shared "$1.o" -o "$1.so"
}
plugin hello 200 api
plugin counter 300 api
plugin old 400 api2
plugin bad 500 -
# a plugin compiled for a runtime without a GC, loaded by one with it
mkdir mt && q cc -O1 -w -DSP_GC_NONE -fPIC -I"$lib" -c hello.c -o mt/hello.o && q cc $shared mt/hello.o -o mt/hello.so
echo 'int x;' > none.c && q cc -fPIC -c none.c -o none.o && q cc $shared none.o -o none.so
./host ./mt/hello.so ./hello.so ./counter.so ./old.so ./bad.so ./none.so ./missing.so > out 2>&1 || { cat out; fail "status"; }
cmp -s out "$here/expected" || { cat out; diff -u "$here/expected" out; fail "output"; }
echo "plugin-test: passed"
