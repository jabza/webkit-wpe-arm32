#!/usr/bin/env python3
"""speed.py NAME JSC-COMMAND [WHAT ...]: counted ARM instructions, in millions and less those of an empty program, of bench.js's
pieces and of SunSpider, V8's suite and JetStream 2 (Octane among it) out of WebKit's PerformanceTests: all threads, and the main thread
alone. Into $WORK/log/speed-NAME.txt; what is there isn't run again, so take a new NAME after a change. Counted by nocloop/insn.so, which
nocloop/build.sh makes, so a busy PC hardly matters. Ends with 1 if anything failed, with 2 if it could not count.
speed.py --compare NAME OTHER: the two side by side. PerformanceTests is left out here: arm32/fetch.sh PerformanceTests/JetStream2
PerformanceTests/SunSpider brings it into $WORK/more. PERF= another one; OPT= options for jsc."""
import glob, os, re, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__)); W = os.path.abspath(os.environ.get('WORK', H + '/../work'))
P = os.environ.get('PERF') or W + '/more/PerformanceTests'

def pieces():
    yield 'start', H, ['bench.js', '--', 'empty']
    for n in re.findall(r'^    (\w+)\(\) \{', open(H + '/bench.js').read(), re.M):
        if n != 'empty': yield 'bench ' + n, H, ['bench.js', '--', n]
    if not os.path.isdir(P + '/JetStream2'): print('only bench.js, as ' + P + ' is missing: arm32/fetch.sh PerformanceTests/JetStream2 PerformanceTests/SunSpider'); return
    for s, d in (('sunspider', '/SunSpider/tests/sunspider-1.0.2'), ('v8', '/SunSpider/tests/v8-v6')):
        for f in sorted(glob.glob(P + d + '/*.js')): yield s + ' ' + os.path.basename(f)[:-3].replace('v8-', ''), P + d, [f]
    for l in JET.strip().splitlines(): # JetStream 2 has Octane, what was in Kraken (SeaMonster), ARES-6 and RexBench
        n, times, d, files = l.split(None, 3); q = P + '/JetStream2/' + d
        yield 'jet ' + n, q, [H + '/jet-pre.js', *(f + '.js' for f in files.split()), H + '/jet-post.js', '--', times]
    for n in 'HashSet tsf quicksort gcc-loops richards'.split(): yield 'wasm ' + n, P + '/JetStream2/wasm', [H + '/jet-wasm.js', '--', n]

JET = '''
box2d 5 Octane box2d
crypto 8 Octane crypto
deltablue 8 Octane deltablue
earley-boyer 5 Octane earley-boyer
gbemu 2 Octane gbemu-part1 gbemu-part2
mandreel 1 Octane mandreel
navier-stokes 8 Octane navier-stokes
pdfjs 2 Octane pdfjs
raytrace 8 Octane raytrace
regexp 2 Octane regexp
richards 8 Octane richards
splay 5 Octane splay
typescript 1 Octane typescript-compiler typescript-input typescript
zlib 1 Octane zlib-data zlib
ai-astar 3 SeaMonster ai-astar
gaussian-blur 3 SeaMonster gaussian-blur
crypto-aes 3 SeaMonster sjlc stanford-crypto-aes
crypto-pbkdf2 3 SeaMonster sjlc stanford-crypto-pbkdf2
crypto-sha256 3 SeaMonster sjlc stanford-crypto-sha256
json-stringify 2 SeaMonster inspector-json-payload json-stringify-inspector
json-parse 2 SeaMonster inspector-json-payload json-parse-inspector
hash-map 2 simple hash-map
float-mm 1 simple float-mm.c
cdjs 2 cdjs constants util red_black_tree call_sign vector_2d vector_3d motion reduce_collision_set simulator collision collision_detector benchmark
air 2 ARES-6/Air symbols tmp_base arg basic_block code frequented_block inst opcode reg stack_slot tmp util custom liveness insertion_set allocate_stack payload-gbemu-executeIteration payload-imaging-gaussian-blur-gaussianBlur payload-airjs-ACLj8C payload-typescript-scanIdentifier benchmark
basic 2 ARES-6/Basic ast basic caseless_map lexer number parser random state util benchmark
ml 1 ARES-6/ml index benchmark
flight-planner 1 RexBench/FlightPlanner airways waypoints flight_planner expectations benchmark
unipoker 1 RexBench/UniPoker poker expected benchmark
offline-assembler 1 RexBench/OfflineAssembler registers instructions ast parser file LowLevelInterpreter LowLevelInterpreter32_64 LowLevelInterpreter64 InitBytecodes expected benchmark
'''

def read(name):
    f = f'{W}/log/speed-{name}.txt'
    return {l[0]: (float(l[1]), float(l[2])) for l in (l.rstrip('\n').split('\t') for l in open(f))} if os.path.exists(f) else {}

def count(jsc, name, d, args):
    c = f'{W}/tmp/in-{name}'
    if os.path.exists(c): os.unlink(c)
    e = {**os.environ, 'QEMU_MORE': f'-plugin {plug},to={c}', 'P': f'-plugin {plug},to={c}'}
    try: r = subprocess.run([*jsc, *os.environ.get('OPT', '').split(), *args], cwd=d, env=e, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=3600); bad = r.returncode and f'exit {r.returncode}: ' + r.stdout[-300:].decode(errors='replace')
    except subprocess.TimeoutExpired: bad = 'no end after an hour'
    if not bad and not os.path.exists(c): bad = 'nothing was counted: does ' + jsc[0] + ' hand QEMU_MORE to QEMU?'
    if bad: print(args[0] if len(args) == 1 else args[1], bad); return None
    a = open(c).read().split(); return int(a[0]) / 1e6, int(a[1]) / 1e6

plug = os.path.abspath(os.environ.get('COUNT') or H + '/nocloop/insn.so')
def main():
    if len(sys.argv) < 3: print(__doc__); sys.exit(2)
    if sys.argv[1] == '--compare':
        a, b = read(sys.argv[2]), read(sys.argv[3]); t = [1, 1, 0]
        for k in a:
            if k not in b or not (b[k][0] > 0 and a[k][0] > 0 and b[k][1] > 0 and a[k][1] > 0): continue
            r = [a[k][i] / b[k][i] for i in (0, 1)]; print(f'{k:36} {a[k][0]:9.1f} {b[k][0]:9.1f} {r[0]:6.2f}   main {a[k][1]:9.1f} {b[k][1]:9.1f} {r[1]:6.2f}')
            if k != 'start': t = [t[0] * r[0], t[1] * r[1], t[2] + 1]
        print(f'all together (geometric mean of {t[2]}): {t[0] ** (1 / t[2]):.3f}, main thread {t[1] ** (1 / t[2]):.3f}'); return
    name, jsc, what = sys.argv[1], sys.argv[2].split(), sys.argv[3:]; had = read(name); z = had.get('start', (0, 0)); new = failed = 0
    if '/' in jsc[0]: jsc[0] = os.path.abspath(jsc[0]) # the pieces run in folders of their own
    if not os.path.exists(plug): print(plug + ' is missing: arm32/test/nocloop/build.sh makes it'); sys.exit(2)
    for f in ('log', 'tmp'): os.makedirs(W + '/' + f, exist_ok=True)
    with open(f'{W}/log/speed-{name}.txt', 'a') as L:
        for k, d, args in pieces():
            if k in had or what and k != 'start' and not any(re.search(x, k) for x in what): continue
            n = count(jsc, name, d, args); new += 1; failed += not n
            if k == 'start':
                if not n: print("can't count: an empty program doesn't run"); sys.exit(2)
                z = n
            else: n = (n[0] - z[0], n[1] - z[1]) if n else (0, 0) # 0: it failed
            L.write(f'{k}\t{n[0]:.2f}\t{n[1]:.2f}\n'); L.flush()
    print(f'{name}: {new} counted, {failed} failed, {len(had)} were there already'); sys.exit(1 if failed else 0)
main()
