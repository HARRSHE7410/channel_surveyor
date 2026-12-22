#!/bin/bash
# runs the comparison at three busy thresholds and merges the tables into ../results/summary_all.md
cd "$(dirname "$0")"
out=../results/summary_all.md; mkdir -p ../results; : > $out
for t in 20 30 45; do
  python3 analyze.py "../data/*_run[0-9].csv" --out ../results_t$t --history 5 --future 15 --step 3 --threshold $t > /dev/null
  { echo "### Busy threshold = $t (ED level)"; echo; cat ../results_t$t/summary.md; echo; } >> $out
done
cp ../results_t30/fig_methods.png ../results/fig_methods_t30.png 2>/dev/null
echo "wrote $out"; cat $out
