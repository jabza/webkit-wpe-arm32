# WebKit WPE for 32-bit ARM

An unofficial fork of [WPE WebKit](https://wpewebkit.org), optimised for 32-bit ARM chips. It aims to be the fastest and most complete web engine these chips can run.

WebKit 2.54 switched the JavaScript compilers off on 32-bit ARM and removed WebAssembly there. What's left is an interpreter. From 2.56 on, the 32-bit code is gone. Many devices still have such a chip, so this fork keeps them on a current WebKit, with every modern feature a small chip can carry.

This project isn't connected with Apple, Igalia or the WebKit project. Please don't report its bugs to them.

## State

Based on WPE WebKit 2.54.6 and four later fixes. **Tested in an emulator, not on a real chip yet.**

| | 2.54 as released | Here |
|---|---|---|
| JavaScript compilers (Baseline and DFG) | Off | **Work** |
| Compiler for regular expressions | Off | **Works.** 2.52 didn't have it on 32-bit either |
| WebAssembly, compiled | Removed | **Works**, and passes the official test suite |
| Compiler for CSS selectors | Off | **Works** |
| WebAssembly SIMD | No | Being designed |
| WebAssembly JSPI | No | Being designed |
| The whole browser engine on a real page | | Starts in the emulator. Real pages are next |

**Speed:** JavaScript needs 36 to 40 % fewer instructions than in 2.52, the last release with these compilers on. That is counted over 82 programs on an emulated Cortex-A7, not timed on a chip. See [tests and speed](arm32/docs/TESTS.md).

## Which chips

Any ARMv7 chip with NEON and hard float should do. So far everything was built for the Cortex-A7.

| Chip | State |
|---|---|
| Cortex-A7 | Built for it, tested in an emulator |
| Other ARMv7 chips with NEON, or a Cortex-A53 in 32-bit mode | Not tried. Set `CPU` |
| Mali-400 graphics (OpenGL ES 2, WebGL 1) | Being measured |
| Adreno 300 graphics (OpenGL ES 3) | Nobody has tried. Help is welcome |
| Without NEON, or with soft float | Not supported |

Tuning for one chip goes into its [profile](arm32/profiles), so it can't slow down the others.

## Get it

The full history isn't needed:

    git clone --depth 1 https://github.com/jabza/webkit-wpe-arm32
    cd webkit-wpe-arm32

**Only the JavaScript engine**, the quickest way to try something. This needs Ubuntu or Debian with clang 18, lld, CMake, Ninja, Ruby, `g++-arm-linux-gnueabihf` and `qemu-user`:

    arm32/test/make-sysroot.sh          # fetches ICU for ARM
    arm32/test/build.sh                 # about 1,000 files
    arm32/test/jsc.sh -e 'print("hello from ARM")'
    arm32/test/no-c-loop.sh jsc arm32/test/jsc.sh    # proves that it's compiled code

**The whole engine** builds like any WPE WebKit, for example with Buildroot or Yocto, with this source in place of the official one. Add these options:

    cmake -G Ninja -DPORT=WPE -C arm32/profiles/arm32.cmake -C arm32/profiles/small.cmake -DCMAKE_TOOLCHAIN_FILE=yours.cmake ...

`arm32.cmake` switches the compilers on and stops the build if one of them stays off. Otherwise you'd only notice by it being slow. `small.cmake` is optional and leaves out what a small device rarely needs. The [profiles](arm32/profiles) say which compiler options suit which chip.

## How it's arranged

| Branch | What's on it |
|---|---|
| `upstream` | WebKit's own source, unchanged, one commit for each state we took over |
| `main` | `upstream` and our changes, each an ordinary commit |

Our own files are in [`arm32`](arm32). Everything else is WebKit's source, with our changes in it. WebKit's own page tests, benchmarks and the parts only Apple needs are left out, which saves about 400,000 files. `arm32/fetch.sh` brings any of them back.

- [What we changed](arm32/docs/CHANGES.md)
- [Tests and speed](arm32/docs/TESTS.md)
- [What broke 32-bit in March 2026](arm32/docs/BREAKAGE.md)
- [WebKit's own read-me](ReadMe-WebKit.md)

## Working together

Every device with a 32-bit ARM chip is welcome. Its first user is [OX62](https://github.com/jabza/OX62), a system for a small radio. [CONTRIBUTING.md](CONTRIBUTING.md) has the few rules.

| Being worked on | Free to take |
|---|---|
| WebAssembly SIMD and JSPI | A profile for Adreno 300 |
| Real pages: speed, memory, smoothness | Cortex-A53 in 32-bit mode |
| Mali-400 | Chips with less than 512 MB |
| | Anything you can test on a real chip |

## Licence

WebKit's own licences: BSD for most files, LGPL 2.1 or later for the rest. What's in `arm32` is MIT. [LICENSE.md](LICENSE.md) says which is which.
