#!/bin/zsh
# Smoke test: proof for the integration Control Gates of specs 0001–0003.
# Builds with warnings as errors, plays ~1.5 s piped (no TTY), stops with SIGINT, checks the output.
# It briefly loads every core and the GPU; you may hear a short chirp.
set -u
cd "$(dirname "$0")/.."

fail=0
check() { if eval "$2"; then echo "  ok    $1"; else echo "  FAIL  $1"; fail=1; fi; }

echo "build"
clang -O2 -Wall -Wextra -Werror -fobjc-arc -o cpu_sing cpu_sing.c gpu.m \
      -framework Metal -framework Foundation
check "0001 G1  builds with no warnings" '[ $? -eq 0 ] && [ -x ./cpu_sing ]'

echo "run"
out=$(mktemp)
./cpu_sing >"$out" 2>&1 &
pid=$!
sleep 1.5
kill -INT $pid
wait $pid
code=$?

check "0001 G2  stops on SIGINT with exit code 0"        '[ $code -eq 0 ]'
check "0002 G1  banner names the GPU"                     'grep -q "CPU cores + .*GPU" "$out"'
check "0003 G1  tagline is printed"                       'grep -q "A chip orchestra for Apple Silicon" "$out"'
check "0003 G1  first note line (E7 2637 Hz)"             'grep -q "E7 *2637.0 Hz" "$out"'
check "0003 G1  intermission message after SIGINT"        'grep -q "Intermission" "$out"'
check "0003 G2  no escape sequences when piped"           '! grep -q $'"'"'\033'"'"' "$out"'

rm -f "$out"
if [ $fail -eq 0 ]; then echo "PASS"; else echo "FAILED"; fi
exit $fail
