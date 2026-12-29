#!/bin/sh
# Everything that can be checked without a module, side by side. Full reports in build/*.txt
cd "$(dirname "$0")" && mkdir -p build
W="-std=c++20 -Wall -Wextra -Wno-unused-function"; S="-O1 -g -fsanitize=address,undefined"
c++ $W $S sim.cpp -o build/sim & a=$!
c++ $W $S test_fx.cpp -o build/fx_checked & b=$!
c++ $W -O2 test_fx.cpp -o build/fx_fast & c=$!
c++ $W -O2 test_click.cpp -o build/click & d=$!
for p in $a $b $c $d; do wait $p || exit 1; done
bad=0; jobs=""
run() { n=$1; shift; "$@" > "build/$n.txt" 2>&1 & jobs="$jobs $n:$!"; }
run chip build/sim 1 regs
for s in 1 2 3 4; do run "sim$s" build/sim $s; done
run checked build/fx_checked 12
run recipes build/fx_fast 150
run click build/click
for j in $jobs; do
  if wait "${j#*:}"; then r=ok; else r=FAIL; bad=1; fi
  echo "$r ${j%%:*}: $(tail -1 "build/${j%%:*}.txt")"; grep FAIL "build/${j%%:*}.txt"
done
exit $bad
