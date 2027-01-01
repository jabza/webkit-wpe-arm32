#!/bin/bash
# random.sh FIRST COUNT: random programs (jsrandom.js) in the interpreter, the Baseline compiler and the DFG, eagerly; any
# line that differs from the interpreter's is a fault. NAME= and JSC= choose the build as for jsc.sh; PER= programs per run.
. "$(dirname "$0")/env.sh"; f=$1; c=$2; p=${PER:-20}; o=$WORK/log/random-${NAME:-$CPU}.txt; bad=0; n=0
EAGER="--useConcurrentJIT=0 --thresholdForJITAfterWarmUp=10 --thresholdForJITSoon=10 --thresholdForOptimizeAfterWarmUp=20 --thresholdForOptimizeAfterLongWarmUp=20 --thresholdForOptimizeSoon=20"
run() { timeout ${T:-900} nice -n 15 $H/jsc.sh "${@:2}" $H/jsrandom.js -- $s $p > $WORK/tmp/rnd-$$-$1 2>&1; r=$?; [ $r = 0 ] || echo "exit $r" >> $WORK/tmp/rnd-$$-$1; }
for ((s=f; s<f+c; s+=p)); do
 run 0 --useJIT=0 & run 1 & wait; run 2 $EAGER & run 3 --useDFGJIT=0 & wait
 for m in 1 2 3; do d=$(diff $WORK/tmp/rnd-$$-0 $WORK/tmp/rnd-$$-$m | grep "^>" | head -5); [ -n "$d" ] && { bad=$((bad+1)); echo "from $s, mode $m differs: $d" | tee -a $o; }; done
 n=$((n + $(grep -vc "compile\|exit" $WORK/tmp/rnd-$$-0)))
done
rm -f $WORK/tmp/rnd-$$-*; echo "$(date +%H:%M) programs $f to $((f+c-1)): $n ran, 3 ways each against the interpreter, $bad runs with a difference" | tee -a $o
