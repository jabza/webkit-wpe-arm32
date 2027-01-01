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

// Use the same Wasm function both to suspend and to run microtasks with part of the stack in use.
const wat = `
(module
  (import "env" "wait" (func $wait (result i32)))
  (import "env" "drain" (func $drain))
  (global $level (export "level") (mut i32) (i32.const 0))
  (func $f (export "f") (param $depth i32) (param $value i32) (param $draining i32) (result i32)
    (local $seven i32)
    (global.set $level (local.get $value))
    (local.set $seven (i32.mul (local.get $value) (i32.const 7)))
    (if (result i32) (local.get $depth)
      (then
        (i32.add
          (call $f (i32.sub (local.get $depth) (i32.const 1)) (i32.add (local.get $value) (i32.const 1)) (local.get $draining))
          (local.get $seven)))
      (else
        (if (result i32) (local.get $draining)
          (then (call $drain) (i32.const 1))
          (else (call $wait)))
        (i32.add (local.get $seven))))
  )
)`;

function expected(depth, value) {
    let sum = 1;
    for (let i = 0; i <= depth; ++i)
        sum += 7 * (value + i);
    return sum | 0; // Wasm adds in i32 even with a large stack.
}

async function test() {
    const suspended = [];
    const instance = await instantiate(wat, {
        env: {
            wait: new WebAssembly.Suspending(() => new Promise((resolve, reject) => suspended.push({ resolve, reject }))),
            drain: drainMicrotasks
        }
    });
    const f = WebAssembly.promising(instance.exports.f);
    const overflow = "Maximum call stack size exceeded.";
    const reason = new Error("rejected");

    // Measure the available stack in frames. A call two thirds that deep fits by itself but two together cannot.
    await assert.throwsAsync(f(100000000, 0, 0), RangeError, overflow);
    assert.eq(suspended.length, 0);
    const depth = Math.floor(instance.exports.level.value * 2 / 3);
    assert.truthy(depth > 0);

    // Run both handlers with room to resume, without it, and with room again after the overflow.
    const shallow = Math.floor(depth / 4);
    for (const drainDepth of [shallow, depth, shallow]) {
        const results = Promise.allSettled([f(depth, 3, 0), f(depth, 4, 0)]);
        assert.eq(suspended.length, 2);
        suspended[0].resolve(1);
        suspended[1].reject(reason);
        suspended.length = 0;
        assert.eq(instance.exports.f(drainDepth, 0, 1), expected(drainDepth, 0));

        const [first, second] = await results;
        if (drainDepth === depth) {
            for (const result of [first, second]) {
                assert.eq(result.status, "rejected");
                assert.truthy(result.reason instanceof RangeError);
                assert.eq(result.reason.message, overflow);
            }
        } else {
            assert.eq(first.status, "fulfilled");
            assert.eq(first.value, expected(depth, 3));
            assert.eq(second.status, "rejected");
            assert.eq(second.reason, reason);
        }
    }
}

asyncTestStart(1);
test().then(asyncTestPassed, (error) => {
    print(error, error.stack);
    $vm.abort();
});
