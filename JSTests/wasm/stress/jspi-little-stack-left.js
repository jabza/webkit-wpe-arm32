//@ requireOptions("--useJSPI=1")

/*
 * Copyright (C) 2027 The webkit-wpe-arm32 contributors
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE CONTRIBUTORS ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
 * THE POSSIBILITY OF SUCH DAMAGE.
 */

import { instantiate } from "../wabt-wrapper.js"
import * as assert from "../assert.js"

// A call is suspended deep in the stack, and goes on where less of it is left. That gives the right result or a RangeError.

const wat = `
(module
  (import "env" "wait" (func $wait (param i32) (result i32)))
  (func $f (export "f") (param $depth i32) (param $value i32) (result i32)
    (local $seven i32)
    (local.set $seven (i32.mul (local.get $value) (i32.const 7)))
    (if (result i32) (local.get $depth)
      (then (i32.add (call $f (i32.sub (local.get $depth) (i32.const 1)) (i32.add (local.get $value) (i32.const 1))) (local.get $seven)))
      (else (i32.add (call $wait (local.get $value)) (local.get $seven))))
  )
)`;

function expected(depth, value) {
    let sum = 1;
    for (let i = 0; i <= depth; ++i)
        sum += 7 * (value + i);
    return sum;
}

async function test() {
    let suspended = [];
    const instance = await instantiate(wat, {
        env: {
            wait: new WebAssembly.Suspending(() => new Promise((resolve) => suspended.push(resolve)))
        }
    });
    const f = WebAssembly.promising(instance.exports.f);
    const resolveAll = () => {
        suspended.forEach((resolve) => resolve(1));
        suspended = [];
    };

    for (const depth of [500, 1000, 2000]) {
        const result = f(depth, 3);
        resolveAll();
        assert.eq(await result, expected(depth, 3));
    }

    await assert.throwsAsync(f(100000000, 1), RangeError, "Maximum call stack size exceeded.");
    suspended = [];

    // Fills the stack, and lets the suspended calls go on the given number of frames above its end. With fewer than 50 the
    // microtask itself couldn't start. Nobody can catch that error, so the shell would end.
    const recurse = (framesAboveEnd) => {
        let height = 0;
        try {
            height = recurse(framesAboveEnd) + 1;
        } catch { }
        if (height === framesAboveEnd)
            drainMicrotasks();
        return height;
    };
    let right = 0, refused = 0;
    for (let round = 0; round < 40; ++round) {
        for (let i = 0; i < 10; ++i) {
            f(150 * (i + 1), i).then((result) => {
                assert.eq(result, expected(150 * (i + 1), i));
                ++right;
            }, (error) => {
                assert.truthy(error instanceof RangeError, String(error));
                ++refused;
            }).catch((error) => {
                if (error instanceof RangeError)
                    return; // There was no room for the functions above either.
                print(error, error.stack);
                $vm.abort();
            });
        }
        resolveAll();
        recurse(50 + round * round);
        await new Promise((resolve) => setTimeout(resolve, 0));
    }
    assert.truthy(right, "some should go on");
    assert.truthy(refused, "some should find too little stack");

    // The VM is as good as new.
    const result = f(1000, 3);
    resolveAll();
    assert.eq(await result, expected(1000, 3));
}

asyncTestStart(1);
test().then(asyncTestPassed, (error) => {
    print(error, error.stack);
    $vm.abort();
});
