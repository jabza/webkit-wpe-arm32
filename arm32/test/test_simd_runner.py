"""Run with python3 arm32/test/test_simd_runner.py. No ARM build needed."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


class SIMDRunner(unittest.TestCase):
    def setUp(self):
        # The checkout name must not make --match simd select every test.
        tmp = tempfile.TemporaryDirectory(prefix='simd-')
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.wasm = self.root / 'JSTests/wasm'
        (self.wasm / 'stress').mkdir(parents=True)
        (self.wasm / 'stress/scalar.js').touch()
        self.jsc = self.root / 'jsc'
        self.jsc.write_text('''#!/bin/sh
case "$*" in
    *"print(6 * 7)"*) echo 42;;
    *WebAssembly.Instance*)
        case "$*" in
            *--useWasmSIMD=0*) echo off;;
            *) echo "$SIMD_RESULT";;
        esac;;
    *--useWasmRelaxedSIMD=*) exit 1;;
    *"../spec-harness.js simd.wast.js") exit 0;;
    *simd.wast.js|*simd-multimemory.js|*inline-wasm-simd-into-non-simd.js) exit 1;;
esac
''')
        self.jsc.chmod(0o755)

    def check(self, expected, *args, result='74', requested='', modes='default'):
        env = dict(os.environ, WORK=str(self.root), WEBKIT_SRC=str(self.root),
                   SIMD_RESULT=result, JSC_useWasmSIMD=requested)
        cmd = [sys.executable, Path(__file__).with_name('tests.py'), '--name', 'unit',
               '--jsc', self.jsc, '--mode', modes, *args]
        p = subprocess.run(cmd, env=env, capture_output=True, text=True)
        self.assertEqual(p.returncode, expected, p.stdout + p.stderr)
        return p.stdout

    def test_probe(self):
        (self.wasm / 'stress/simd.js').touch()
        for result in ('off', '42', '73'):
            self.assertIn('SIMD', self.check(2, '--match', 'simd', '--every', '2', 'wasm/stress', result=result))
        self.check(2, 'wasm', result='off', requested='1')
        self.check(2, 'wasm', requested='0')
        self.check(2, '--extra=--useWasmSIMD=true', 'wasm', result='off')
        self.check(0, '--match', 'simd', '--every', '2', 'wasm/stress')
        self.check(0, '--match', 'simd', 'wasm/stress/simd.js')

    def test_full_wasm(self):
        (self.wasm / 'simd-spec-tests').mkdir()
        (self.wasm / 'simd-spec-tests/simd.wast.js').touch()
        (self.wasm / 'stress/vector.js').write_text('//@ skip unless $isSIMDPlatform')
        (self.wasm / 'stress/relaxed.js').write_text('//@ requireOptions("--useWasmRelaxedSIMD=1")')
        (self.wasm / 'stress/other.js').write_text('//@ runDefaultWasm("-m", "--useWasmRelaxedSIMD=true")')
        self.assertIn('3 ok, 0 failed, 0 of them new, 2 left out', self.check(0, 'wasm'))
        for name in ('simd-multimemory.js', 'inline-wasm-simd-into-non-simd.js'):
            (self.wasm / 'stress' / name).touch()
        self.assertIn('2 of them new', self.check(1, 'wasm'))
        self.assertIn('1 ok, 0 failed', self.check(0, '--extra=--useWasmSIMD=0', 'wasm'))
        self.assertIn('1 ok, 0 failed', self.check(0, 'wasm', result='off'))

    def test_fresh_distinct_passes_per_mode(self):
        lane = ('--match', 'simd', 'wasm/stress')
        for i in range(50):
            path = self.wasm / f'stress/simd-{i}.js'
            path.write_text('//@ skip if !$isSIMDPlatform')
        self.assertIn('100 ok', self.check(0, *lane, modes='default,eager'))
        path.write_text('//@ defaultNoEagerRun')
        out = self.check(2, '--continue', '--repeat', '2', *lane, modes='default,eager')
        self.assertIn('eager', out)
        self.assertIn('49 distinct', out)


if __name__ == '__main__':
    unittest.main()
