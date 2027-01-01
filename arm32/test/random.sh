#!/bin/bash
# random.sh FIRST COUNT: random programs (jsrandom.js) in the interpreter, the Baseline compiler and the DFG, eagerly; any
# line that differs from the interpreter's is a fault. NAME= and JSC= choose the build as for jsc.sh; PER= programs per run.
# Ends with 0 if all programs ran and nothing differed, else with 1.
[ $# = 2 ] || { sed -n '2,4s/^# //p' "$0"; exit 2; }
. "$(dirname "$0")/env.sh"; f=$1; c=$2; p=${PER:-20}; o=$WORK/log/random-${NAME:-$CPU}.txt; t=$WORK/tmp/rnd-$$; bad=0; n=0
EAGER="--useConcurrentJIT=0 --thresholdForJITAfterWarmUp=10 --thresholdForJITSoon=10 --thresholdForOptimizeAfterWarmUp=20 --thresholdForOptimizeAfterLongWarmUp=20 --thresholdForOptimizeSoon=20"
run() { timeout ${T:-900} nice -n 15 "$H/jsc.sh" "${@:2}" "$H/jsrandom.js" -- $s $k > "$t-$1" 2>&1; r=$?; [ $r = 0 ] || echo "exit $r" >> "$t-$1"; }
fault() { bad=$((bad+1)); echo "from $s, $*" | tee -a "$o"; }
for ((s=f; s<f+c; s+=p)); do
 k=$((f+c-s < p ? f+c-s : p)) # the last run has fewer
 run 0 --useJIT=0 & run 1 & wait; run 2 $EAGER & run 3 --useDFGJIT=0 & wait
 for m in 1 2 3; do d=$(diff "$t-0" "$t-$m" | grep "^[<>]" | head -5); [ -z "$d" ] || fault "mode $m differs: $d"; done
 r=$(grep -cE '^[0-9]+ [0-9a-f]+$' "$t-0"); n=$((n+r))
 [ $((r + $(grep -c 'does not compile' "$t-0"))) = $k ] || fault "only $r of $k ran in the interpreter: $(tail -1 "$t-0")"
done
rm -f "$t"-*; echo "$(date +%H:%M) programs $f to $((f+c-1)): $n ran, 3 ways each against the interpreter, $bad faults" | tee -a "$o"
[ $bad = 0 ]
