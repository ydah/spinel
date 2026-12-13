#!/bin/sh
# make bake-test: build-time constant initialization (docs/bake.md).
#
# Each test/bake/NAME.rb builds with the flags of its `# bake-flags:` line.
# The output of the program, or the first line of the compiler's error,
# must equal NAME.rb.expected. Then: a second build of the same inputs runs
# no stage 0, a change of an input runs it again, and a baked program runs
# with its data gone.
set -u
SPINEL=${SPINEL:-$(pwd)/spinel}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/spinel-bake.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
export SPINEL_CACHE_DIR="$tmp/cache"
export BAKE_GREETING=hello
pass=0
fail=0
ok() { pass=$((pass + 1)); }
ng() { fail=$((fail + 1)); echo "bake-test: FAIL $1"; }

cd test/bake || exit 1
for t in *.rb; do
  flags=$(sed -n 's/^# bake-flags: //p' "$t")
  # shellcheck disable=SC2086
  # (and once more under the checks of the GC: the same output)
  if "$SPINEL" "$t" -o "$tmp/bin" $flags >/dev/null 2>"$tmp/err"; then
    "$tmp/bin" >"$tmp/out" 2>&1
    SPINEL_GC_VERIFY=1 SPINEL_GC_STRESS=2 "$tmp/bin" >"$tmp/out2" 2>&1
    cmp -s "$tmp/out" "$tmp/out2" || echo "GC: $(head -3 "$tmp/out2")" >>"$tmp/out"
  else
    grep -v '^spinel: bake: ' "$tmp/err" | head -1 >"$tmp/out"
  fi
  if cmp -s "$tmp/out" "$t.expected"; then ok; else ng "$t"; diff "$t.expected" "$tmp/out" | head -10; fi
  rm -f "$tmp/bin"
done

# --bake-mode (B5): marshal writes no static object and gives the same
# output; static says why a value cannot be one.
if "$SPINEL" static.rb -o "$tmp/st" --bake-mode=marshal 2>"$tmp/err" >/dev/null && ! grep -q ': static,' "$tmp/err" &&
   "$tmp/st" | cmp -s - static.rb.expected; then ok; else ng "--bake-mode=marshal"; fi
"$SPINEL" static.rb -o "$tmp/st" --bake-mode=static 2>"$tmp/err" >/dev/null
if grep -q '^spinel: bake: St::LOOSE: not static: the Array is not frozen$' "$tmp/err" &&
   grep -q '^spinel: bake: St::INTS: static, 5 elements$' "$tmp/err"; then ok; else ng "--bake-mode=static"; cat "$tmp/err"; fi

# A7: --emit-types shows each baked constant with the kind of its value
# (types.rb: narrower and wider than inference gives its code).
"$SPINEL" --emit-types types.rb -o "$tmp/types.json" >/dev/null 2>&1
sed -n -E 's/.*"kind":"ConstantWriteNode","name":"([^"]*)","type":"([^"]*)".*/\1 \2/p' "$tmp/types.json" >"$tmp/out"
if cmp -s "$tmp/out" types.kinds; then ok; else ng "--emit-types of types.rb"; diff types.kinds "$tmp/out"; fi

# spinel bake --suggest (A11): the constants worth a mark, and why the
# others are not (the times vary: out)
(cd suggest && USER=someone "$SPINEL" bake --suggest app.rb) | sed -E 's/ +[0-9]+\.[0-9]+ ms/ T ms/' >"$tmp/out"
if cmp -s "$tmp/out" suggest/app.expected; then ok; else ng "bake --suggest"; diff suggest/app.expected "$tmp/out"; fi

# The Marshal reader of the compiler (A6), on the bytes CRuby wrote and on
# the bytes the runtime of spinel writes: one value, links and a cycle kept.
if "$SPINEL" marshal/write.rb -o "$tmp/mw" >/dev/null 2>&1 && "$tmp/mw" "$tmp/sp.m"; then ok; else ng "marshal/write.rb"; fi
for m in marshal/cruby.m "$tmp/sp.m"; do
  "$SPINEL" --bake-read-marshal "$m" "$(cat "$m.flags")" >"$tmp/out" 2>&1
  if cmp -s "$tmp/out" marshal/read.expected; then ok; else ng "the Marshal reader on $m"; diff marshal/read.expected "$tmp/out"; fi
done

# The cache, and a program with its data gone.
cp -R . "$tmp/proj"
cd "$tmp/proj" || exit 1
build() { SPINEL_BAKE_LOG=1 "$SPINEL" kana.rb -o "$tmp/kana" --bake-input='data/*' 2>&1 | grep -c 'stage 0 cached'; }
[ "$(build)" = 0 ] && ok || ng "the first build runs stage 0"
[ "$(build)" = 1 ] && ok || ng "a second build of the same inputs runs no stage 0"
printf 'ta\t\343\202\277\n' >>data/kana.tsv
[ "$(build)" = 0 ] && ok || ng "a changed input runs stage 0 again"
rm -rf data
[ "$("$tmp/kana" | tail -1)" = 4 ] && ok || ng "a baked program runs with its data gone"

# spin reads `[bake] inputs` of spin.toml (A9.3): an unchanged input builds
# nothing, a changed one builds again and runs stage 0 again.
bindir=$(cd "$(dirname "$SPINEL")" && pwd)
[ -x "$bindir/spin" ] || bindir=$bindir/bin
if [ -x "$bindir/spin" ]; then
  mkdir -p "$tmp/sp/bin" "$tmp/sp/lib" "$tmp/sp/data"
  cp lib/kana.rb "$tmp/sp/lib/"
  printf 'a\t\343\201\202\n' >"$tmp/sp/data/kana.tsv"
  printf '[package]\nname = "kanademo"\n\n[bake]\ninputs = ["data/*.tsv"]\n' >"$tmp/sp/spin.toml"
  printf 'require_relative "../lib/kana"\np Kana::TABLE.size\n' >"$tmp/sp/bin/kana.rb"
  spin() { (cd "$tmp/sp" && PATH="$bindir:$PATH" "$bindir/spin" build 2>&1); }
  spin >/dev/null
  [ "$("$tmp/sp/build/bin/kana")" = 1 ] && ok || ng "spin build of a baked constant"
  spin | grep -q 'up to date' && ok || ng "spin build with the inputs unchanged builds again"
  printf 'i\t\343\201\204\n' >>"$tmp/sp/data/kana.tsv"
  spin >/dev/null
  [ "$("$tmp/sp/build/bin/kana")" = 2 ] && ok || ng "spin build after a change of an input keeps the old value"
fi

echo "bake-test: $pass passed, $fail failed"
[ "$fail" = 0 ]
