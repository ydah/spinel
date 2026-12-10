#!/bin/sh
# Builds Ruby tests against the event hooks archive (make event-hooks-archive)
# with the tracer (tools/event_trace.c) linked in, and checks them.
#
#   tools/event_trace_test.sh [test.rb ...]
#     test/event_hooks/*.rb by default: the program's output followed by the
#     tracer's summary has to equal test.rb.expected (make event-hooks-test).
#   tools/event_trace_test.sh --corpus [test.rb ...]
#     test/*.rb that use threads by default: the output alone has to equal
#     test.rb.expected, as in make test. A test with .args, .stdin, .opt or
#     .err.expected beside it is skipped.
# RT and EV_DEF name the runtime and the define (RT=lib/libspinel_rt_mt.a
# EV_DEF= runs the same leg without the hooks).
set -u
cd "$(dirname "$0")/.." || exit 1
CC=${CC:-cc}
RT=${RT:-lib/libspinel_rt_mt_ev.a}
EV_DEF=${EV_DEF--DSP_EVENT_HOOKS}
corpus=0
if [ "${1:-}" = --corpus ]; then corpus=1; shift; fi
tmp=$(mktemp -d "${TMPDIR:-/tmp}/sp_evtest.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT
if [ $# -eq 0 ]; then
  if [ $corpus = 1 ]; then set -- $(grep -l -E '\b(Thread|Queue|Mutex|ConditionVariable)\b' test/*.rb)
  else set -- test/event_hooks/*.rb; fi
fi
pass=0 fail=0 skip=0
for rb in "$@"; do
  name=$(basename "$rb" .rb)
  exp="$rb.expected"
  if [ $corpus = 1 ]; then
    if [ ! -f "$exp" ] || [ -f "$rb.args" ] || [ -f "$rb.stdin" ] || [ -f "$rb.opt" ] ||
       [ -f "$rb.err.expected" ]; then skip=$((skip + 1)); continue; fi
  fi
  if ! ./spinel "$rb" -c -o "$tmp/$name.c" >/dev/null 2>"$tmp/$name.err"; then
    # a test the compiler refuses is not this leg's
    [ $corpus = 1 ] && { skip=$((skip + 1)); continue; }
    echo "FAIL $rb (spinel)"; cat "$tmp/$name.err"; fail=$((fail + 1)); continue
  fi
  # only threaded programs link the threaded runtime
  if ! grep -q '^#define SP_THREADS' "$tmp/$name.c" && ! ./spinel --print-build "$rb" | grep -q 'SP_THREADS'; then
    skip=$((skip + 1)); continue
  fi
  # the cc recipe the compiler would use, with the hooks archive in place of
  # the threaded runtime
  ./spinel --print-build "$rb" >"$tmp/$name.recipe" 2>/dev/null
  flags=$(awk '$1 == "cflag" || $1 == "define" { printf " %s", $2 }
               $1 == "include" { printf " -I%s", $2 }' "$tmp/$name.recipe")
  libs=$(awk '$1 == "lib" || $1 == "object" || $1 == "link" { printf " %s", $2 }' "$tmp/$name.recipe")
  if ! $CC -O1 $flags $EV_DEF -w "$tmp/$name.c" tools/event_trace.c \
         "$RT" $libs -o "$tmp/$name" 2>>"$tmp/$name.err"; then
    echo "FAIL $rb (cc)"; tail -5 "$tmp/$name.err"; fail=$((fail + 1)); continue
  fi
  SPINEL_EVENT_SUMMARY="$tmp/$name.sum" perl -e 'alarm 30; exec @ARGV' "$tmp/$name" \
    >"$tmp/$name.out" 2>"$tmp/$name.stderr" </dev/null
  if [ $corpus = 0 ]; then cat "$tmp/$name.stderr" "$tmp/$name.sum" >>"$tmp/$name.out"; fi
  if cmp -s "$tmp/$name.out" "$exp"; then
    pass=$((pass + 1))
  else
    echo "FAIL $rb"; diff "$exp" "$tmp/$name.out" | head -10
    fail=$((fail + 1))
  fi
done
echo "event-hooks-test: $pass passed, $fail failed, $skip skipped"
[ "$fail" -eq 0 ]
