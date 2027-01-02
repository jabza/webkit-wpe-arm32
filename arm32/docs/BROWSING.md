# A browser that was compiled with what it does

A page uses about a fifth of WebKit's functions, and a few of those for most of its
time. [browsing.cmake](../profiles/browsing.cmake) tells clang which ones, from visits
to real pages. clang then spends its effort and space there, and the linker puts that
code together. So less of the library has to be read and kept in memory.

It's an addition for a browser, not for the JSCOnly shell. Nothing about it is tied to
one chip or product, and no page behaves differently.

## Use it

clang 20, and for the most part only clang 20: another version reads the counts, but
may drop those of functions that it splits up differently. Pass the file after the chip's:

    cmake … -C arm32/profiles/msm8905.cmake -C arm32/profiles/browsing.cmake

Link with `-Wl,-z,keep-text-section-prefix`, as [buildroot-clang.cmake](../profiles/buildroot-clang.cmake)
does. It keeps the code of busy, other and never seen functions apart.

The folder of your build doesn't matter: with a profile, WebKitCommon.cmake has clang name
static functions by their file alone. Otherwise one in seven wouldn't be found.

A function that has changed since the recording is compiled as without it, and clang
warns about that (`hash mismatch`). Record again when a new version of WPE has changed
many, or when the warnings fill the screen.

## What it brings

Counted in QEMU as a Cortex-A7, 2 January 2027: 51c20bcb without the file, and 2ddcef28
with it, clang 20 and OpenFlip's settings both times. What changed between the two concerns
only the network process. Millions of instructions of the page's process:

| Page | Without | With it |
|---|---|---|
| A copy of a Wikipedia article on a local server | 2,669 | 2,413, 10% less |
| OpenStreetMap, moved and zoomed | 2,761 | 2,523, 9% less |
| A long list of cards, scrolled | 982 | 968, 1% less |

| Library | Without | With it |
|---|---|---|
| File | 52.0 MB | 53.1 MB |
| In memory for that article, page's process | 37.0 MiB | 27.8 MiB |
| The same, network process | 13.6 MiB | 14.2 MiB |
| The same, the browser itself | 17.1 MiB | 17.7 MiB |

Memory is what the process had mapped after 15 seconds, from an empty file cache. Our
test page for drawing gave the same picture, byte for byte, and both kinds of film played.
Counted instructions aren't seconds, and no phone has run this yet.

The shell of the same build passed a sample of the engine's tests (every 50th of `stress`
and `wasm`: 255 of 255) and the 122 for SIMD, as eager and default, in QEMU.

## What was visited

In the emulated phone, with its keys, at 240 x 292: OpenStreetMap's map and a route, two
Wikipedia articles, Uber's first page, the front pages of the BBC and The Guardian, BBC
Weather, a search on gov.uk, YouTube's results, both kinds of film, and our own pages for
[speed, effects and SIMD](https://github.com/jabza/openflip/tree/main/tests/web). Each was
opened, scrolled and partly clicked, once drawn by the processor and once by the GPU.
Nobody signed in anywhere. The file holds function names and counts, no addresses and no
content of a page.

## Record it again

1. Configure a second folder with the same compiler and settings and
   `-DENABLE_LLVM_PROFILE_GENERATION=ON`, and build it. It's three times as large, and slow.
2. Run the browser with `LLVM_PROFILE_FILE=/somewhere/%p.profraw` in the environment. The
   sandbox must let all processes write there. Visit the pages. Then send SIGTERM to the
   page's and the network's process, which write their counts on it, and close the browser.
3. Merge them with the same clang's tool, and pack them:

       llvm-profdata-20 merge -o browsing.profdata /somewhere/*.profraw
       tar -cJf arm32/profiles/browsing.tar.xz browsing.profdata

4. Count or time both builds on a page that you didn't record.
