# Chip profiles

One engine for all chips. What differs between them is here.

| File | For |
|---|---|
| [arm32.cmake](arm32.cmake) | Everybody: the compilers are on, and stay on |
| [small.cmake](small.cmake) | Devices with little memory. Optional |
| [msm8905.cmake](msm8905.cmake) | Snapdragon 205, 512 MiB. Experimental, no chip test yet |
| [browsing.cmake](browsing.cmake) | A browser built by clang 20: what real pages use runs quicker and takes less memory. Optional, see [BROWSING.md](../docs/BROWSING.md) |
| [buildroot-clang.cmake](buildroot-clang.cmake) | Whoever has Buildroot's SDK and wants clang: a toolchain file for `-DCMAKE_TOOLCHAIN_FILE`, not for `-C` |

## Snapdragon 205

Use `-DPORT=WPE -C arm32/profiles/msm8905.cmake` for the small software-rendered
profile without GStreamer or browser 3D APIs. The JSCOnly build can load the same
file with `-DPORT=JSCOnly`. Both include the ARM compiler checks. Combine
`MSM8905_CPU_FLAGS` with the C, C++ and assembly flags in the cross toolchain.
The profile leaves existing cache values alone. Use a fresh build directory.
[msm8905.env](msm8905.env) is optional. It sets an 8 MiB large-VM GC floor,
enables the regular expression JIT, lets freed memory go back at once and
prefers ChaCha20 for secure connections ([why](../docs/CHANGES.md)). Test with `cmake -P arm32/test/msm8905.cmake`.
No claim about Adreno acceleration or memory use on hardware.

## Who builds for what

Each project builds its own copy of the one engine, and writes its line here.

| Project | Chip | Kernel | C library | Graphics driver |
|---|---|---|---|---|
| OX62 | Cortex-A7, Mali-400 | Linux 6.18 | glibc | Mesa's Lima |
| OpenFlip | Snapdragon 205 (MSM8905), Cortex-A7, Adreno 304 | Linux 6.18.71 | glibc | The browser draws with Mesa 26.2.8 Freedreno (FD304) on the phone, if the chip passes a test at the start, else in software. Programs of more than 64 units need [our patch](https://github.com/jabza/openflip/tree/main/board/nokia-beatles/wpe-patches/mesa3d) |

## Processors

Put these into your toolchain file or `CMAKE_C_FLAGS`, `CMAKE_CXX_FLAGS` and `CMAKE_ASM_FLAGS`.

| Chip | Options | State |
|---|---|---|
| Cortex-A7 | `-mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -mthumb` | Used for everything so far, in an emulator |
| Cortex-A12, A15, A17 | `-mcpu=cortex-a15 -mfpu=neon-vfpv4 -mfloat-abi=hard -mthumb` | Not tried |
| Cortex-A5 | `-mcpu=cortex-a5 -mfpu=neon-vfpv4 -mfloat-abi=hard -mthumb` | Not tried. CSS selectors aren't compiled, and JavaScript not in the background |
| Cortex-A8, A9 | `-mcpu=cortex-a8` or `-mcpu=cortex-a9`, with `-mfpu=neon -mfloat-abi=hard -mthumb` | Not tried. The same two are missing |
| Cortex-A53 in 32-bit mode | `-mcpu=cortex-a53 -mfpu=neon-fp-armv8 -mfloat-abi=hard -mthumb` | Not tried |

- **Mind the division.** A Cortex-A5, A8 or A9 can't divide whole numbers. Built with a Cortex-A7's or A15's options, the engine ends with "illegal instruction" there.
- **Compile with clang.** Nearly all tests here ran with clang 18. The engine built by GCC 16 passed [some](../docs/TESTS.md#openflip-msm8905-profile); nobody has tested a browser built by GCC. Clang 18 can't read the C++ library of GCC 16; clang 20 can. [buildroot-clang.cmake](buildroot-clang.cmake) puts it on top of a Buildroot SDK, whose packages stay as they are.
- **Drawing gains most from clang.** Skia alone on a Cortex-A7, millions of instructions for a picture of 240 x 320, counted in QEMU, not timed on a chip: a gradient 2.0 instead of GCC 16's 9.7, a picture scaled down 2.8 instead of 7.7, four cards with a shadow 0.7 instead of 1.0, a screen of text 1.2 instead of 1.5. All with `-O2`; GCC's `-Os` is slower still. Skia's makers write its inner loops for clang.
- **`-O2` rather than `-O3`** on chips with small caches. A Cortex-A7 has 32 KB for code per core.
- **Compiling in the background** needs a chip with LPAE, which a Cortex-A5, A8 and A9 don't have. Linux before 3.11 doesn't say whether the chip has it, so there the engine looks up the chip's name: Arm's own Cortex-A7, A12, A15, A17 and the 64-bit ones count as having it, another maker's chip as not. `jsc --dumpOptions=2 2>&1 | grep useConcurrentJIT` shows what it found. Nobody has run this engine on such an old kernel.

## Graphics

| Chip | What it has | State |
|---|---|---|
| Mali-400, 450 (Mesa's Lima) | OpenGL ES 2, so WebGL 1 | Not tried on the chip. Runs with Mesa's software driver limited to ES 2 |
| Adreno 300 (Mesa's Freedreno) | OpenGL ES 3 | An Adreno 304 draws WPE's pages on a Nokia 2720 Flip. Others not tried |

## Adding one

Take [msm8905.cmake](msm8905.cmake) as the pattern: a file named after the chip that includes `arm32.cmake`, passed to CMake with `-C`. The compiler options go into your toolchain file. A chip that only needs compiler options needs no file, just a row above.

A profile may choose options, compiler flags and sizes of caches. It may not change what other chips get. Where the engine can see at run time what the chip has, it should, rather than needing a profile.

A chip counts as supported when somebody has run the three commands under [On a real chip](../docs/TESTS.md#on-a-real-chip). Until then the table says "not tried".
