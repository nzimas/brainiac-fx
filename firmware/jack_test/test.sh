#!/bin/sh
# The firmware on a pretend module: every case at once. Full reports in build/case*.txt
cd "$(dirname "$0")" && mkdir -p build
cc -O2 -Wall -Wno-unused-function sim.c -lm -o build/sim || exit 1
bad=0
for c in 0 1 2 3 5; do build/sim $c > build/case$c.txt 2>&1 & eval "p$c=$!"; done
build/sim 4 > build/case4.txt 2>&1 & p4=$!
for c in 0 1 2 3 5; do eval "wait \$p$c" || bad=1; echo "--- case $c"; grep -E "^(ok|FAIL|[0-9]+ fail|  [A-Z])" build/case$c.txt; done
sleep 3; kill $p4 2>/dev/null; wait $p4 2>/dev/null
echo "--- case 4: the ADCs out of step"
if grep -q ERR8 build/slow.txt; then echo "ok   stops with ERR8"; else echo "FAIL ERR8 not shown"; bad=1; fi
exit $bad
