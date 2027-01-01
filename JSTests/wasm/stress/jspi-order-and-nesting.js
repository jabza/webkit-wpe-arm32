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

const suspending = (f) => new WebAssembly.Suspending(f);
const promising = (f) => WebAssembly.promising(f);

// A thousand calls are suspended at different depths and go on in another order than they came.
async function testOrder(order) {
    const wat = `
    (module
      (import "env" "wait" (func $wait (param i32) (result i32)))
      (func $descend (export "descend") (param $depth i32) (param $value i32) (result i32)
        (local $seven i32) (local $double f64)
        (local.set $seven (i32.mul (local.get $value) (i32.const 7)))
        (local.set $double (f64.convert_i32_s (local.get $value)))
        (if (result i32) (local.get $depth)
          (then
            (i32.add
              (call $descend (i32.sub (local.get $depth) (i32.const 1)) (i32.add (local.get $value) (i32.const 1)))
              (i32.add (local.get $seven) (i32.trunc_f64_s (local.get $double)))))
          (else
            (i32.add (call $wait (local.get $value)) (local.get $seven))))
      )
    )`;
    const expected = (depth, value) => {
        let sum = (value + depth) * 3 + 7 * (value + depth);
        for (let i = 0; i < depth; ++i)
            sum += 8 * (value + i);
        return sum;
    };

    const suspended = [];
    const instance = await instantiate(wat, {
        env: {
            wait: suspending((value) => new Promise((resolve) => suspended.push(() => resolve(value * 3))))
        }
    });
    const descend = promising(instance.exports.descend);

    const count = 1000;
    const results = [];
    for (let i = 0; i < count; ++i)
        results.push(descend(i % 60, i));
    assert.eq(suspended.length, count);
    for (const i of order([...suspended.keys()])) {
        suspended[i]();
        if (!(i % 100))
            await 0;
    }
    for (let i = 0; i < count; ++i)
        assert.eq(await results[i], expected(i % 60, i));
}

// Wasm calls JavaScript, which starts another promising call. That one is suspended, the outer one goes on, and is
// then suspended itself until the inner one is done.
async function testNested() {
    const wat = `
    (module
      (import "env" "startInner" (func $startInner (param i32) (result i32)))
      (import "env" "wait" (func $wait (param i32) (result i32)))
      (func (export "outer") (param $depth i32) (result i32)
        (local $inner i32)
        (local.set $inner (call $startInner (local.get $depth)))
        (i32.add (i32.mul (call $wait (local.get $depth)) (i32.const 10)) (local.get $inner))
      )
      (func (export "innermost") (param $value i32) (result i32)
        (i32.add (call $wait (i32.const -1)) (local.get $value))
      )
    )`;
    const inner = [];
    const instance = await instantiate(wat, {
        env: {
            startInner: (depth) => {
                inner[depth] = depth ? outer(depth - 1) : innermost(5);
                return depth;
            },
            wait: suspending((depth) => depth === -1 ? Promise.resolve(7) : inner[depth])
        }
    });
    const outer = promising(instance.exports.outer);
    const innermost = promising(instance.exports.innermost);

    let expected = 12;
    for (let depth = 0; depth <= 30; ++depth)
        expected = (expected * 10 + depth) | 0;
    assert.eq(await outer(30), expected);
}

// With JavaScript between the two nothing can be suspended. Wasm can catch that error and be suspended afterwards.
async function testJavaScriptBetween() {
    const wat = `
    (module
      (import "env" "callInner" (func $callInner (result i32)))
      (import "env" "wait" (func $wait (result i32)))
      (func (export "outer") (result i32)
        (i32.add
          (try (result i32) (do (call $callInner)) (catch_all (i32.const 1000)))
          (call $wait))
      )
      (func (export "inner") (result i32) (call $wait))
    )`;
    let errors = 0;
    const instance = await instantiate(wat, {
        env: {
            callInner: () => {
                try {
                    return instance.exports.inner();
                } catch (error) {
                    assert.truthy(error instanceof WebAssembly.SuspendError);
                    ++errors;
                    throw error;
                }
            },
            wait: suspending(() => Promise.resolve(5))
        }
    }, { exceptions: true });
    const outer = promising(instance.exports.outer);
    for (let i = 0; i < 20; ++i)
        assert.eq(await outer(), 1005);
    assert.eq(errors, 20);
}

asyncTestStart(1);
(async function() {
    await testOrder((keys) => keys);
    await testOrder((keys) => keys.reverse());
    await testOrder((keys) => keys.sort((a, b) => a * 7919 % 1000 - b * 7919 % 1000));
    await testNested();
    await testJavaScriptBetween();
})().then(asyncTestPassed, (error) => {
    print(error, error.stack);
    $vm.abort();
});
