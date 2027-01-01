# Working together

This is for WPE WebKit on 32-bit ARM. Changes for WebKitGTK, Safari, Windows or 64-bit belong in [WebKit itself](https://github.com/WebKit/WebKit).

Open an issue to say what you're working on, so that two people don't do the same thing. Then send a pull request to `main`.

**If you can write here yourself:**

- A small change that's tested may go straight to `main`. Pull first, and put your commits on top.
- Anything larger, or not finished, goes on a branch of its own, such as `simd` or `adreno-300`.
- Never force-push `main` or `upstream`. Others build on them.
- `main` always builds. If you broke it, mend it or take your change back first.

## Changes

1. **One change, one commit.** The message says what was wrong, why this mends it, and how you know.
2. **A test comes with it.** It fails without the change and passes with it. Engine tests go into `JSTests`, tools into `arm32/test`.
3. **Say where you ran it**: on which chip, or in an emulator. Say so too if you didn't run something. Counted instructions aren't seconds.
4. **Keep the change small.** Every line that differs from WebKit has to be carried into the next version. So don't tidy up or reformat WebKit's files.
5. **Leave 64-bit as it is.** Put what only concerns 32-bit behind `USE(JSVALUE32_64)` or `CPU(ARM_THUMB2)`.
6. **Take over, don't copy.** A fix from WebKit or another project keeps its author, and the commit says where it's from.

## Devices and chips

- Nothing here is made for one product. Screens, buttons, sandboxes and drivers belong in the product's own project.
- Tuning for one chip goes into [arm32/profiles](arm32/profiles), and mustn't make another chip slower.
- A chip counts as supported when somebody runs the tests on a real one.
- When sharing a result in [the test notes](arm32/docs/TESTS.md), give the tested commit, profile and toolchain. Say separately what passed in the shell, in a full browser and on the device. A site can still fail even when the engine tests pass. Leave out account and device identifiers.

## Licence of what you send

A change to an existing file has that file's licence. A new file inside the engine is BSD 2-Clause, as WebKit asks for, so that they could take it too. What's in `arm32` is MIT.

## Security

If the hole is in WebKit itself, tell security@webkit.org first, and don't open an issue here.

## A new version of WPE WebKit

    arm32/upstream.sh COMMIT 2.54.7     # puts WPE's state onto `upstream`
    git merge --no-commit upstream      # on main
    git add arm32/UPSTREAM && git commit
    arm32/test/build.sh && arm32/test/no-c-loop.sh jsc arm32/test/jsc.sh
    arm32/test/tests.py stress && arm32/test/tests.py wasm
