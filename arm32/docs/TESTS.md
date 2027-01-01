# Tests and speed

**All of this ran in an emulator (QEMU) as a Cortex-A7, with the `jsc` shell. Nothing has run on a real chip yet.** If you have one, results are very welcome.

## Run them yourself

What's needed: Ubuntu or Debian with `clang-18 lld-18 cmake ninja-build ruby python3 g++-arm-linux-gnueabihf libc6-dev-armhf-cross qemu-user`. [env.sh](../test/env.sh) lists the folders and the chip, which you can set.

    arm32/test/make-sysroot.sh                      # ICU for ARM, fetched, not installed
    arm32/test/build.sh                             # the jsc shell
    arm32/test/no-c-loop.sh jsc arm32/test/jsc.sh   # is it compiled code?
    arm32/test/tests.py stress                      # JavaScript. Stopped and started again, it goes on where it was
    arm32/test/tests.py wasm                        # WebAssembly
    arm32/test/random.sh 1 200                      # random programs, compilers against interpreter
    arm32/test/jsc.sh arm32/test/wasmops.js         # every numeric instruction of WebAssembly
    arm32/test/jsc.sh arm32/test/wasm-random.js -- 1 300    # random WebAssembly, to compare with `node arm32/test/wasm-random.js 1 300`

To count instructions, build the small plugin first. Speed also needs WebKit's benchmarks, which this repository leaves out:

    arm32/test/nocloop/build.sh
    arm32/fetch.sh PerformanceTests/JetStream2 PerformanceTests/SunSpider
    arm32/test/speed.py ours arm32/test/jsc.sh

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
| `arm32/test/wasm-random.js`, 11,000 random programs | The same results as node on all |
| `arm32/test/random.sh`, 300 random programs | The same results with and without the compilers |
| `arm32/test/no-c-loop.sh` | Passes: compiled by Baseline, DFG and BBQ |

7 of the WebAssembly tests are in `JSTests/wasm/wast-tests`, which this repository leaves out because of its size, so you'll see fewer.

What is left out, WebKit's own notes in the files leave out: too much memory, SIMD, 64-bit only. Not run either: SIMD's folder `simd-spec-tests`, the tests of WebAssembly's debugger, and the Web Platform Tests out of `LayoutTests`.

What fails, and why. None of it is a wrong result of a compiler:

| | Test | Why |
|---|---|---|
| `stress` | `async-iterator-open-next-loljit.js` | Asks for LOLJIT, a compiler that only 64-bit has. 2.52 ends the same way |
| | `finalization-registry-dead-token-key-is-pruned.js` | Wants an object to be gone at once. An old pointer on the stack keeps it a little longer |
| | `for-of-const-closure-captured-tier-up.js`, eager only | See below |
| `wasm` | 12 files `jspi-…` | JSPI, which only 64-bit has |
| | `extended-const`, `struct-new-default-v128`, 4 files `ipint-test-simd…`, `inline-wasm-simd-into-non-simd`, `ipint-multimem-oob`, `simd-multimemory` | SIMD, which 32-bit doesn't have |
| | `omg-cross-instance-indirect-call-bounds-checking-size`, `tail-call-unused-pins`, `memory-toResizableBuffer` | Want more address space than 32 bits have. 2.52 the same |
| | `retired-bbq-caller-direct-call-repatch` | Waits for OMG, which 32-bit doesn't have |
| | `wide-arithmetic`, `wide-arithmetic-const-inputs` | Instructions that only 64-bit has |
| | `exceptions`, `exceptions-externref`, `exceptions-rethrow`, `exceptions-utils`, `bbq-osr-with-exceptions`, `ipint-test-gc-starter`, `block-signature-create-adhoc-type-definition` | Fail on a 64-bit WebKit too, or need a program of their own |

`sampling-profiler-display-name.js` passes, but ended the process 5 times out of 200: the profiler behind the Web Inspector follows a register that C++ uses for something else on 32-bit. 2.52 has the same code.

**Two things that were open:**

- The regular expressions' compiler was off because it and the interpreter gave different answers. The compiler was right. The interpreter was wrong, on 64-bit too, and is mended.
- `stress/for-of-const-closure-captured-tier-up.js` fails with the eager options because the DFG compiles a function 3 times and the test allows 2. A 64-bit WebKit with the same options does the same. The test is meant for its own options, and passes with them.

**What WebAssembly still got wrong.** 2.52's own 32-bit compiler, and so ours at first, kept 64-bit values right only while registers were free. `i64.rem_u` by a constant could divide by 0, which ends the process; 128-bit multiplication, which `long double` needs, was wrong two times out of three. WebKit's tests hardly see it. `arm32/test/wasm-random.js` makes random programs, with 64-bit values, calls, several results, exceptions, structs, arrays and atomics: of 300, 2.52 gets 55 wrong, and node, a 64-bit WebKit and this one agree on all.

## Speed

Counted ARM instructions, less those of an empty program, so they don't depend on the computer. They aren't milliseconds on a real chip.

Three engines, 82 programs: `bench.js`, SunSpider, V8's suite, JetStream 2 and five WebAssembly programs out of it. "2.52" is Debian's ready-made 2.52.6 for armhf, built with GCC. "2.52, same compiler" is our own build of it, with the same clang and options as this one. The figure is the geometric mean of each program's instructions divided by 2.52's, over all threads, so 0.60 means 40 % fewer.

| | against 2.52 | against 2.52, same compiler |
|---|---|---|
| All | **0.60** | **0.64** |
| `bench.js` | 0.54 | 0.54 |
| SunSpider | 0.49 | 0.48 |
| V8's suite | 0.60 | 0.68 |
| JetStream 2 | 0.72 | 0.82 |
| WebAssembly | 0.90 | 0.88 |
| Starting `jsc` with an empty program | 0.57 | 1.01 |

Most is won where regular expressions are used: `regexp-dna` needs 0.07 of what it did. Only one program needs over 5 % more: `splay`, 1.06 against Debian's build and 1.00 with the same compiler. It makes a lot of garbage, and clang needs more instructions for the collector than GCC. On the main thread alone it's 0.79.

### Regular expressions

WebKit leaves their compiler off on 32-bit (`useRegExpJIT`). Here it's on. Million instructions of `arm32/test/regexp-speed.js`:

| | Off | On |
|---|---|---|
| Web addresses | 2.35 | 0.13 |
| Dates with groups | 5.42 | 0.16 |
| E-mail addresses | 10.3 | 0.96 |
| Words | 4.27 | 1.47 |
| Trimming | 11.5 | 3.0 |
| No upper or lower case | 4.70 | 0.17 |
| Groups that repeat | 20.5 | 20.5 |
| Back references | 5.40 | 5.41 |
| A pattern that's used once | 1.50 | 2.12 |

Over the 17 programs of the speed table that use them, it needs 0.56 times the instructions. `arm32/test/regexp-random.js` found no fault: 100 seeds with 1500 cases each, compared with the interpreter and with V8, and seeds on a 64-bit WebKit too.
