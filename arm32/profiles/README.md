# Chip profiles

One engine for all chips. What differs between them is here.

| File | For |
|---|---|
| [arm32.cmake](arm32.cmake) | Everybody: the compilers are on, and stay on |
| [small.cmake](small.cmake) | Devices with little memory. Optional |
| [msm8905.cmake](msm8905.cmake) | Snapdragon 205, 512 MiB. Experimental, no chip test yet |

## Snapdragon 205

Use `-DPORT=WPE -C arm32/profiles/msm8905.cmake` for the small software-rendered
profile without GStreamer or browser 3D APIs. The JSCOnly build can load the same
file with `-DPORT=JSCOnly`. Both include the ARM compiler checks. Combine
`MSM8905_CPU_FLAGS` with the C, C++ and assembly flags in the cross toolchain.
The profile leaves existing cache values alone. Use a fresh build directory.
[msm8905.env](msm8905.env) is optional. It sets an 8 MiB large-VM GC floor and
enables the regular expression JIT. Test with `cmake -P arm32/test/msm8905.cmake`.
No claim about Adreno acceleration or memory use on hardware.

## Processors

Put these into your toolchain file or `CMAKE_C_FLAGS`, `CMAKE_CXX_FLAGS` and `CMAKE_ASM_FLAGS`.

| Chip | Options | State |
|---|---|---|
| Cortex-A7 | `-mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -mthumb` | Used for everything so far, in an emulator |
| Cortex-A8, A9 | `-mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb` | Not tried |
| Cortex-A5, A12, A15, A17 | `-mcpu=cortex-a15 -mfpu=neon-vfpv4 -mfloat-abi=hard -mthumb` | Not tried |
| Cortex-A53 in 32-bit mode | `-mcpu=cortex-a53 -mfpu=neon-fp-armv8 -mfloat-abi=hard -mthumb` | Not tried |

- **Compile with clang.** Skia, which paints the pages, only uses NEON with clang. If your system's C++ library is from GCC 16, it has to be clang 20 or later.
- **`-O2` rather than `-O3`** on chips with small caches. A Cortex-A7 has 32 KB for code per core.

- **Compiling in the background** needs a chip with LPAE, which a Cortex-A5, A8 and A9 don't have. Linux before 3.11 doesn't say whether the chip has it, so there the engine looks up the chip's name: Arm's own Cortex-A7, A12, A15, A17 and the 64-bit ones count as having it, another maker's chip as not. `jsc --dumpOptions=2 2>&1 | grep useConcurrentJIT` shows what it found. Nobody has run this engine on such an old kernel.

## Graphics

| Chip | What it has | State |
|---|---|---|
| Mali-400, 450 (Mesa's Lima) | OpenGL ES 2, so WebGL 1 | Runs with Mesa's software driver limited to ES 2. Being measured |
| Adreno 300 (Mesa's Freedreno) | OpenGL ES 3 | Not tried |

## Adding one

A profile may choose options, compiler flags and sizes of caches. It may not change what other chips get. Where the engine can see at run time what the chip has, it should, rather than needing a profile.

A chip counts as supported when somebody has run `arm32/test/no-c-loop.sh` and a part of the tests on a real one. Until then the table says "not tried".
