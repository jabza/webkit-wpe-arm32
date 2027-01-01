# Chip profiles

One engine for all chips. What differs between them is here.

| File | For |
|---|---|
| [arm32.cmake](arm32.cmake) | Everybody: the compilers are on, and stay on |
| [small.cmake](small.cmake) | Devices with little memory. Optional |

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

## Graphics

| Chip | What it has | State |
|---|---|---|
| Mali-400, 450 (Mesa's Lima) | OpenGL ES 2, so WebGL 1 | Runs with Mesa's software driver limited to ES 2. Being measured |
| Adreno 300 (Mesa's Freedreno) | OpenGL ES 3 | Not tried |

## Adding one

A profile may choose options, compiler flags and sizes of caches. It may not change what other chips get. Where the engine can see at run time what the chip has, it should, rather than needing a profile.

A chip counts as supported when somebody has run `arm32/test/no-c-loop.sh` and a part of the tests on a real one. Until then the table says "not tried".
