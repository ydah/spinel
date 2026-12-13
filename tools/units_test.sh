#!/bin/sh
# units_test.sh -- build and run the programs of test/units (docs/units.md).
#
# Each directory of test/units holds a `units` file, host.c and expected.
# A line of `units` names a Ruby file and how it joins the program:
#   root FILE         the root kernel (--ext-init root_init --unit-root)
#   unit FILE BASE    a unit linked into the program (--unit NAME --unit-base BASE)
#   so FILE BASE      a unit built as a shared object; host.c gets its path
#   threads           (first) everything is built with threads (-DSP_THREADS)
# NAME is the file's base name. The host links the root, the units and the
# runtime, and its output must be `expected`.
#
# Usage: tools/units_test.sh [DIR...]   (default: every directory of test/units)
# Environment: SPINEL, CC, SPINEL_GC_STRESS (passed to the program).
set -u
top=$(cd "$(dirname "$0")/.." && pwd)
SPINEL=${SPINEL:-$top/bin/spinel}
CC=${CC:-cc}
whole_of() {
  case $(uname -s) in
    Darwin) echo "-Wl,-force_load,$top/lib/$1" ;;
    # (the whole archive has String#crypt, libcrypt's crypt(3) off Darwin and OpenBSD)
    OpenBSD) echo "-Wl,--whole-archive $top/lib/$1 -Wl,--no-whole-archive" ;;
    *) echo "-Wl,--whole-archive $top/lib/$1 -Wl,--no-whole-archive -lcrypt" ;;
  esac
}
case $(uname -s) in
  Darwin) export_dyn="-Wl,-export_dynamic"; shared="-shared -undefined dynamic_lookup" ;;
  *) export_dyn="-rdynamic"; shared="-shared" ;;
esac
[ $# -gt 0 ] || set -- "$top"/test/units/*/
pass=0; fail=0
for dir in "$@"; do
  dir=${dir%/}
  name=$(basename "$dir")
  if [ -x "$dir/run.sh" ]; then   # a test of its own (test/units/link)
    if sh "$dir/run.sh" "$SPINEL"; then pass=$((pass + 1)); else fail=$((fail + 1)); fi
    continue
  fi
  tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-units.XXXXXX")
  objs=""; so=""; ok=1
  mt=""; whole=$(whole_of libspinel_rt_unithost.a); libs="-lm"
  while read -r kind file base; do
    [ -n "$kind" ] || continue
    if [ "$kind" = threads ]; then
      mt="-DSP_THREADS"; whole=$(whole_of libspinel_rt_mt_unithost.a); libs="-lm -lpthread"
      continue
    fi
    unit=$(basename "$file" .rb)
    case $kind in
      root) flags="--ext-init root_init --unit-root" ;;
      unit|so) flags="--unit $unit --unit-base $base --ext-class all" ;;
      *) echo "units-test: $name: unknown line: $kind"; ok=0; break ;;
    esac
    if ! (cd "$dir" && $SPINEL "$file" -c --no-line-map $flags -o "$tmp/$unit.c") >"$tmp/spinel.out" 2>&1; then
      echo "units-test: $name: FAIL (spinel $file)"; sed -n 1,5p "$tmp/spinel.out"; ok=0; break
    fi
    if [ "$kind" = so ]; then
      $CC -O1 -w $mt -fPIC -I"$top/lib" -c "$tmp/$unit.c" -o "$tmp/$unit.o" 2>"$tmp/cc.err" &&
        $CC $shared "$tmp/$unit.o" -o "$tmp/$unit.so" 2>>"$tmp/cc.err" || { echo "units-test: $name: FAIL (cc $unit.so)"; sed -n 1,5p "$tmp/cc.err"; ok=0; break; }
      so="$tmp/$unit.so"
    else
      $CC -O1 -w $mt -I"$top/lib" -c "$tmp/$unit.c" -o "$tmp/$unit.o" 2>"$tmp/cc.err" || { echo "units-test: $name: FAIL (cc $unit.c)"; sed -n 1,5p "$tmp/cc.err"; ok=0; break; }
      objs="$objs $tmp/$unit.o"
    fi
  done < "$dir/units"
  if [ $ok -eq 1 ]; then
    if $CC -O1 -w $mt -I"$top/lib" -I"$tmp" "$dir/host.c" $objs $export_dyn $whole $libs -o "$tmp/host" 2>"$tmp/cc.err"; then
      "$tmp/host" $so > "$tmp/out" 2>&1; rc=$?
      if [ $rc -eq 0 ] && cmp -s "$dir/expected" "$tmp/out"; then pass=$((pass + 1))
      else echo "units-test: $name: FAIL (status $rc)"; diff -u "$dir/expected" "$tmp/out" | sed -n 1,20p; ok=0; fi
    else echo "units-test: $name: FAIL (cc host.c)"; sed -n 1,5p "$tmp/cc.err"; ok=0; fi
  fi
  [ $ok -eq 1 ] || fail=$((fail + 1))
  rm -rf "$tmp"
done
echo "units-test: $pass passed, $fail failed"
[ $fail -eq 0 ]
