#!/bin/bash
# Proves that JavaScript and WebAssembly run as compiled code, not in an interpreter and least of all in the C loop.
#
#   no-c-loop.sh file LIBRARY         what is built into a library or program, also a stripped one (looks at the file only)
#   no-c-loop.sh lib LIBRARY          the same, then runs loops in it with jscrun (RUN='qemu-arm ... -L ROOT' to run it elsewhere)
#   no-c-loop.sh jsc COMMAND ...      runs the loops in a jsc shell
#   no-c-loop.sh browser PID [LOG]    a running web process: is its executable memory filled? With LOG, the output of a browser
#                                     started with JSC_reportCompileTimes=1 JSC_dumpBBQDisassembly=1: did all compilers work?
#
# In QEMU instructions are counted, so a busy computer changes nothing: COUNT= the plugin made from nocloop/insn.c (default:
# nocloop/insn.so if it is there). Without it, on a real chip, the loops are timed.
# Ends with 0 if everything holds, 1 if anything fails, 2 if it could not be tested.
H=$(cd "$(dirname "$0")" && pwd)/nocloop; bad=0; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
COUNT=${COUNT-$([ -r "$H/insn.so" ] && echo "$H/insn.so")}
ok() { echo "ok    $*"; }; no() { echo "FAIL  $*"; bad=1; }
want() { local t=$1; shift; if "$@"; then ok "$t"; else no "$t"; fi; }
stop() { echo "CAN'T TEST: $*"; exit 2; }

file_() {
    [ -r "$1" ] || stop "no file $1"
    LC_ALL=C grep -aoE 'ArithIMul|CheckStructureOrEmpty|MultiPutByOffset|PhantomNewObject|BBQ|OMG|[Bb]aseline|WebAssembly to (JavaScript|WebAssembly)' "$1" | sort | uniq -c > "$T/s"
    n() { awk -v w="$1" '$2 ~ w {s += $1} END {print s + 0}' "$T/s"; }
    want "the optimising compiler (DFG) is built in: its node names are there ($(n '^(ArithIMul|CheckStructureOrEmpty|MultiPutByOffset|PhantomNewObject)$') found)" [ "$(n '^(ArithIMul|CheckStructureOrEmpty|MultiPutByOffset|PhantomNewObject)$')" -ge 4 ]
    want "the WebAssembly compiler (BBQ) is built in ($(n '^BBQ$') mentions, more than 25 wanted)" [ "$(n '^BBQ$')" -gt 25 ]
    # the interpreter's own entry in machine code; the C loop has none
    want "the interpreter is the one in machine code (entry found $(python3 "$H/asm.py" "$1") times)" [ "$(python3 "$H/asm.py" "$1")" -ge 1 ]
}
field() { python3 -c 'import json,sys
d=json.loads([l for l in open(sys.argv[1], errors="replace") if l.startswith("{")][-1]); print(d.get(sys.argv[2], "none"))' "$1" "$2" 2>/dev/null || echo none; }
less() { awk -v a="$1" -v f="$2" -v b="$3" 'BEGIN {exit !(a > 0 && b > 0 && a * f < b)}'; } # less A FACTOR B: A is there and A times FACTOR is under B
go() { # go PIECE TURNS [VAR=VALUE ...]: runs the piece with these engine options; output in $T/out and $T/err, counted instructions in $T/n
    printf 'const piece = "%s", turns = %s;\n' "$1" "$2" | cat - "$H/loops.js" > "$T/go.js"; shift 2; rm -f "$T/n"
    ( [ $# = 0 ] || export "$@"
      [ -z "$COUNT" ] || export QEMU_MORE="$QEMU_MORE -plugin $COUNT,to=$T/n" # jsc.sh takes this; a RUN that is QEMU itself gets it here
      case ${RUN%% *} in *qemu*) set -- ${RUN%% *} $QEMU_MORE ${RUN#* } ;; *) set -- $RUN ;; esac
      exec "$@" "${CMD[@]}" "$T/go.js" ) > "$T/out" 2> "$T/err"
}
turn() { # turn PIECE TURNS [VAR=VALUE ...]: what one turn costs, into cost, and what the piece works out, into is
    local p=$1 n=$2 a b; shift 2; cost=-1; is=none
    # compiled in the foreground: the function is ready when its warming up ends, however busy the computer is
    go "$p" "$n" JSC_useConcurrentJIT=0 "$@" || { tail -2 "$T/err"; return 1; }
    is=$(field "$T/out" is)
    if [ -s "$T/n" ]; then
        a=$(cut -d' ' -f1 "$T/n"); go "$p" $((n * 3)) JSC_useConcurrentJIT=0 "$@" && b=$(cut -d' ' -f1 "$T/n"); [ "$is" = none ] || cost=$(awk -v a="$a" -v b="$b" -v n="$n" 'BEGIN {printf "%.1f", (b - a) / 2 / n}'); unit=instructions
    else
        for i in 1 2 3 4 5; do go "$p" "$n" JSC_useConcurrentJIT=0 "$@"; field "$T/out" ns; done | sort -g > "$T/ns"; cost=$(head -1 "$T/ns"); unit=ns; [ "$cost" != none ] || cost=-1
    fi
}
loops() {
    local off off_is on
    turn plain 100000 JSC_useJIT=0 || stop "the loops don't run: $RUN ${CMD[*]}"; off=$cost; off_is=$is
    turn plain 100000; on=$cost; echo "      one turn of a plain loop: $on $unit, with the compilers off $off"
    want "a plain loop needs less than a quarter of what it needs without compilers" less "$on" 4 "$off"
    want "compiled and not, it works out the same ($is)" [ "$is" != none -a "$is" = "$off_is" ]
    turn wasm 100000; echo "      the same loop in WebAssembly: $cost $unit"
    want "WebAssembly is there and needs less than a quarter of JavaScript without compilers" less "$cost" 4 "$off"
    want "WebAssembly works out the same ($is)" [ "$is" = "$off_is" ]
    turn props 30000 JSC_useDFGJIT=0; on=$cost; turn props 30000 JSC_useDFGJIT=0 JSC_forceICFailure=1
    echo "      reading and writing properties, simple compiler only: $on $unit, with the property caches made to fail $cost"
    want "property caches work (less than half of what it needs with JSC_forceICFailure=1)" less "$on" 2 "$cost"
    # and with nothing set, as the browser runs: the compilers in the background have to come round, which takes time on a busy computer
    local died=
    for s in 1 5 20 60 180; do
        : > "$T/log"; for p in plain props wasm; do go $p -$s JSC_reportCompileTimes=1 JSC_dumpBBQDisassembly=1 || died="$died $p"; cat "$T/out" "$T/err" >> "$T/log"; done
        grep -aq 'using DFG' "$T/log" && grep -aq 'Generated BBQ' "$T/log" && break; [ "$bad" = 0 ] && [ -z "$died" ] || break
    done
    want "the loops run to their end with nothing set${died:+, but not:$died}" [ -z "$died" ]
    compiled "$T/log"
}
compiled() { # counts in the output of JSC_reportCompileTimes
    local b d w
    b=$(grep -ac 'using Baseline' "$1"); d=$(grep -ac 'using DFG' "$1"); w=$(grep -ac "Generated BBQ" "$1")
    echo "      functions compiled with nothing set: $b simple (Baseline), $d optimised (DFG), $w WebAssembly (BBQ)"
    want "the simple compiler worked" [ "$b" -ge 1 ]; want "the optimising compiler worked" [ "$d" -ge 1 ]
    [ "$2" = nowasm ] || want "the WebAssembly compiler worked" [ "$w" -ge 1 ]
}
browser_() {
    local s=/proc/$1/smaps kb
    [ -r "$s" ] || stop "can't read $s (no such process, or not allowed: run it as the browser's user or root)"
    # memory that is executable, private and belongs to no file: only a compiler fills that
    kb=$(awk '/^[0-9a-f]+-[0-9a-f]+ /{x = ($2 ~ /x/ && ($6 == "" || $6 ~ /^\[anon/ || $6 ~ /JSJITCode|memfd|deleted/)) } /^Rss:/{if (x) s += $2} END {print s + 0}' "$s")
    want "process $1 has filled $kb kB of executable memory of its own (64 kB wanted)" [ "$kb" -ge 64 ]
    [ -z "$2" ] || compiled "$2" nowasm
}
m=$1; shift
case $m in
    file) file_ "$1" ;;
    lib) file_ "$1"; CMD=("${JSCRUN:-$H/jscrun}" "${INSIDE:-$1}"); loops ;;
    jsc) RUN=; CMD=("$@"); loops ;;
    browser) browser_ "$@" ;;
    *) sed -n '2,15p' "$0"; exit 2 ;;
esac
[ $bad = 0 ] && echo "PASS: compiled code" || echo "FAILED: this build is not (all) compiled code"
exit $bad
