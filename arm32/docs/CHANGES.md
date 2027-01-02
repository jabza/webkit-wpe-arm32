# What we changed

Every change is a commit on `main`, with its reason and its author. To see them all:

    git fetch origin upstream && git log --oneline --no-merges origin/upstream..main

This needs the history, so clone with `--filter=blob:none` instead of `--depth 1`. The state of WebKit under them is in [UPSTREAM](../UPSTREAM).

## The engine for JavaScript and WebAssembly

| What | Commits |
|---|---|
| The compilers are on again | "Switch the JIT on again", "Compile the DFG and the thunks on 32-bit again" |
| WebAssembly is back, without B3, OMG and FTL, which 32-bit ARM didn't use before either | "Bring WebAssembly back", "Don't build B3" and the six about BBQ and the interpreter's entry |
| 12 fixes by WebKit's own 32-bit developers, which so far were only in 2.52 | Those with Igalia's authors |
| **32-bit has its property inline caches again. This is what broke in March 2026**, see [BREAKAGE.md](BREAKAGE.md) | "Give 32-bit its property inline caches back", "The 32-bit DFG uses repatching inline caches" |
| `NEVER_C_LOOP=ON` stops a build without compilers | "A build can insist on compiled JavaScript and WebAssembly" |
| `for (… of map)` and `for (… of set)` no longer end the process | "The 32-bit DFG knows MapStorage" |
| `Map.prototype.forEach` no longer hands out the first entry twice | "A value profile starts empty, not with 0.0" |
| WebAssembly's 64-bit integers are right when registers run short: `mul`, `div`, `rem`, `and`, `or`, `xor`, shifts, rotates, `select`. 2.52 has most of these mistakes too | The commits about BBQ and i64 |
| `array.length = n` uses the inline cache | "array.length = n through the inline cache on 32-bit too" |
| Regular expressions are compiled. 2.52 didn't do that on 32-bit | "Regular expressions are compiled on 32-bit too" |
| `/\u212a/i` no longer finds a `k`. This one is wrong on 64-bit as well | "Yarr's interpreter: a letter without twins matches only itself" |
| 52 million instructions less at every start | "Make the list of all time zones when it's first needed" |
| Code is compiled in the background on a Linux before 3.11 too | "Know a Cortex-A7 or newer by its name when the kernel says nothing about LPAE" |

### Building JSCOnly

ARM builds can pass `-DUSE_CAPSTONE=OFF` to omit the optional disassembler.
This also works with CMake 4, which rejects the bundled Capstone project's old
CMP0048 setting. A source distribution missing Capstone skips it automatically.
The default for a complete checkout is unchanged. The ARM JITs remain enabled.
Run `arm32/test/jsc-without-capstone.sh BUILD_DIR -DCMAKE_TOOLCHAIN_FILE=...`
to check the generated header. Tested by cross-configuring for Cortex-A7 with
Buildroot GCC 16 and CMake 4.2.3, without running code on a device.

The 32-bit DFG uses `JSSet::offsetOfStorage()` directly. Its own translation
unit now includes the definition. With GCC 16.2.0 targeting Cortex-A7 Thumb-2,
`arm32/test/compile-dfg32.sh BUILD_DIR` failed on the incomplete type before
the change and produced an ARM EABI5 object afterwards. This is a compile test.

## The browser around it

| What | On by itself? | From |
|---|---|---|
| CSS selectors are compiled, on chips that can divide: not on a Cortex-A5, A8 or A9 | Yes. `WEBKIT_DISABLE_CSS_JIT=1` in the environment turns it off | robin-webos, and us |
| The first secure page doesn't wait for the system's certificates: the network process reads them in the background as soon as it starts | Yes | Us |
| Scrolling by script doesn't lay out every sticky box | Yes | WebKit's pull request 82406, which nobody there had reviewed by 31 December 2026 |
| A page whose memory is looked at every few seconds isn't tidied up at every look, nor ended because of one short peak. See below | Only if the program sets a shorter poll interval than WebKit's 30 seconds | robin-webos |
| No download buffer for video | `WPE_SHELL_DISABLE_MEDIA_DISK_CACHE=1` in the environment | robin-webos |
| WebCodecs no longer crashes on 32-bit | Yes | robin-webos |
| OpenGL starts only when the settings want it | Yes | Us |
| A build can use what was counted on real pages: up to 10% fewer instructions for a page, and a quarter less of WebKit in memory. See [BROWSING.md](BROWSING.md) | `-C arm32/profiles/browsing.cmake` and clang 20 | Us |
| The accessibility bus can be left out | `-DUSE_ATSPI=OFF` when building. `small.cmake` sets it | Us |
| A program can keep all pages in one process to save memory. **Mind the risk:** a page that breaks out can then read what the last site left there | `process-swap-on-cross-site-navigation-enabled` set to `FALSE` when it makes its `WebKitWebContext` | Us |
| Recordings of a microphone aren't empty and have the right length | Yes | Us |
| Films build and show without GStreamer's OpenGL part (`USE_GSTREAMER_GL=OFF`) while GBM is on. A phone with a small screen needs neither its memory nor its threads | Yes | Us |
| A film that a page feeds in pieces (Media Source, as on YouTube) can keep more than 0.2 seconds ready, so it goes on while the page is busy. With 10 it's 5 to 10 seconds. How much it keeps was checked on x86-64. Built with clang for ARM, such a film plays in an emulated Cortex-A7 | `WPE_MSE_QUEUE_SECONDS=10` in the environment, at most 60 | Us |
| A jump in a film that a page feeds in pieces no longer ends it with "Failed to send data for decoding". That happened when FFmpeg decodes it in software and the film has B-frames, as H.264 on YouTube. Checked with GStreamer 1.28.10 alone on x86-64. In an emulated Cortex-A7 three jumps work, but there they did without this too | Yes | Us |
| A film that goes past the page to the screen (hole punching) gets its hole without a GPU too, also in full screen and before it plays. So a program can lay the film behind the page, and a site's buttons and shades look right over it. Checked with the same steps patched into an x86-64 build. Built with clang for ARM, a film with buttons and shades over it looks right in an emulated Cortex-A7 | With a video sink that shows films itself, such as `WEBKIT_GST_HOLE_PUNCH_QUIRK=westeros`, and accelerated compositing off | Us |
| A kill limit of 0 means never, as the API's description says. Before, a page on 32-bit was still ended above 0.9 times the device's memory, or above 3 GB. Checked in an emulated Cortex-A7 that believed in 392 MB ([how](../test/small-ram.c)): a page of 440 MB was ended before and isn't now | `webkit_memory_pressure_settings_set_kill_threshold(settings, 0)`. Programs that set nothing have WebKit's limits as before | Us |

**Memory.** With the usual poll interval of 30 seconds everything is as in WebKit. If a program sets a shorter one (`webkit_memory_pressure_settings_set_poll_interval`), the same tidying up comes at most every 29 seconds. With 5 seconds or less, a page above its kill limit is ended at the third look in a row, or at once when it's an eighth above. The message of the first commit speaks of a browser with 512 MB and a look every second; that was the device it was made for, not this repository's default.

**Memory that WebKit has freed.** WebKit's allocator (mimalloc) gives freed memory back a second later, but only when the same thread calls it again. So a thread that has finished its work keeps what it freed. `MIMALLOC_PURGE_DELAY=0` in the environment returns it at once. Measured with a large web application's start page, built by clang, 30 seconds after the start in an emulated Cortex-A7: the network process held 12 MiB instead of 33 to 49, the page's process 98 instead of 114 at its largest. The processor time was the same (34.9 and 35.2 s in the emulator). The [profile for the Snapdragon 205](../profiles/msm8905.env) sets it. Not yet measured on a phone.

**Certificates.** GnuTLS takes all of the system's certificates apart (121 here) before the first secure connection, and WebKit's network process did that on its main thread while the page waited. Now another thread does it from the start. Counted in QEMU as a Cortex-A7, until a small local page is complete: the main thread ran 74 million instructions instead of 253, the whole process 263 as before. Not timed on a chip. Two things outside this repository make the work itself smaller: GnuTLS built with `--with-default-trust-store-file` instead of p11-kit's store, and glib-networking 2.80 or newer, without which that file is read again for every connection.

**Ciphers.** A Cortex-A7 has no instructions for AES, so a download over AES-GCM costs several times as much as over ChaCha20, for which GnuTLS uses NEON. The [profile for the Snapdragon 205](../profiles/msm8905.env) asks for ChaCha20 first; AES stays for servers without it. Counted in QEMU, the network process runs 13% fewer instructions for Wikipedia's article on Manchester and 16% fewer for The Guardian's front page. Thirty well-known sites were asked with both orders, and none refused the new one. OpenSSL instead of GnuTLS would need less still, but The Guardian answers its connections with "Forbidden".

### Snapdragon 205

The optional [MSM8905 profile](../profiles/README.md#snapdragon-205) combines
the small WPE preset with software rendering options for a 512 MiB target.
OpenFlip checked the generated ARM WPE configuration with the Buildroot SDK.
Rendering, memory use and performance on the chip remain untested.

## Please look here first

We'd like a second pair of eyes on these:

1. **"Give 32-bit its property inline caches back" and "The 32-bit DFG uses repatching inline caches".** They keep the "data IC without handlers" way for `USE(JSVALUE32_64)`, as 2.52 had it. 64-bit uses handlers, which don't exist for 32-bit: in `InlineCacheCompiler.cpp` all of them, and `compileHandler`, are empty outside `CPU(ADDRESS64)`.
2. **"Bring the 32-bit BBQ up to the head".** It's the largest change that isn't a revert.
3. **`InPlaceInterpreter32_64.asm` is left out**, because 32-bit never interprets WebAssembly here. Does anything else rely on it?
4. **What nobody tried.** The engine changed a lot between March and December without anyone running it on 32-bit. The tests found some of it. What did they miss?

## Thanks

[robin-webos](https://github.com/mihai2mn/robin-webos) brings JavaScript's compilers back on WPE WebKit 2.54.3 for a television, and tested that on the real thing. What we took over keeps its authors' names. Some of it began in [webos-browser-lab](https://github.com/ViieeS/webos-browser-lab).

### WebAssembly JavaScript Promise Integration

ARM Thumb-2 uses WebKit's JSPI preference. `JSC_useJSPI=0` disables it in
the shell. The 32-bit per-VM budget for suspended stacks defaults to 16 MiB
(`maxEvacuatedStackUsage`). See [JSPI](JSPI.md) and [tests](TESTS.md#jspi-on-arm32).

### Fixed-width Wasm SIMD

The ARM32 JSC and WPE preference defaults stay off pending hardware
measurements. Use `JSC_useWasmSIMD=1` for opt-in JSC shell tests.
Relaxed SIMD remains off. See [SIMD](SIMD.md) and
[combined tests](TESTS.md#simd-and-jspi-together).
