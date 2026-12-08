#!/bin/zsh
# Smoke test: proof for the integration Control Gates of specs 0001–0006.
# Builds with warnings as errors, plays ~1.5 s piped (no TTY) twice, stops with SIGINT, checks the output.
# It briefly loads every core and the GPU; you may hear a short chirp.
set -u
cd "$(dirname "$0")/.."

fail=0
check() { if eval "$2"; then echo "  ok    $1"; else echo "  FAIL  $1"; fail=1; fi; }

# play_briefly OUTFILE [args...]: run ~1.5 s, stop with SIGINT, leave the exit code in $code
play_briefly() {
  local out=$1; shift
  ./cpu_sing "$@" >"$out" 2>&1 &
  local pid=$!
  sleep 1.5
  kill -INT $pid
  wait $pid
  code=$?
}

echo "build"
clang -O2 -Wall -Wextra -Werror -fobjc-arc -o cpu_sing cpu_sing.c gpu.m \
      -framework Metal -framework Foundation
built=$?
check "0001 G1  builds with no warnings" '[ $built -eq 0 ] && [ -x ./cpu_sing ]'

echo "run (default octave)"
out=$(mktemp)
play_briefly "$out"
check "0001 G2  stops on SIGINT with exit code 0"        '[ $code -eq 0 ]'
check "0002 G1  banner names the GPU"                     'grep -q "CPU cores + .*GPU" "$out"'
check "0006 G1  banner counts all hw.ncpu cores"          'grep -q "$(sysctl -n hw.ncpu) CPU cores" "$out"'
check "0003 G1  tagline is printed"                       'grep -q "A chip orchestra for Apple Silicon" "$out"'
check "0003 G1  first note line (E7 2637 Hz)"             'grep -q "E7 *2637.0 Hz" "$out"'
check "0003 G1  intermission message after SIGINT"        'grep -q "Intermission" "$out"'
check "0003 G2  no escape sequences when piped"           '! grep -q $'"'"'\033'"'"' "$out"'

echo "run (-o 2)"
play_briefly "$out" -o 2
check "0004 G1  -o 2 plays E6 1318.5 Hz, range C6 – G6"   '[ $code -eq 0 ] && grep -q "E6 *1318.5 Hz" "$out" && grep -q "C6 – G6" "$out"'

echo "arguments"
err=$(mktemp)
for bad in "-o 9" "-o x" "-o -1" "extra"; do
  ./cpu_sing ${=bad} >"$out" 2>"$err"; c=$?
  check "0004 G2  '$bad' → exit 2, usage, no banner" \
        '[ $c -eq 2 ] && grep -q "usage:" "$err" && ! grep -q "orchestra" "$out"'
done
./cpu_sing -h >"$out" 2>&1; c=$?
check "0004 G3  -h → usage, exit 0"                        '[ $c -eq 0 ] && grep -q "usage:" "$out"'

rm -f "$out" "$err"
if [ $fail -eq 0 ]; then echo "PASS"; else echo "FAILED"; fi
exit $fail
