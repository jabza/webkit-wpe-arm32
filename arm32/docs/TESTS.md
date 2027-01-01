# Tests and speed

**All of this ran in an emulator (QEMU) as a Cortex-A7, with the `jsc` shell. Nothing has run on a real chip yet.** If you have one, results are very welcome.

## Run them yourself

What's needed: Ubuntu or Debian with `clang-18 lld-18 cmake ninja-build ruby python3 g++-arm-linux-gnueabihf libc6-dev-armhf-cross qemu-user`. [env.sh](../test/env.sh) lists the folders and the chip, which you can set.

    arm32/test/make-sysroot.sh                      # ICU for ARM, fetched, not installed
    arm32/test/build.sh                             # the jsc shell
    arm32/test/no-c-loop.sh jsc arm32/test/jsc.sh   # is it compiled code?
    arm32/test/tests.py stress                      # JavaScript. Takes hours; --every 50 takes a sample
    arm32/test/tests.py wasm                        # WebAssembly
    arm32/test/random.sh 1 200                      # random programs, compilers against interpreter
    arm32/test/jsc.sh arm32/test/wasmops.js         # every numeric instruction of WebAssembly
    arm32/test/jsc.sh arm32/test/wasm-random.js -- 1 300    # random WebAssembly, to compare with `node arm32/test/wasm-random.js 1 300`

`tests.py` begins anew at every start; `--continue` goes on where it was stopped. It ends with an error if a test fails that isn't in [known-failures.txt](../test/known-failures.txt). Tests out of `LayoutTests` have to be fetched first; [fetch.sh](../fetch.sh) shows how.

Counting instructions needs a small plugin, and a QEMU 9 or later that takes plugins. `qemu-user` from Ubuntu or Debian doesn't, so build one from QEMU's source: `./configure --target-list=arm-linux-user --enable-plugins && make`, then `export QEMU=.../build/qemu-arm`. Speed also needs WebKit's benchmarks, which this repository leaves out:

    arm32/test/nocloop/build.sh
    arm32/fetch.sh PerformanceTests/JetStream2 PerformanceTests/SunSpider
    arm32/test/speed.py ours arm32/test/jsc.sh

## On a real chip

Build for it as above, or take the `jsc` of your own build. Copy `jsc` with its libraries, `arm32/test` and `JSTests` (160 MB) to the device, the last two side by side as here. It needs bash, awk and Python 3.

    arm32/test/no-c-loop.sh jsc /path/to/jsc                                # times the loops, as there is no QEMU to count
    /path/to/jsc arm32/test/wasmops.js                                      # says "0 wrong" at its end
    arm32/test/tests.py --jsc /path/to/jsc -j 1 --every 50 stress wasm      # a sample: 262 runs

If these three pass, write the chip into the [profiles](../profiles/README.md) as tested, with the commit id, the date and the last line of each.

## OpenFlip, MSM8905 profile

OpenFlip tested `44d8f92d` using Buildroot GCC 16.2.0, Thumb-2 hard float,
the [MSM8905 preset](../profiles/msm8905.cmake) and its
[environment](../profiles/msm8905.env). The ARM shell ran under QEMU
10.2.1 emulating a Cortex-A7. No handset or live website was involved.

| Check | Result |
| --- | --- |
| JSCOnly Release build | Linked with Capstone off. Compile logs confirmed Baseline, DFG and WebAssembly BBQ. |
| Map and Set iteration | 145 eligible runs passed across 50 files, 49 default, 47 eager and 49 nocjit. Test directives excluded five runs. |
| Generated regular expressions | All 1,500 matched Node 24.16.0 with the regexp JIT both on and off, seed 105. |
| Generated WebAssembly | 300 programs matched Node, seeds 1 through 300, concurrent JIT off. |
| Compiled code check | `no-c-loop.sh file` passed on the shared library. This QEMU build lacks plugin support. No dynamic instruction count or timing result. |
| Complete WPE | Configuration and host compilation checked. Link, rendering, site compatibility and hardware remain unverified. |

To select the same iteration cases with the shell for your profile:

    arm32/test/tests.py --name msm8905-mapset --mode default,eager,nocjit --match '/((dfg-)?(map|set)-(iterator|iteration|iterators|forEach|set-iterator|set-iterators|set-for-of|set-stale-iterator|entries)(-|\.))' stress

## Results

The engine as on `main` on 1 January 2027, `clang-18 -O2` for a Cortex-A7. "Eager" means that everything is compiled almost at once.

| Test | Result |
|---|---|
| All of `JSTests/stress`, default options | 5,349 pass, 2 fail, 241 left out |
| Every second file of it, eager | 2,618 pass, 3 fail, 175 left out |
| All of `JSTests/wasm`, default options | 1,128 pass, 34 fail, 360 left out |
| Every second file of it, eager | 568 pass, 15 fail, 178 left out |
| WebAssembly's official tests (`wasm/spec-tests`), default and eager | 93 and 93 pass, none fail |
| `JSTests/es6` | 595 pass, 10 fail: just those WebKit's own list expects to |
| The tests about regular expressions in `mozilla` and `LayoutTests`, default and eager | 111 and 111 pass, none fail; 52 and 52 pass, none fail |
| `arm32/test/wasm-random.js`, 4,000 random programs | The same results as node on all |
| `arm32/test/random.sh`, 300 random programs | The same results with and without the compilers |
| `arm32/test/no-c-loop.sh` | Passes: compiled by Baseline, DFG and BBQ |

7 of the WebAssembly tests are in `JSTests/wasm/wast-tests`, which this repository leaves out because of its size, so you'll see fewer.

What is left out, WebKit's own notes in the files leave out: too much memory, SIMD, 64-bit only. Not run either: SIMD's folder `simd-spec-tests`, the tests of WebAssembly's debugger, and the Web Platform Tests out of `LayoutTests`.

What fails, and why, stands test by test in [known-failures.txt](../test/known-failures.txt). None of it is a wrong result of a compiler: the WebAssembly tests want JSPI (12), SIMD (9), more address space (3) or other things only 64-bit has (3), or fail on a 64-bit WebKit too (7).

`sampling-profiler-display-name.js` passes, but ended the process 5 times out of 200: the profiler behind the Web Inspector follows a register that C++ uses for something else on 32-bit. 2.52 has the same code.

**What was open:** the regular expressions' compiler was off because it and the interpreter gave different answers. The compiler was right. The interpreter was wrong, on 64-bit too, and is mended.

**What WebAssembly still got wrong.** 2.52's own 32-bit compiler, and so ours at first, kept 64-bit values right only while registers were free. `i64.rem_u` by a constant could divide by 0, which ends the process; 128-bit multiplication, which `long double` needs, was wrong two times out of three. WebKit's tests hardly see it. `arm32/test/wasm-random.js` makes random programs, with 64-bit values, calls, several results, exceptions, structs, arrays and atomics: of 300, 2.52 gets 55 wrong, and node, a 64-bit WebKit and this one agree on all.

## Speed

Counted ARM instructions, less those of an empty program, so they don't depend on the computer. They aren't milliseconds on a real chip.

Three engines, 82 programs (81 against Debian's build, where `offline-assembler` fails): `bench.js`, SunSpider, V8's suite, JetStream 2 and five WebAssembly programs out of it. "2.52" is Debian's ready-made 2.52.6 for armhf, built with GCC. "2.52, same compiler" is our own build of the 2.52 branch, 2.52.6 and what came after it, with the same clang and options as this one. The figure is the geometric mean of each program's instructions divided by 2.52's, over all threads, so 0.60 means 40 % fewer.

| | against 2.52 | against 2.52, same compiler |
|---|---|---|
| All | **0.60** | **0.64** |
| `bench.js` | 0.54 | 0.54 |
| SunSpider | 0.49 | 0.48 |
| V8's suite | 0.60 | 0.68 |
| JetStream 2 | 0.72 | 0.82 |
| WebAssembly | 0.90 | 0.88 |
| Starting `jsc` with an empty program | 0.57 | 1.01 |

Most is won where regular expressions are used: `regexp-dna` needs 0.07 of what it did. Only one program needs over 5 % more: `splay`, 1.06 against Debian's build and 0.99 with the same compiler. It makes a lot of garbage, and clang needs more instructions for the collector than GCC. On the main thread alone it's 0.79.

### Regular expressions

WebKit leaves their compiler off on 32-bit (`useRegExpJIT`). Here it's on. Million instructions of `arm32/test/regexp-speed.js`:

| | Off | On |
|---|---|---|
| Web addresses | 2.35 | 0.13 |
| Dates with groups | 5.42 | 0.16 |
| E-mail addresses | 10.3 | 0.96 |
| Words | 4.27 | 1.47 |
| Trimming, with the DFG off, which would work it out beforehand | 11.7 | 3.0 |
| No upper or lower case | 4.70 | 0.17 |
| Groups that repeat | 20.5 | 20.5 |
| Back references | 5.40 | 5.41 |
| A pattern that's used once | 1.50 | 2.12 |

Over the 17 programs of the speed table that use them, it needs 0.57 times the instructions. `arm32/test/regexp-random.js` found no fault: 100 seeds with 1500 cases each, compared with the interpreter and with V8, and seeds on a 64-bit WebKit too.

## JSPI on ARM32

OpenFlip tested `40a02b1c` with the MSM8905 profile, Buildroot Bootlin GCC
16.2.0, hard-float Thumb-2 and the JSC shell under QEMU Cortex-A7.
The fresh run passed all 69 cases with no skips or expected failures.

    arm32/test/tests.py --mode default,eager,nocjit --match 'jspi-|329633' wasm/stress wasm/regress/329633.js

This covers 22 stress files and the cross-instance regression. The budget
test failed under all three modes with the first cooldown. It passed after
switching to a checkpoint-based retry. With JSPI disabled the two APIs are
absent and ordinary synchronous Wasm imports still work. The OpenFlip smoke
test exercised Baseline, DFG and BBQ. The same 26 scalar Wasm functions
totalled 7,456 bytes before and after compared with `8f829b9e`. Their sizes
matched individually. Even two baseline runs had different bytes, so this
does not establish byte identity.

Still open for WPE and hardware testing are SQLite write/reload, closing a
page during a wait, pause cost with 100 live suspensions and memory under
real tab pressure. Emulator timings cannot resolve the 5 ms target.

## SIMD and JSPI together

OpenFlip tested the engine and test sources in `797e528f` using the
MSM8905 profile, Bootlin GCC 16.2.0 from Buildroot, hard-float Thumb-2
and the JSC shell under QEMU Cortex-A7. The engine sources matched the
integration build. The JSC shared object was 23,779,072 bytes versus
23,557,172 at `8f829b9e` (+221,900 bytes on disk for both features).
This is a file-size difference. Resident page memory remains unmeasured.

    export JSC_useWasmSIMD=1
    arm32/test/tests.py --mode default,eager --match simd wasm/stress
    arm32/test/tests.py --mode default,eager wasm/simd-spec-tests
    arm32/test/tests.py --mode default,eager,nocjit --match 'jspi-|329633' wasm/stress wasm/regress/329633.js
    arm32/test/jsc.sh arm32/test/wasm-moves.js -- 1 5000
    arm32/test/jsc.sh arm32/test/wasm-random.js -- 1 300 simd

* Stress passed 122 cases across two modes. Directives excluded 24 mode
  entries. The nine formerly expected failures also passed in all three
  modes (27 checks). These selections overlap.
* The 57 specification files passed in both modes (114 cases), including
  the five f32 failures from the draft. Both new focused regressions and
  the live-vector integration test also passed in all three modes.
* The combined JSPI run passed 72 cases, including a test restoring all
  192 bytes of twelve vectors after two suspensions.
* All 5,000 argument/result permutations matched Node, as did all 300
  generated SIMD program results. Default validation rejected SIMD.
  With explicit opt-in the example produced 42 with either JSPI setting.
  Baseline, DFG and BBQ were observed in the OpenFlip smoke test.

The shell results do not establish WPE behaviour on pages. Before enabling
SIMD by default, compare cold and warm runs on real hardware, including
WebP, TensorFlow.js, MediaPipe and the slow kernels in [the design](SIMD.md).
Check the 5% maximum slowdown, 2x hand-vectorised target, non-SIMD code
and memory delta. Handling general executable-memory exhaustion remains
separate work on the baseline engine.
