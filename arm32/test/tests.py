#!/usr/bin/env python3
"""tests.py [--jsc CMD] [--name NAME] [--mode default,eager,nocjit] [--every N] [--match REGEX] [-j N] [--continue] DIR-OR-FILE ...
Runs tests of JSTests the way run-jsc-stress-tests does, but on a pretend ARM: options out of the //@ lines, one line
per test and mode into $WORK/log/t-NAME.txt (ok, FAIL, TIMEOUT), the end of what failed into log/t-NAME.err.
NAME is the chip and what is tested unless you give one, such as cortex-a7-stress. Every start begins anew; --continue goes on where
the same command was stopped, for which the engine has to be the same.
Ends with 0 if nothing failed but what known-failures.txt lists, with 1 if something else did, with 2 if nothing could be tested.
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

def holds(c):
    """is the condition of a //@ line true here: a 32-bit ARM with the compilers, without FTL, SIMD and much memory?"""
    for k, v in {'$jitTests': 'True', '$memoryLimited': 'True', '$addressBits': '32', '$isFTLPlatform': 'False', '$isSIMDPlatform': 'False', '$isWasmPlatform': 'True', '$isOMGPlatform': 'False', '$useCompressedHeap': 'False',
                 '$architecture': "'arm'", '$hostOS': "'linux'", '$buildType': "'release'", '$model': "'none'"}.items(): c = c.replace(k, v)
    c = re.sub(r'!(?!=)', ' not ', c.replace('||', ' or ').replace('&&', ' and ')); c = re.sub(r'\[([^\]]*)\]\.include\?\((.*?)\)', r'(\2 in [\1])', c)
    try: return bool(eval(c, {}))
    except Exception: return 'arm' in c

def directives(text):
    """(run it?, options) of the //@ lines at the top"""
    opts = []; skip = False
    for l in text.splitlines()[:40]:
        if not l.startswith('//@'): continue
        l = re.sub(r'\s#.*$', '', l[3:]).strip(); m = re.match(r'(.*?)\s*\b(if|unless)\s+(?!.*\bthen\b)(.*)$', l)
        if m:
            if holds(m.group(3)) != (m.group(2) == 'if'): continue
            l = m.group(1).strip()
        if re.match(r'skip\b|memoryHog!', l) or 'isFTLEnabled' in l or 'watchdog' in l: skip = True # memoryHog!: as WebKit does where memory is small
        opts += re.findall(r'"([^"]+)"', l) if l.startswith('requireOptions') else re.findall(r'"(--[^"]+)"', l)
    if re.search(r'^//@.*\*NO_CJIT_OPTIONS', text, re.M): opts += MODES['nocjit']
    if re.search(r'^//@.*runShadowChicken', text, re.M): opts += ['--useDFGJIT=false', '--alwaysUseShadowChicken=true']
    return not skip, [x for x in opts if not re.search(r'FTL|OMG|timeoutMultiplier|exception-ok', x)]

def cmd(path, mode):
    """(folder, command, what is right: an exit code of 0, a crash, no "failed!" in what it prints, or this text)"""
    text = open(path, errors='replace').read(); go, opts = directives(text); top = '\n'.join(l for l in text.splitlines()[:40] if l.startswith('//@'))
    if not go or mode == 'eager' and re.search(r'defaultNoEagerRun|runFTLNoCJIT|runNoJIT|runShadowChicken', top): return None
    args = [o.jsc] + BASE + MODES[mode] + (o.extra.split() if o.extra else []) + opts; d = os.path.dirname(path); name = os.path.basename(path)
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

def run(job):
    path, mode = job; c = cmd(path, mode)
    if c is None: return None
    d, args, want = c; t = time.time(); text = open(path, errors='replace').read(6000); e = dict(re.findall(r'"(GIGACAGE_ENABLED)=(\w+)"', text))
    p = subprocess.Popen(args, cwd=d, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, start_new_session=True, env={**os.environ, 'TZ': 'America/Los_Angeles', 'TMPDIR': B + '/tmp', **e})
    try: out, _ = p.communicate(timeout=o.timeout); r = p.returncode
    except subprocess.TimeoutExpired:
        os.killpg(p.pid, signal.SIGKILL); out, _ = p.communicate(); r = 'TIMEOUT'
    out = out.decode(errors='replace'); return path, mode, r, time.time() - t, out, args, right(want, r, out)

def jobs():
    if o.list: files = [T + '/' + l.split()[0] for l in open(o.list) if l.strip()]
    else:
        files = []
        for w in o.what:
            w = w if os.path.isabs(w) else (L if w.startswith('LayoutTests/') else T) + '/' + w
            if w == T + '/mozilla': files += sorted(w + '/' + f for f in mozilla())
            elif w == T + '/wasm': # all of it but SIMD, which 32-bit hasn't, and the harnesses
                for d, _, names in sorted(os.walk(w)):
                    if d == w or re.search(r'harness|resources|debugger|/wpt|simd-spec|/modules/', d): continue
                    files += sorted(d + '/' + f for f in names if f.endswith('.wasm' if d.endswith('wast-tests') else ('.js', '.mjs')))
            elif os.path.isdir(w): files += sorted(os.path.join(w, f) for f in os.listdir(w) if f.endswith(('.js', '.mjs')) and not f.startswith('_'))
            else: files.append(w)
        files = [f for f in files if re.search(o.match, f)][o.offset::o.every]
    return [(f, m) for f in files for m in o.mode.split(',')] * o.repeat

def known():
    """what known-failures.txt lists: a test, and a mode if it only fails in that one"""
    lines = (l.split('#')[0].split() for l in open(H + '/known-failures.txt')); return {(w[0], m) for w in lines if w for m in w[1:] or MODES}

def main():
    J = jobs(); t0 = time.time(); log = f'{B}/log/t-{o.name}'; n = {'ok': 0, 'FAIL': 0, 'TIMEOUT': 0, 'left': 0}; had = set(); failed = set()
    try: r = subprocess.run([o.jsc, '-e', 'print(6 * 7)'], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=o.timeout).stdout.decode(errors='replace')
    except (OSError, subprocess.TimeoutExpired) as e: r = str(e)
    gone = [f for f, _ in J if not os.path.exists(f)]
    if r.strip() != '42': print(f"can't test: {o.jsc} doesn't run: {r.strip()[-300:] or 'is it built?'}"); return 2
    if gone or not J: print("can't test: no such tests", *gone[:1]); return 2
    if not o.go_on:
        for f in ('.txt', '.err'): open(log + f, 'w').close()
    elif os.path.exists(log + '.txt'):
        for l in open(log + '.txt'):
            w = l.split()
            if w and w[0] in n:
                n[w[0]] += 1; had.add((w[1], w[2]))
                if w[0] in ('FAIL', 'TIMEOUT'): failed.add((w[1], w[2]))
    with open(log + '.txt', 'a') as out_, open(log + '.err', 'a') as err, cf.ThreadPoolExecutor(o.j) as X:
        for (path, mode), r in zip(J, X.map(lambda j: 'had' if (os.path.relpath(j[0], T), j[1]) in had else run(j), J)):
            f = os.path.relpath(path, T)
            if r == 'had': continue
            if r is None: n['left'] += 1; out_.write(f'left {f} {mode}\n'); out_.flush(); continue
            path, mode, code, sec, out, args, ok = r; w = 'ok' if ok else 'TIMEOUT' if code == 'TIMEOUT' else 'FAIL'; n[w] += 1
            out_.write(f'{w} {f} {mode} {code} {sec:.1f}\n'); out_.flush()
            if not ok: failed.add((f, mode)); err.write(f"=== {f} {mode} {code}\n{' '.join(args)}\n{out[-1500:]}\n"); err.flush()
        new = sorted(failed - known())
        s = f"{n['ok']} ok, {n['FAIL'] + n['TIMEOUT']} failed, {len(new)} of them new, {n['left']} left out, {time.time()-t0:.0f} s"; out_.write(f'# {s}\n')
    for f, mode in new: print('FAIL', f, mode)
    print(f'{o.name}: {s}'); return 1 if new else 0 if n['ok'] + n['FAIL'] + n['TIMEOUT'] else 2

if __name__ == '__main__': sys.exit(main())
