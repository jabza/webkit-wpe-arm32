# Working together

This is for WPE WebKit on 32-bit ARM. Changes for WebKitGTK, Safari, Windows or 64-bit belong in [WebKit itself](https://github.com/WebKit/WebKit).

**Clone it with its history** (a `--depth 1` clone is only good for building):

    git clone --filter=blob:none https://github.com/jabza/webkit-wpe-arm32

**If you can write here yourself:**

- A small change that's tested may go straight to `main`. First `git pull --rebase`, then `git push`.
- Anything larger, or not finished, goes on a branch of its own, such as `simd` or `adreno-300`.
- Never force-push `main` or `upstream`. Others build on them.
- `main` always builds. If you broke it, mend it or take your change back first. Nobody builds for your chip but you, so do that after you pull.

If you can't, open an issue to say what you're working on, then send a pull request to `main`.

## In work

Look here before you start. Each project writes its own lines and takes them out again.

| What | Who |
|---|---|
| SIMD and JSPI for WebAssembly (review fixes, ARM testing and integration) | OpenFlip |
| Drawing on a Mali-400 | OX62 |
| The H.264 decoder without a copy | OX62 |
| Adreno 304 rendering with Freedreno, DMA-BUF import and software fallback | OpenFlip |
| Browser memory pressure and recovery on the 512 MiB Snapdragon 205 | OpenFlip |
| Qualcomm V4L2 decoder discovery and low-resolution playback on MSM8905 | OpenFlip |

Free to take: other Adreno 3xx chips, a Cortex-A53 in 32-bit mode, chips with less than 512 MB, and anything you can test on a real chip.

## Which state to build a product from

Not from the tip of `main`, which moves with every push. Take a tag if there is one. Else take the commit id of a state on `main` whose tests were run, by you or by what [TESTS.md](arm32/docs/TESTS.md) says, and keep that id in your product's own build.

## One engine for everybody

- Nothing here is tied to one kernel version, C library or graphics driver. What needs something newer asks for it while running, and does without where it's missing.
- Each project builds its own copy, and writes its kernel, C library and graphics driver beside its chip in [arm32/profiles](arm32/profiles/README.md#who-builds-for-what).
- Nothing is made for one product. Screens, buttons, sandboxes and drivers belong in the product's own project.
- A change in how the browser behaves, other than a plain repair, gets a switch whose default is WPE's own way. [CHANGES.md](arm32/docs/CHANGES.md) names it.
- Tuning for one chip goes into [arm32/profiles](arm32/profiles), and mustn't make another chip slower.
- A chip counts as supported when somebody runs the tests on a real one.
- When sharing a result in [the test notes](arm32/docs/TESTS.md), give the tested commit, profile and toolchain. Say separately what passed in the shell, in a full browser and on the device. A site can still fail even when the engine tests pass. Leave out account and device identifiers.

## Changes

1. **One change, one commit.** The message says what was wrong, why this mends it, and how you know.
2. **A test comes with it.** It fails without the change and passes with it. Engine tests go into `JSTests`, tools into `arm32/test`.
3. **Say where you ran it**: on which chip, or in an emulator. Say so too if you didn't run something. Counted instructions aren't seconds.
4. **Keep the change small.** Every line that differs from WebKit has to be carried into the next version. So don't tidy up or reformat WebKit's files.
5. **Leave 64-bit as it is.** Put what only concerns 32-bit behind `USE(JSVALUE32_64)` or `CPU(ARM_THUMB2)`.
6. **Take over, don't copy.** A fix from WebKit or another project keeps its author, and the commit says where it's from and under which licence. If that licence wants its text kept, it goes into [LICENSE.md](LICENSE.md).

## Licence of what you send

A change to an existing file has that file's licence. A new file inside the engine is BSD 2-Clause, as WebKit asks for, so that they could take it too. What's in `arm32` is MIT.

## Security

If the hole is in WebKit itself, tell security@webkit.org first, and don't open an issue here.

## A new version of WPE WebKit

One project at a time: write it under "In work" first. It needs a clone with history, as above.

    git ls-remote https://github.com/WebKit/WebKit 'refs/tags/wpewebkit-2.54.7*'    # COMMIT: the line with ^{} if there is one
    git pull --rebase && git switch -c wpe-2.54.7
    arm32/upstream.sh COMMIT 2.54.7     # puts WPE's state onto the branch `upstream`
    git merge --no-commit upstream      # where it conflicts: settle it, then `git add` the file
    git add arm32/UPSTREAM && git commit
    arm32/test/build.sh && arm32/test/no-c-loop.sh jsc arm32/test/jsc.sh
    arm32/test/tests.py stress && arm32/test/tests.py wasm
    git switch main && git pull --rebase && git merge wpe-2.54.7
    git push origin main upstream       # both, or the next one meets the same conflicts again

If the push is refused because `main` moved, `git pull --no-rebase` and push again. Never rebase after this merge: it would be lost, and the conflicts come back.
