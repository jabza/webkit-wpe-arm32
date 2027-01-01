#!/usr/bin/env python3
"""tests.py [--jsc CMD] [--name NAME] [--mode default,eager,nocjit] [--every N] [--match REGEX] [-j N] [--continue] DIR-OR-FILE ...
Runs tests of JSTests the way run-jsc-stress-tests does, but on a pretend ARM: options out of the //@ lines, one line
per test and mode into $WORK/log/t-NAME.txt (ok, FAIL, TIMEOUT), the end of what failed into log/t-NAME.err.
NAME is the chip and what is tested unless you give one, such as cortex-a7-stress. Every start begins anew; --continue goes on where
the same command was stopped, for which the engine has to be the same. --match simd wasm/stress always runs fresh.
It requires working Wasm SIMD and, unless sampling, at least 50 distinct passing stress files per mode.
Ends with 0 if nothing failed but what known-failures.txt lists, with 1 if something else did, with 2 for missing coverage or a failed probe.
Paths are those of JSTests (wasm: all of its folders); mozilla/..., LayoutTests/js/script-tests and LayoutTests/fast/regex/script-tests work too."""
import argparse, concurrent.futures as cf, os, re, subprocess, sys, time, signal
H = os.path.dirname(os.path.abspath(__file__)); B = os.path.abspath(os.environ.get('WORK', H + '/../work'))
S = os.path.abspath(os.environ.get('WEBKIT_SRC', H + '/../..')); T = S + '/JSTests'
L = next((d for d in (S, B + '/more') if os.path.isdir(d + '/LayoutTests')), S) # left out here: arm32/fetch.sh brings it
for f in ('log', 'tmp'): os.makedirs(B + '/' + f, exist_ok=True)
BASE = ['--validateOptions=true', '--useFunctionDotArguments=true', '--validateExceptionChecks=true', '--useDollarVM=true', '--maxPerThreadStackUsage=1572864']
MODES = {
    'default': [],
    'nocjit': ['--useConcurrentJIT=false', '--thresholdForJITAfterWarmUp=100', '--scribbleFreeCells=true'],
    'eager': ['--thresholdForJITAfterWarmUp=10', '--thresholdForJITSoon=10', '--thresholdForOptimizeAfterWarmUp=20', '--thresholdForOptimizeAfterLongWarmUp=20',
              '--thresholdForOptimizeSoon=20', '--maximumEvalCacheableSourceLength=150000', '--useEagerCodeBlockJettisonTiming=true', '--repatchBufferingCountdown=0',
              '--useConcurrentJIT=false'],
    'baseline': ['--useDFGJIT=false', '--thresholdForJITAfterWarmUp=10', '--thresholdForJITSoon=10'],
    'llint': ['--useJIT=false'],
}
ap = argparse.ArgumentParser(); a = ap.add_argument
a('--jsc', default=H + '/jsc.sh'); a('--name', default=''); a('--mode', default='default,eager'); a('--every', type=int, default=1); a('--offset', type=int, default=0)
a('--match', default=''); a('-j', type=int, default=2); a('--timeout', type=int, default=240); a('--extra', default=''); a('--list', default=''); a('--repeat', type=int, default=1); a('--continue', dest='go_on', action='store_true'); a('what', nargs='*')
o = ap.parse_args()
o.name = o.name or '-'.join([os.environ.get('CPU', 'cortex-a7')] + [re.sub(r'\W+', '-', os.path.splitext(w)[0]) for w in o.what or [os.path.basename(o.list)]])[:120]

# 58 of 70 matching stress files are eligible at 4ce38b05. Leave room for directive changes.
MIN_SIMD_STRESS = 50

# These need v128 but omit the usual //@ skip if !$isSIMDPlatform.
SIMD_ONLY = {
    'wasm/extended-const/extended-const.js', 'wasm/gc/struct-new-default-v128.js',
    'wasm/ipint-tests/ipint-test-simd-i32-params.js', 'wasm/ipint-tests/ipint-test-simd-memory.js',
    'wasm/ipint-tests/ipint-test-simd-multi-byte-leb.js', 'wasm/ipint-tests/ipint-test-simd.js',
    'wasm/stress/inline-wasm-simd-into-non-simd.js', 'wasm/stress/ipint-multimem-oob.js', 'wasm/stress/simd-multimemory.js',
}

# f(i32 x) = i32x4.extract_lane 3 (i32x4.add (i32x4.splat x) (i32x4.splat x))
SIMD_PROBE = """
const bytes = new Uint8Array([
    0,97,115,109,1,0,0,0, 1,6,1,96,1,127,1,127, 3,2,1,0, 7,5,1,1,102,0,0,
    10,18,1,16,0, 32,0,253,17, 32,0,253,17, 253,174,1, 253,27,3,11
]);
print(WebAssembly.validate(bytes) ? new WebAssembly.Instance(new WebAssembly.Module(bytes)).exports.f(37) : 'off');
"""

def jsc(mode):
    return [o.jsc] + BASE + MODES[mode] + o.extra.split()

def probe(args, script):
    try:
        p = subprocess.run(args + ['-e', script], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=o.timeout)
        out = p.stdout.decode(errors='replace').strip()
        return out if not p.returncode else f'exit {p.returncode}: {out[-300:]}'
    except (OSError, subprocess.TimeoutExpired) as e: return str(e)

def holds(c, simd):
    """is the condition of a //@ line true here: a 32-bit ARM with the compilers, without FTL and much memory?"""
    for k, v in {'$jitTests': 'True', '$memoryLimited': 'True', '$addressBits': '32', '$isFTLPlatform': 'False', '$isSIMDPlatform': str(simd), '$isWasmPlatform': 'True', '$isOMGPlatform': 'False', '$useCompressedHeap': 'False',
                 '$architecture': "'arm'", '$hostOS': "'linux'", '$buildType': "'release'", '$model': "'none'"}.items(): c = c.replace(k, v)
    c = re.sub(r'!(?!=)', ' not ', c.replace('||', ' or ').replace('&&', ' and ')); c = re.sub(r'\[([^\]]*)\]\.include\?\((.*?)\)', r'(\2 in [\1])', c)
    try: return bool(eval(c, {}))
    except Exception: return 'arm' in c

def directives(text, simd):
    """(run it?, options) of the //@ lines at the top"""
    opts = []; skip = False
    for l in text.splitlines()[:40]:
        if not l.startswith('//@'): continue
        l = re.sub(r'\s#.*$', '', l[3:]).strip(); m = re.match(r'(.*?)\s*\b(if|unless)\s+(?!.*\bthen\b)(.*)$', l)
        if m:
            if holds(m.group(3), simd) != (m.group(2) == 'if'): continue
            l = m.group(1).strip()
        if re.match(r'skip\b|memoryHog!', l) or 'isFTLEnabled' in l or 'watchdog' in l: skip = True # memoryHog!: as WebKit does where memory is small
        opts += re.findall(r'"([^"]+)"', l) if l.startswith('requireOptions') else re.findall(r'"(--[^"]+)"', l)
    if re.search(r'^//@.*\*NO_CJIT_OPTIONS', text, re.M): opts += MODES['nocjit']
    if re.search(r'^//@.*runShadowChicken', text, re.M): opts += ['--useDFGJIT=false', '--alwaysUseShadowChicken=true']
    for opt in opts:
        if re.fullmatch(r'--useWasmRelaxedSIMD=(1|true|yes)', opt, re.I): skip = True
        if not simd and re.fullmatch(r'--useWasmSIMD=(1|true|yes)', opt, re.I): skip = True
    return not skip, [x for x in opts if not re.search(r'FTL|OMG|timeoutMultiplier|exception-ok', x)]

def cmd(path, mode, simd):
    """(folder, command, what is right: an exit code of 0, a crash, no "failed!" in what it prints, or this text)"""
    if not simd and (path.startswith(T + '/wasm/simd-spec-tests/') or os.path.relpath(path, T) in SIMD_ONLY): return None
    text = open(path, errors='replace').read(); go, opts = directives(text, simd); top = '\n'.join(l for l in text.splitlines()[:40] if l.startswith('//@'))
    if not go or mode == 'eager' and re.search(r'defaultNoEagerRun|runFTLNoCJIT|runNoJIT|runShadowChicken', top): return None
    args = jsc(mode) + opts; d = os.path.dirname(path); name = os.path.basename(path)
    if '/LayoutTests/' in path:
        e = d + '/../' + re.sub(r'\.js$', '-expected.txt', name)
        return d, args + [L + '/LayoutTests/resources/standalone-pre.js', name, L + '/LayoutTests/resources/standalone-post.js'], open(e, errors='replace').read() if os.path.exists(e) else 'nothing to compare with'
    if '/mozilla/' in path:
        rel = os.path.relpath(path, T + '/mozilla'); m = mozilla().get(rel)
        if not m: return None
        return d, args + [f for f in ('../shell.js', 'shell.js') if '"' + f + '"' in m[1]] + [name], m[0]
    if '/wasm/' in path:
        k = os.path.basename(d)
        if k == 'v8' or '/v8/' in path: # the test and its resources side by side, as run-jsc-stress-tests puts them
            d = B + '/tmp/v8'; os.makedirs(d, exist_ok=True)
            for f in [path] + [T + '/wasm/v8/resources/' + r for r in os.listdir(T + '/wasm/v8/resources')]:
                try: os.symlink(f, d + '/' + os.path.basename(f))
                except FileExistsError: pass
            args += ['mjsunit.js']
        elif k.endswith('spec-tests'):
            args += {'tail-call-spec-tests': ['--useWasmTailCalls=true'], 'multi-memory-spec-tests': ['--useWasmMultiMemory=true']}.get(k, []) + ['../' + {'function-references-spec-tests': 'funcref-', 'gc-spec-tests': 'gc-',
                'threads-spec-tests': 'threads-', 'tail-call-spec-tests': 'tail-call-', 'multi-memory-spec-tests': 'multi-memory-'}.get(k, '') + 'spec-harness.js']
        elif k == 'wast-tests': return d, args + ['harness.js', '--', name], 'exit'
        elif k == 'lowExecutableMemory': args += ['--useConcurrentGC=0', '--useConcurrentJIT=0', '--jitMemoryReservationSize=80000', '--useBaselineJIT=0', '--useDFGJIT=0', '-m']
        else: args += ['-m']
    return d, args + [name], 'crash' if 'mustCrash!' in top else 'exit'

def mozilla(M={}):
    if not M:
        for p, k, rest in re.findall(r'^- path: (\S+)\n  cmd: defaultRunMozillaTest :(\w+), *(.*)$', open(T + '/mozilla/mozilla-tests.yaml').read(), re.M): M[p] = {'normal': 'says', 'negative': '3', 'fail': 'fails'}.get(k), rest
    return {p: v for p, v in M.items() if v[0]}

def right(want, code, out):
    bad = 'failed!' in out.lower()
    return {'exit': code == 0, 'crash': code not in (0, 'TIMEOUT'), 'says': code == 0 and not bad, '3': code == 3 and not bad, 'fails': code != 'TIMEOUT' and (code != 0 or bad)}.get(want, code == 0 and out.replace('\r', '') == want.replace('\r', ''))

def run(job, simd):
    path, mode = job; c = cmd(path, mode, simd)
    if c is None: return None
    d, args, want = c; t = time.time(); text = open(path, errors='replace').read(6000); e = dict(re.findall(r'"(GIGACAGE_ENABLED)=(\w+)"', text))
    p = subprocess.Popen(args, cwd=d, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, start_new_session=True, env={**os.environ, 'TZ': 'America/Los_Angeles', 'TMPDIR': B + '/tmp', **e})
    try: out, _ = p.communicate(timeout=o.timeout); r = p.returncode
    except subprocess.TimeoutExpired:
        os.killpg(p.pid, signal.SIGKILL); out, _ = p.communicate(); r = 'TIMEOUT'
    out = out.decode(errors='replace'); return path, mode, r, time.time() - t, out, args, right(want, r, out)

def targets():
    if o.list: return [T + '/' + l.split()[0] for l in open(o.list) if l.strip()]
    return [os.path.normpath(os.path.join(L if w.startswith('LayoutTests/') else T, w)) for w in o.what]

def jobs(paths, simd):
    if o.list: files = paths
    else:
        files = []
        for w in paths:
            if w == T + '/mozilla': files += sorted(w + '/' + f for f in mozilla())
            elif w == T + '/wasm': # all of it but the harnesses
                for d, _, names in sorted(os.walk(w)):
                    if d == w or re.search(r'harness|resources|debugger|/wpt|/modules/', d[len(w):]): continue
                    if not simd and d == w + '/simd-spec-tests': continue
                    files += sorted(d + '/' + f for f in names if f.endswith('.wasm' if d.endswith('wast-tests') else ('.js', '.mjs')))
            elif os.path.isdir(w): files += sorted(os.path.join(w, f) for f in os.listdir(w) if f.endswith(('.js', '.mjs')) and not f.startswith('_'))
            else: files.append(w)
        files = [f for f in files if re.search(o.match, '/' + os.path.relpath(f, T))][o.offset::o.every]
    return [(f, m) for f in files for m in o.mode.split(',')] * o.repeat

def known():
    """what known-failures.txt lists: a test, and a mode if it only fails in that one"""
    lines = (l.split('#')[0].split() for l in open(H + '/known-failures.txt')); return {(w[0], m) for w in lines if w for m in w[1:] or MODES}

def simd_modes(targeted):
    """Probe before test directives can force SIMD on, even on a resumed run."""
    enabled = set()
    requested = os.environ.get('JSC_useWasmSIMD', '')
    for arg in o.extra.split():
        if arg.startswith('--useWasmSIMD='): requested = arg.split('=', 1)[1]
    for mode in o.mode.split(','):
        r = probe(jsc(mode), SIMD_PROBE)
        if r == '74': enabled.add(mode)
        elif r != 'off':
            print(f"can't test: Wasm SIMD probe ({mode}) expected 74, got {r[-300:]!r}")
            return None
        print(f"Wasm SIMD ({mode}): {'on' if mode in enabled else 'off'}", flush=True)
        if mode not in enabled and (targeted or requested.lower() in ('1', 'true', 'yes')):
            print("can't test: Wasm SIMD required but disabled")
            return None
        if mode in enabled and requested.lower() in ('0', 'false', 'no'):
            print("can't test: Wasm SIMD still enabled after requesting it off")
            return None
    return enabled

def main():
    paths = targets()
    wasm = any(w == T + '/wasm' or w.startswith(T + '/wasm/') for w in paths)
    targeted = wasm and not o.list and o.match == 'simd'
    full = targeted and o.every == 1 and not o.offset and any(w in (T + '/wasm', T + '/wasm/stress') for w in paths)
    r = probe([o.jsc], 'print(6 * 7)')
    if r != '42': print(f"can't test: {o.jsc} doesn't run: {r[-300:] or 'is it built?'}"); return 2
    enabled = simd_modes(targeted) if wasm else set()
    if enabled is None: return 2
    J = jobs(paths, bool(enabled)); t0 = time.time(); log = f'{B}/log/t-{o.name}'; n = {'ok': 0, 'FAIL': 0, 'TIMEOUT': 0, 'left': 0}; had = set(); failed = set()
    passed = {m: set() for m in enabled} if full else {}
    gone = [f for f, _ in J if not os.path.exists(f)]
    if gone or not J: print("can't test: no such tests", *gone[:1]); return 2
    if targeted and o.go_on: print('Ignoring --continue for --match simd to check fresh results')
    if not o.go_on or targeted:
        for f in ('.txt', '.err'): open(log + f, 'w').close()
    elif os.path.exists(log + '.txt'):
        for l in open(log + '.txt'):
            w = l.split()
            if w and w[0] in n:
                n[w[0]] += 1; had.add((w[1], w[2]))
                if w[0] in ('FAIL', 'TIMEOUT'): failed.add((w[1], w[2]))
    with open(log + '.txt', 'a') as out_, open(log + '.err', 'a') as err, cf.ThreadPoolExecutor(o.j) as X:
        for (path, mode), r in zip(J, X.map(lambda j: 'had' if (os.path.relpath(j[0], T), j[1]) in had else run(j, j[1] in enabled), J)):
            f = os.path.relpath(path, T)
            if r == 'had': continue
            if r is None: n['left'] += 1; out_.write(f'left {f} {mode}\n'); out_.flush(); continue
            path, mode, code, sec, out, args, ok = r; w = 'ok' if ok else 'TIMEOUT' if code == 'TIMEOUT' else 'FAIL'; n[w] += 1
            out_.write(f'{w} {f} {mode} {code} {sec:.1f}\n'); out_.flush()
            if full and ok and f.startswith('wasm/stress/') and 'simd' in os.path.basename(f): passed[mode].add(f)
            if not ok: failed.add((f, mode)); err.write(f"=== {f} {mode} {code}\n{' '.join(args)}\n{out[-1500:]}\n"); err.flush()
        new = sorted(failed - known())
        s = f"{n['ok']} ok, {n['FAIL'] + n['TIMEOUT']} failed, {len(new)} of them new, {n['left']} left out, {time.time()-t0:.0f} s"; out_.write(f'# {s}\n')
    for f, mode in new: print('FAIL', f, mode)
    print(f'{o.name}: {s}')
    for mode, files in passed.items():
        if len(files) < MIN_SIMD_STRESS:
            print(f'Insufficient Wasm SIMD coverage ({mode}): {len(files)} distinct stress files passed, need {MIN_SIMD_STRESS}')
            return 1 if new else 2
    return 1 if new else 0 if n['ok'] + n['FAIL'] + n['TIMEOUT'] else 2

if __name__ == '__main__': sys.exit(main())
