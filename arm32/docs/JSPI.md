# JSPI on 32-bit ARM

## Implementation update from OpenFlip

The 32-bit VM reserves the stack budget before calling a suspending import.
A nested call sees that reservation. The final cost includes the frame index
capacity and per-slice allowance. A request larger than the cap fails without
collecting. An unsuccessful collection is remembered until the next job
checkpoint so repeated refusals in the same job stay cheap. A one-second
delay incorrectly blocked legitimate reuse after abandoned waits.

The 16 MiB cap is per VM and configurable with `maxEvacuatedStackUsage`.
`useJSPI=false` hides both WebAssembly promise integration functions.
See [ARM shell results and remaining device tests](TESTS.md#jspi-on-arm32).

## Original design

**Written before the code, as its design.** Where the two differ, the code is right. The line numbers are those of 2.54.6, and the tools it names (`draft/…`, `hard/…`, `asy/…`) aren't in this repository.

**It can be done, and it is small:** about 120 changed lines of WebKit's assembler and 175 of C++ (`draft/asm.patch`, `draft/cpp.patch`; on 64-bit
the assembly is meant to stay as it is, which I didn't check), one line of it the switch in `Options.cpp`. Nothing has to change in BBQ or in its frames. The draft assembles with WebKit's own assembler for
the Cortex-A7 and its C++ compiles; **it had never run** when this was written. V8 and Firefox both have JSPI on 32-bit ARM.

It makes no ordinary page faster. It lets a page fetch the build of a program without Asyncify, or run one that has no other build.

## 1. What it is for

A program in C, Rust or Python that calls "read this" and expects the answer as the return value can wait for a Promise. Chrome has it since 137, Safari 27 announced it
in its beta, Firefox announced it for 153 (Pyodide's list of changes says on by default since 160).

| Who | Without JSPI |
|---|---|
| Emscripten (`-sJSPI`) | the author ships an Asyncify build (`-sASYNCIFY`), or the page needs JSPI |
| PHP in the page (WordPress Playground) | ships both builds |
| SQLite (wa-sqlite) | ships three builds: plain, Asyncify, JSPI |
| ONNX Runtime web | ships both (this build is mainly for WebGPU, which few 32-bit chips have) |
| Python (Pyodide) | nothing: `run_sync` gives an error, and with it `asyncio.run` |

Size of the same program, Asyncify against JSPI (sizes of the published files): SQLite 1,261,904 / 616,372 bytes (2.05 times; gzip 1.56), ONNX 1.60 times, PHP 8.3 1.014 times and
PHP 8.5 0.996 times: PHP keeps a list of its functions by hand, and a function missing in it is a crash. Asyncify's author: 50 % larger on average, 22 % slower in one test, 5 times
slower for SQLite's interpreter.

My own small program (`asy/`, both builds from one text) on our ARM jsc, instructions counted for one round: a tree of calls 2.25 M plain, 5.88 M with Asyncify (**2.6 times**); a loop over bytes
9.22 M against 19.22 M (**2.1 times**). Both call the import in their innermost function, the worst case for Asyncify.

## 2. One wait, from beginning to end, and what in it is 64-bit

`promising` puts a JSPIContext on the C++ stack and calls the export: VM entry, JSToWasm, BBQ frames, WasmToJS, the suspending function. That one calls the page's function, walks the stack back to
the context, copies everything from WasmToJS to JSToWasm into one piece of malloc memory (EvacuatedStackSlice), keeps it in a PinballCompletion hung on the Promise, and returns straight from JSToWasm's frame
to the VM entry. When the Promise is settled, `pinballHandlerFulfillFunction` builds a new VM entry frame (the sentinel), copies the piece below it, links the frame records anew, puts the value
into the registers and returns into WasmToJS. A rejection makes a pretend frame that throws instead.

| Place | On 32-bit |
|---|---|
| `Options.cpp:847` | switches it off |
| `InPlaceInterpreter.asm:1807` | all of it is `break` |
| Spilled argument registers, `PinballHandlerContext.h` | counted as 12 words; they are 4 words and 8 doubles. The assembly would write **32 bytes past the end** |
| The value that arrives and the one returned | two registers (payload, tag); the C++ kept one and cut the value in half |
| `alloca`, `vmEntryRecord(cfr, sp)` | not possible with sp on Thumb-2: through another register |
| The sentinel | has to hold what C++ expects back and the JIT doesn't keep (r4-r6, r8, r9, d14, d15): `_llint_handle_uncaught_exception` takes them out of it |
| Frame record | 8 bytes, not 16: cfr is 8 off a multiple of 16. 8 bytes more before the copy, so that it starts at a multiple of 16 as it did (v128 in BBQ's frames needs that too); `topOfFrame` and two assertions |
| The pretend frame | its four slots are 32 bytes, 16 were reserved: it would have overwritten the copied stack. The callee needs its tag |
| Address of the sentinel's return | no `pcrtoaddr`: `leap`, as BBQ gets its own such address |
| Callee saves | C++ names 18 words, the JIT keeps 14: the last four were rubbish the collector then read |
| Signing, IPInt and OMG frames, tier-up | don't exist here |

**BBQ's frames** hold values, the instance and saved registers, and reach them from cfr. After every call sp is made anew from cfr. No address of the stack stays in a frame across a call. Only the caller's
frame and the return address change, and WebKit already does those.
**Collector:** copied stacks are read word by word, like the real one. On 32-bit it doesn't find wasm callees on any stack (`ConservativeRoots.cpp:92`); the instance in every frame keeps them alive. That holds only while there is one tier.
**Errors** unwind through the sentinel as through any VM entry. **Stack limit:** the whole piece is checked before it is copied back. **Sampling profiler:** read, and run on 64-bit every 50 us without trouble. **Page closed:** a piece of memory is freed, nothing runs.

**Two faults in WebKit 2.54 itself:** a tail call into another program and then a wait gives a SuspendError (`hard.js tail` shows it on 64-bit; WebKit's main branch has the repair, and the draft takes it over). And both
finishing functions clear even the error that ends a page or worker; I saw no harm from it (`stop.js`), the draft keeps it.

## 3. Copying, or a stack of its own for each call?

V8 gives each call 1,024 KB of addresses (864 + 160 on ARM), Firefox 569,344 bytes on 32-bit and at most 128 MB, which is 232 calls at once. Copying costs what the frames hold, needs no second stack limit anywhere in
WebKit and no change in the collector. It costs time in proportion to depth. **Stay with copying.**

| | Copying here |
|---|---|
| Frame of a small function, our ARM BBQ | 352 to 400 bytes, 976 with 40 locals (counted from how deep it gets) |
| A waiting call, 64-bit BBQ | 0.6 to 2.2 KB when 0 or 1 deep, and 0.13 to 0.6 KB for each frame more (measured with 4,000 to 100,000 waiting) |
| A waiting call on a Cortex-A7, 10 / 30 deep | about 5 / 13 KB (modelled: 1 KB and 400 bytes a frame) |
| Wait and go on, 64-bit PC, 0 / 10 / 30 / 100 deep | 0.6 / 1.0 / 1.9 / 6.3 us (measured); answered at once 0.004 |
| The same on a Cortex-A7 | about 20 / 33 / 60 / 200 us (modelled, easily off by 2: scaled by JavaScript's `await`, 0.033 us there, 1,064 instructions here, taken as one a cycle) |
| 2,000 waiting, 0 / 10 / 30 / 100 deep, a full collection | 8 / 18 / 53 / 121 ms on the PC, 0.3 to 0.4 without (measured) |

**Against a million of them** WebKit has nothing: the memory isn't even reported. The draft counts it in each VM and allows 16 MB on 32-bit (`maxEvacuatedStackUsage`), about 3,000 calls 10 deep; then the page gets a RangeError before its
function runs. The limit is for the collector more than for the memory: it reads all of it, several times in each round. Reading each only once (WebKit's own FIXME, `m_gcVersion` is there for it) is about 8 lines more.

**Unused it costs** 1,024 bytes of code in the assembly (compared with the built object) and nothing at run time; the C++ and the collector's step are in our library already.

## 4. Safety

A copied stack in malloc memory is a list of return addresses that somebody may overwrite. ARM64E signs them; here the draft checks, in release builds too:
each frame inside the piece, in order; each return address in JIT code or WebKit's own wasm code; a seal with a secret number over addresses, instances and callees, made when copying and checked before copying back;
each piece used once; a completion goes on once; the start at a multiple of 16; the soft stack limit; the existing check that nothing but wasm lies between the two ends.
**It stops overwritten memory, not someone who can already read the process:** he finds the secret. The browser's own box stays the real wall.

## 5. Tests

- WebKit's 12 `jspi-*.js`: all pass on 64-bit 2.54.6; on ARM they wait for the draft.
- Web platform tests `wasm/jsapi/jspi`: three files, 21 cases. Read, not run.
- V8 `mjsunit/wasm/stack-switching.js`, Firefox `jit-test/tests/wasm/js-promise-integration`: worth adding, not run.
- `hard/hard.js`, 13 cases: 60 values of all kinds alive; 1,000 waiting, resumed in three orders; wasm and JavaScript nested 31 deep; JavaScript between; errors at every depth, caught and not; objects held only by what waits;
  waiting in loops with gc; little stack left; two programs and memory that grows meanwhile; the tail call; 200 parameters and results; 20,000 left waiting; 300 random programs, each against itself without waiting.
  `hard/runs.sh` runs them in 8 ways (BBQ alone, gc all the time, profiler, no JIT ...). On 64-bit 2.54.6: **96 of 104 right; the 8 wrong are the tail call**, in all 8 ways.
- `draft/check.py` and `check2.py`: does the draft still assemble and compile. They write only into `draft/gen`.

## Order of work

1. Both patches, the 12 tests, `hard.js`, in the emulator. 2. A build with assertions, and `hard.js` in it with gc all the time. 3. The collector's 8 lines if the time of a collection shows it. 4. SIMD values alive across a wait, once SIMD is there. 5. A real chip: times.
