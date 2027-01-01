# SIMD for WebAssembly on 32-bit ARM

## Implementation update from OpenFlip

Fixed-width SIMD on ARM32 is **off by default** for the shell and WPE.
Set `JSC_useWasmSIMD=1` to exercise it in the shell. Relaxed SIMD remains
off. ARMv7 NEON flushes subnormals in several floating-point instructions,
so arithmetic, min/max and comparisons that need gradual underflow use VFP
per lane. Shuffle moves read a complete vector before either half can be
overwritten. Mixed-width tail calls stage stack destinations before
shuffling registers. Constant lookup checks only the last 16 entries.

The five previously failing f32 specification files now pass under
Cortex-A7 emulation. See [the results](TESTS.md#simd-and-jspi-together).
The model below predates these changes. Its cycle estimates are historical,
including the estimates for operations that now use scalar lanes. Native
end-to-end performance is still unknown.

## Original design and estimates

**Written before the code, as its design.** Where the two differ, the code is right. The line numbers are those of 2.54.6, and the tools it names (`t/…`) aren't in this repository.

**It is worth it and it can be done without making programs slower, if three small things in the compiler come with it.** Written by hand, as the big libraries do it, SIMD takes 3.0 times
fewer cycles than the same work without (26 pieces of work, never less than 1.4 times). Where the C compiler makes SIMD by itself from plain C, the gain is 1.4 times, and four of
the 26 would even be slower: fft takes 14 % more cycles, sad 12 %, xxh3 6 %, mat4 4 %. With the three things the worst is sad with 2 % more, and nothing is slower than plain is today. Some programs (ONNX Runtime, ffmpeg.wasm, whisper.cpp, Godot's builds) don't start at all without SIMD.

**No SIMD code had run in WebKit when this was written, and nothing has run on a real chip.** The NEON code of all operations has run in qemu's Cortex-A7 and gave node's answers; the cycles come from a model (section 7).

## 1. What it brings

Cycles for one run. "Plain" is what our compiler (BBQ) really makes today; SIMD is what it would make with the code of `SIMD-operations.tsv`, compiled by a small copy of BBQ (`t/minibbq.py`). "auto" is clang's own
SIMD from plain C, "hand" is written with SIMD on purpose. The last three columns have the improvements of section 2, on both sides.

| Piece of work | Plain | auto | hand | Gain today: auto, hand | With section 2's first part | With all of it | Plain / auto / hand then |
|---|---|---|---|---|---|---|---|
| sad: comparing blocks (video) | 149,162 | 166,616 | 13,328 | 0.90, 11.19 | 0.98, 12.00 | 0.98, 11.45 | 126,003 / 128,014 / 11,009 |
| mix: mixing sound | 59,524 | 12,536 | 8,760 | 4.75, 6.79 | 4.70, 7.04 | 5.01, 7.88 | 56,388 / 11,256 / 7,160 |
| dotq: neural network, 8 bits | 27,073 | 10,428 | 4,495 | 2.60, 6.02 | 2.60, 6.21 | 1.96, 4.73 | 19,348 / 9,885 / 4,092 |
| yuv: YUV to RGB | 42,626 | 39,457 | 7,222 | 1.08, 5.90 | 1.16, 6.53 | 1.20, 6.40 | 39,481 / 32,881 / 6,166 |
| shuffle: nearly all shuffles | 20,272 | 20,216 | 3,610 | 1.00, 5.62 | 1.00, 6.21 | 1.00, 4.35 | 12,279 / 12,279 / 2,826 |
| utf8: checking UTF-8 | 30,777 | 30,732 | 5,574 | 1.00, 5.52 | 1.00, 5.77 | 1.00, 4.17 | 20,073 / 20,073 / 4,816 |
| popcnt: counting bits | 24,622 | 20,390 | 5,117 | 1.21, 4.81 | 1.30, 4.94 | 1.53, 5.55 | 24,622 / 16,127 / 4,438 |
| resize_v: picture, smaller upwards | 92,225 | 40,310 | 23,542 | 2.29, 3.92 | 2.31, 4.39 | 1.98, 3.89 | 76,808 / 38,776 / 19,768 |
| idct: JPEG's inverse transform | 84,054 | 43,226 | 22,383 | 1.94, 3.76 | 2.01, 4.02 | 2.03, 3.66 | 74,687 / 36,826 / 20,415 |
| find: finding a letter in text | 23,517 | 23,457 | 6,529 | 1.00, 3.60 | 1.00, 3.66 | 1.00, 3.51 | 20,334 / 20,334 / 5,789 |
| base64: base64 | 34,364 | 34,293 | 10,543 | 1.00, 3.26 | 1.00, 3.68 | 1.00, 2.68 | 23,796 / 23,796 / 8,879 |
| resample: changing a sound's rate | 74,430 | 74,353 | 25,073 | 1.00, 2.97 | 1.00, 2.98 | 1.00, 2.86 | 61,811 / 61,811 / 21,619 |
| resize_h: picture, smaller sideways | 107,354 | 63,992 | 40,696 | 1.68, 2.64 | 1.68, 2.69 | 1.63, 2.52 | 93,444 / 57,336 / 37,112 |
| mat4: 4x4 matrices (3D) | 56,787 | 59,224 | 22,230 | 0.96, 2.55 | 1.14, 2.61 | 1.17, 2.89 | 51,400 / 44,072 / 17,784 |
| i64cmp: 64-bit comparing | 23,987 | 9,526 | 9,782 | 2.52, 2.45 | 2.55, 2.48 | 3.00, 2.93 | 23,987 / 7,992 / 8,184 |
| findshort: the same, short texts | 21,628 | 21,558 | 8,824 | 1.00, 2.45 | 1.00, 2.47 | 1.00, 2.17 | 17,826 / 17,826 / 8,208 |
| matmul: matrix product, floats | 762,556 | 258,579 | 339,305 | 2.95, 2.25 | 2.95, 2.25 | 2.79, 2.20 | 657,943 / 235,635 / 298,857 |
| fft: FFT, floats | 187,495 | 214,398 | 84,734 | 0.87, 2.21 | 1.02, 2.24 | 0.99, 2.22 | 154,772 / 156,462 / 69,698 |
| blend: laying one picture over another | 20,539 | 11,191 | 9,527 | 1.84, 2.16 | 2.24, 2.52 | 2.15, 2.44 | 18,423 / 8,567 / 7,543 |
| f64: doubles: a*x+y | 20,704 | 10,202 | 10,908 | 2.03, 1.90 | 2.04, 1.93 | 2.07, 1.97 | 17,941 / 8,665 / 9,113 |
| xxh3: XXH3 hash | 7,128 | 7,582 | 4,391 | 0.94, 1.62 | 1.04, 1.84 | 1.11, 2.00 | 7,377 / 6,676 / 3,693 |
| i64mul: 64-bit multiplication | 9,075 | 5,526 | 5,654 | 1.64, 1.61 | 1.79, 1.74 | 1.89, 1.84 | 8,696 / 4,600 / 4,728 |
| blake2b: BLAKE2b | 12,308 | 12,005 | 7,821 | 1.03, 1.57 | 1.00, 1.89 | 1.00, 1.89 | 11,959 / 11,959 / 6,343 |
| f64mm: doubles: min and max | 15,999 | 10,134 | 10,262 | 1.58, 1.56 | 1.58, 1.56 | 1.74, 1.73 | 15,999 / 9,176 / 9,272 |
| chacha: ChaCha20 | 19,062 | 18,748 | 13,254 | 1.02, 1.44 | 1.28, 1.68 | 1.19, 1.53 | 17,178 / 14,419 / 11,236 |
| round: rounding | 13,261 | 9,432 | 9,561 | 1.41, 1.39 | 1.41, 1.39 | 1.56, 1.54 | 13,261 / 8,474 / 8,587 |
| **middle (geometric)** | | | | **1.42, 2.98** | **1.49, 3.16** | **1.49, 3.03** | |
| worst | | | | 0.87 fft, 1.39 round | 0.98 sad, 1.39 round | 0.98 sad, 1.53 chacha | |

"First part" is lanes, kept vector copies, jumps on `any_true`, small multiplication. For popcnt, f64mm, i64cmp and round the plain side is today's code in every column (my copy of BBQ doesn't know their operations), so their last
two gains are a little too good. round calls a C function for each number, which I didn't count: there SIMD gains more than shown. A gain of 1.00 under auto means clang found nothing to turn into SIMD.

## 2. Where SIMD would be slower, and what to do

| Case | Why | What to do | Then |
|---|---|---|---|
| fft auto 0.87, mat4 auto 0.96 | clang puts numbers into lanes one by one: a load into a scalar register, then into the vector | **lanes**: a load followed by `replace_lane` becomes one VLD1 to a lane, `extract_lane` and a store one VST1 from a lane | fft 1.02, mat4 1.14 |
| sad auto 0.90, xxh3 auto 0.94 | each value goes through its place on the stack; 16 bytes cost more than 4 | **kept copies**: remember which local a vector register still holds, until a label, a call or a new value | sad 0.98, xxh3 1.04 |
| 64-bit multiplication | NEON has none: 8 instructions, 21 cycles; a plain one is a single UMULL with two MLA | if both upper halves are known to be 0 (after `and` with 0xffffffff or a shift right by 32, as all hash functions do it): 3 instructions, 8 cycles | i64mul hand 1.61 to 1.74, xxh3 1.62 to 1.84 (with the kept copies) |
| `any_true`, `all_true`, then `br_if` | makes 0 or 1 first | compare and jump directly, as BBQ does with ordinary comparisons | 3 instructions fewer |
| `i8x16.shuffle` | the general form is two tables and VTBL, VTBX: 8 instructions, 19 cycles | look for 12 patterns first (one lane everywhere, VEXT, VREV, VZIP, VUZP, VTRN, halves, 32-bit lanes, one operand). Real programs: 90 % of webp's shuffles and all but one of tfjs's match; MediaPipe all, ONNX 38 %, ffmpeg 18 % | 1 to 5 instructions |
| `v128.const` | 12 to 23 % of SIMD operations in four of five programs; from memory 3 instructions | 82 to 94 % fit into one VMOV, VMVN or the like; the rest from a table behind the code | |
| `bitmask` | 6 instructions, 20 cycles. Rare (0.3 % at most) | nothing better found; two other ways were slower | |
| rounding, f64x2 min and max | no instruction on this chip: 6 to 35 instructions | the plain version calls a C function or compares too; f64mm and round are still faster | 1.56, 1.39 |
| f32x4 divide and root | one after the other in the VFP, 74 and 68 cycles | the same four divisions plain has; not tried as a piece of work | no gain expected |
| `i8x16.swizzle` | | VTBL with two registers gives 0 outside, just what wasm wants: 2 instructions | |

**Kept copies for everything** (also for whole-number registers, and the memory's address and size) takes another 9 to 15 % off programs with and without SIMD. That is a change to all WebAssembly, so it
should be a step of its own with its own test run, after SIMD works. For the 5 % mark only the lanes and the vector registers are needed.

**Bigger programs.** The SIMD build of webp has 26 % more code than the plain one, tfjs 40 %. BBQ compiles in proportion to that. One-off, but real on a slow chip.

## 3. Who uses it

| Program | SIMD | Asks first? |
|---|---|---|
| ONNX Runtime web (and what builds on it, such as transformers.js) | only SIMD builds are shipped | asks, and **gives an error** without |
| ffmpeg.wasm, whisper.cpp, wllama | only SIMD | no; doesn't start |
| Godot web export | on by default | no |
| MediaPipe (hands, faces, backgrounds; Google Meet) | both builds | yes, falls back |
| TensorFlow.js | both builds | yes, falls back |
| Squoosh, jSquash (webp, jxl), tesseract.js, Ruffle | both builds | yes, falls back |
| OpenCV.js | the page's author chooses | |
| Photoshop, Figma, Unity | nothing found that says so | |

They ask by giving a tiny program to `WebAssembly.validate`. **So the switch alone decides: once `useWasmSIMD` is on, every page takes the SIMD build.** There is no page we can keep on the plain one.

**Relaxed SIMD stays off** (`useWasmRelaxedSIMD`, its own switch). None of the five binaries uses it; who has it (tesseract.js, ONNX on request) asks first. It adds multiply-and-add in one step, which this
chip has, but I have no time for it that would show a gain, and it makes results differ between machines.

## 4. Very small numbers become 0

NEON treats f32 numbers below 1.18e-38 as 0. The rules forbid it, Chrome on 32-bit ARM does it anyway. When SIMD was voted on, the remark was that 32-bit ARM could simply do f32x4 with ordinary
instructions; Chrome didn't. Firefox has no SIMD on 32-bit ARM at all.

- Only f32x4 `add sub mul min max pmin pmax eq ne lt gt le ge` and the relaxed ones. Divide, root, rounding, conversions and all of f64x2 are right, because they run in the VFP or on whole numbers.
- **Official tests that break: 5 of 57 files, 191 of the 24,007 assertions I could run**: `simd_f32x4` (64: min, max), `simd_f32x4_arith` (76), `simd_f32x4_cmp` (40), `simd_f32x4_pmin_pmax` (10), `simd_splat` (1). They are the same
  five files V8 marks as failing on ARM. Everything else held.
- No real program found that suffers, in two searches and in the sources I read. Where one could: a guard "is it 0?" before a division sees 0 for a tiny number. Sound filters gain from it.
- The way out, should one turn up: these 13 operations lane by lane in the VFP, about 10 instructions instead of 1 (more for comparisons). Not worth a switch now.

## 5. The design

**Registers.** BBQ gives out d0 to d7 for numbers. Each keeps its name, and a v128 under name n lives in **q(8+n)**, which is d16 to d31: nobody uses those today, and C functions don't keep them. Scratch: q7 (d14, d15), and q0 to q7's
free names through `ScratchScope<0,1>` for rounding and 64-bit multiplication. Allocator, calling convention, block results and everything that decides by width stay as they are; only the vector calls of
the MacroAssembler translate the name. Chrome's way (q0 to q7 over d0 to d15) would leave four vectors here and needs an allocator that knows overlaps.

| Part | What has to be done |
|---|---|
| `ARMv7Assembler.h` | has no whole-number NEON at all: about 55 instructions, most in several sizes. Loads and stores of memory with VLD1.8/VST1.8 (any address), of the stack with two VLDR/VSTR (our stack places are 8-aligned, never 16: no alignment hints anywhere) |
| `MacroAssemblerARMv7.h` | 25 empty vector calls (2442 ff.) and the rest BBQ64 uses |
| The parser | SIMD sits behind `ENABLE(B3_JIT)`, which is off here: `WasmFunctionParser.h` 294, 1030, 3957, 4598, `WasmSectionParser.cpp` 792, `WasmConstExprGenerator.cpp` 717, `WasmIPIntGenerator.cpp` 270, 830. **Our own stand-in for `B3::Air::Arg` (end of `b3/air/AirArg.h`) throws the comparison away**: it has to keep it, or every SIMD comparison is the same one |
| `WasmBBQJIT32_64.cpp` 3111-3240 | all SIMD calls are empty; `WasmBBQJIT64.cpp` 3540-4735 is the model. `notifyFunctionUsesSIMD` sets false |
| Values, locals, globals, select, blocks, calls, throw and catch | already there for v128 (127, 172, 268, 355, 2827-2945, 3367, 3417, 3468, 3510; `WasmBBQJIT.cpp` 1870). To be tested, not written |
| Structs and arrays with v128 | **missing, would crash or store half**: `emitArraySetUnchecked` 1546, `addArrayGet` 1415, `emitStructSet` 1767, `addStructGet` 1908, `addStructNewDefault` 1842 (writes 8 of 16 bytes), `addArrayNew` 1333, `addArrayFill` 1728, `addArrayNewFixed` |
| Calling C | the C convention has no v128 (assertion in `CCallingConventionArmThumb2`): two i64 or by address. `emitCCall` with a v128 result (`WasmBBQJIT32_64.h` 480-560) expects a register: don't use it |
| JavaScript in and out | none: functions with v128 in their signature throw a TypeError, as the rules say. Already so |
| `WasmThunks.cpp` 151, 212 | save the arguments around a C call: d0 to d7 as now, and q8 to q15 (128 bytes) when SIMD is on. Slow paths only |
| Memory | the same check as for 8 bytes, with 16: 5 instructions. Other memories than the first through the existing path |
| Tail calls | `WasmBBQJIT.cpp` ~4760: the overlap of old and new arguments is counted 8 bytes short for v128. Read, not run; looks like a fault for everybody |
| Collector, VM entry, callee saves, catch thunk, JSPI's copied stacks | nothing: a v128 holds no reference, q8 to q15 never live across a call, and the stack copy keeps 8-alignment |
| `Options.cpp` 842 | take `useWasmSIMD` out of the list for ARM; leave relaxed off. 961: don't force "all functions use SIMD" (`WasmModuleInformation.h` 148 asserts the same): the validator notes each function's own use |
| OSR, IPInt, OMG | don't exist here |

**Programs without SIMD** take the same path as today: the same registers, the same 16-byte stack places (BBQ already reserves them), the same thunks' fast path. Cost: the code in the library, a guess of 150 to 300 KB on 103 MB.

`SIMD-operations.tsv` has all 256 operations: the NEON, instructions, bytes, cycles by both tables, scratch, where the idea is from. 171 take one instruction, 33 two.

## 6. Tests

1. `t/optest.py`: every operation with edge values against node. 2,207 cases (268 kinds: operations with their lanes, shuffles, constants; 1,500 inputs), **all right** (apart from section 4, and bits inside a NaN, which are free).
2. `t/spec.py`: the official assertions. 24,138 in 57 files: 24,007 run, 23,816 right, 191 wrong, all of them section 4; 131 not run (calls and globals, which my copy of BBQ hasn't). The same with all improvements on.
3. `t/simd-random.js`: random SIMD programs (blocks, loops, if, select, memory, 236 operations), compared with node: **300 of 300 alike** without and 300 of 300 with all improvements. **It found three faults in my small copy of BBQ that the 26 pieces of work and the official tests hadn't** (a constant taken along by a branch, the stack place after a select with a constant condition, a register too few when storing a float): keep it for the real one. Its seeds go through `jsc` and node unchanged.
4. WebKit's own: 57 files `wasm/simd-spec-tests`, 145 in `stress`, 21 `v8`, 6 `gc`, and more. 128 files are skipped unless `$isSIMDPlatform` (`run-jsc-stress-tests` 624): add arm. 9 files want relaxed SIMD: skip. The five of section 4 are expected to fail, named one by one.
5. Worth adding: V8's `exceptions-simd`, `multi-value-simd`, `liftoff-simd-params`, `growable-stacks-simd`. Structs and arrays with v128, tail calls with v128, and a v128 alive across a JSPI wait: none of 1 to 3 covers them.

## 7. Counted, modelled, guessed

- **Counted**: instructions and how often each ran (qemu with a plugin). Plain code: BBQ's own, dumped from our ARM jsc.
- **Modelled**: cycles, with GCC's table for the Cortex-A7 (`cortex-a7.md`), corrected by 10 FFmpeg functions whose times on a real Cortex-A7 are in their commits: 12 % off on average, 21 % at worst. Both tables are in `SIMD-operations.tsv`.
- **The SIMD side is a small copy of BBQ**, which gives the real one's cycles within 1 % for most plain pieces (2 % xxh3, 5 % i64mul and 3 % blake2b).
- **Guessed**: VTBL, moves between lanes and core registers, VLD1 to a lane. No source with measurements found; one page that should have them refused access and was left alone. Shuffles, `bitmask` and the lane fix depend on them.
- **Not in it**: cache misses and wrongly guessed branches. Both hit SIMD and plain alike per byte, so **large pictures that don't fit into the cache gain less than the table says**.
- **Not known**: real programs' speed. The five binaries were only counted, not run.

## 8. Order of work

1. Parser and condition, switch, VLD1/VST1, `v128.const`, `i32x4.add`, `extract_lane`: one loop from page to result. 2. All operations by `SIMD-operations.tsv`, `testmasm` with `optest`'s inputs. 3. Official tests, random programs. 4. Structs and arrays, thunks, tail calls.
5. Lanes, kept vector copies, `any_true` with a jump, small multiplication: **before the switch goes on**, because without them fft and sad are slower. 6. Kept copies for everything, alone. 7. A real chip: this table with a real clock, and webp, tfjs, MediaPipe plain against SIMD.

NEON sequences: own, or after V8's Liftoff for ARM (BSD; its notice goes with them where `SIMD-operations.tsv` says V8). Firefox was read for its choice only.
