# Unofficial WebKit WPE fork optimised for ARM32 platforms

An unofficial fork of [WPE WebKit](https://wpewebkit.org), the version of WebKit made for embedded devices, optimised for 32-bit ARM chips. It aims to be the fastest and most complete web engine these chips can run.

WPE WebKit 2.54 switched the JavaScript compilers off on 32-bit ARM and removed WebAssembly there. What's left is an interpreter. From 2.56 on, the 32-bit code is gone. Many devices still have such a chip, so this fork keeps them on a current WPE, with every modern feature a small chip can carry.

**Only WPE, only 32-bit ARM.** Most of the code for Safari, WebKitGTK, Windows and PlayStation is left out; what an official WPE release still carries of it is here too. For those, and for 64-bit, use [WebKit itself](https://github.com/WebKit/WebKit).

This project isn't connected with Apple, Igalia or the WebKit project. Please don't report its bugs to them.

## State

Based on WPE WebKit 2.54.6 and the six fixes that followed until 28 December 2026. **Tested in an emulator, not on a real chip yet.**

| | WPE 2.54 as released | Here |
|---|---|---|
| JavaScript compilers (Baseline and DFG) | Off | **Work** |
| Compiler for regular expressions | Off | **Works.** 2.52 didn't have it on 32-bit either |
| WebAssembly, compiled | Removed | **Works**, and passes the official tests, except those for SIMD, which weren't run |
| Compiler for CSS selectors | Off | **Works**, on chips that can divide |
| WebAssembly SIMD | No | Being designed |
| WebAssembly JSPI | No | Being designed |
| The whole browser engine | | An earlier state was built and starts in the emulator. Today's hasn't been built as a whole yet. Real pages are next |

**Speed:** JavaScript needs 36 to 40 % fewer instructions than in 2.52, the last release with these compilers on. That is counted over some 80 programs on an emulated Cortex-A7, not timed on a chip. See [tests and speed](arm32/docs/TESTS.md).

## Which chips

Any ARMv7 chip with NEON and hard float should do. So far everything was built for the Cortex-A7.

| Chip | State |
|---|---|
| Cortex-A7 | Built for it, tested in an emulator |
| Other ARMv7 chips with NEON, or a Cortex-A53 in 32-bit mode | Not tried |
| Cortex-A5, A8 and A9 | Not tried. They go without compiled CSS selectors and without compiling in the background |
| Mali-400 graphics (OpenGL ES 2, WebGL 1) | Not tried on the chip. Runs with a software driver limited to OpenGL ES 2 |
| Adreno 300 graphics (OpenGL ES 3) | Not tried. Help is welcome |
| Without NEON, or where programs pass numbers the soft-float way (`softfp`), as with Android's own C library | Not supported |

Tuning for one chip goes into its [profile](arm32/profiles), so it can't slow down the others.

## Get it

To build it, the history isn't needed:

    git clone --depth 1 https://github.com/jabza/webkit-wpe-arm32

To work on it, it is:

    git clone --filter=blob:none https://github.com/jabza/webkit-wpe-arm32

For a product, don't build from the tip of `main`: [CONTRIBUTING.md](CONTRIBUTING.md#which-state-to-build-a-product-from) says which state to take.

**The whole engine** builds like any WPE WebKit, for example with Buildroot or Yocto, with this source in place of the official one. Add the two profiles:

    cmake -G Ninja -DPORT=WPE -C arm32/profiles/arm32.cmake -C arm32/profiles/small.cmake -DCMAKE_TOOLCHAIN_FILE=yours.cmake ...

- `arm32.cmake` switches the compilers on, and makes CMake stop if one of them stays off. Otherwise you'd only notice by it being slow.
- `small.cmake` is optional. It leaves out what a small device rarely needs.
- The [profiles](arm32/profiles) also say which compiler options suit which chip.

**Only the JavaScript engine** is the quickest way to try a change, on any PC. This needs Ubuntu or Debian with clang 18, lld, CMake, Ninja, Ruby, `g++-arm-linux-gnueabihf` and `qemu-user`:

    arm32/test/make-sysroot.sh          # fetches ICU for ARM. The first time it may say what to set up
    arm32/test/build.sh
    arm32/test/jsc.sh -e 'print("hello from ARM")'
    arm32/test/no-c-loop.sh jsc arm32/test/jsc.sh    # proves that it's compiled code

## How it's arranged

| Branch | What's on it |
|---|---|
| `main` | WPE WebKit with our changes, each an ordinary commit. **Work happens here** |
| `upstream` | WPE WebKit as it came, unchanged, one commit for each state we took over |

Our own files are in [`arm32`](arm32). Everything else is WPE's source: the files of an official release, and WebKit's tests for JavaScript. `arm32/fetch.sh` brings anything else out of WebKit's tree when you need it, such as the page tests.

- [What we changed](arm32/docs/CHANGES.md)
- [Tests and speed](arm32/docs/TESTS.md)
- [What broke 32-bit in March 2026](arm32/docs/BREAKAGE.md)

## Working together

Every device with a 32-bit ARM chip is welcome. The first user is [OX62](https://github.com/jabza/OX62), a system for a small radio. [CONTRIBUTING.md](CONTRIBUTING.md) has the few rules, and says who works on what and what is free to take.

## Licence

WebKit's own licences: BSD for most files, LGPL 2 or 2.1 or later for the rest, a few others. What's in `arm32` is MIT. [LICENSE.md](LICENSE.md) says which is which.
