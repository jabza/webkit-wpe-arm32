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

// The stack of a suspended call is in the heap. What only it holds stays alive, and doesn't when nobody can let the call go on.

const nextJob = () => new Promise((resolve) => setTimeout(resolve, 0));

async function testObjectsHeldByStack() {
    const wat = `
    (module
      (import "env" "wait" (func $wait (param externref) (result externref)))
      (import "env" "same" (func $same (param externref externref) (result i32)))
      (func $f (export "f") (param $object externref) (param $depth i32) (result i32)
        (local $answer externref)
        (if (local.get $depth) (then
          (return (call $f (local.get $object) (i32.sub (local.get $depth) (i32.const 1))))))
        (local.set $answer (call $wait (local.get $object)))
        (call $same (local.get $object) (local.get $answer))
      )
    )`;
    const suspended = [];
    const instance = await instantiate(wat, {
        env: {
            wait: new WebAssembly.Suspending((object) => new Promise((resolve) => suspended.push({ object: new WeakRef(object), resolve }))),
            same: (object, answer) => object.index === answer.index && object.text === `text ${answer.index}` ? 1 : 0
        }
    }, { reference_types: true });
    const f = WebAssembly.promising(instance.exports.f);

    const results = [];
    for (let index = 0; index < 300; ++index)
        results.push(f({ index, text: `text ${index}` }, index % 20));
    for (let round = 0; round < 6; ++round) {
        await nextJob();
        fullGC();
        for (let i = 0; i < 20000; ++i)
            ({ index: -i, text: `garbage ${i}` });
    }
    suspended.forEach(({ object, resolve }, index) => {
        assert.eq(object.deref()?.index, index);
        resolve({ index });
        if (!(index % 50))
            edenGC();
    });
    for (const result of results)
        assert.eq(await result, 1);
}

async function testSuspendedInLoop() {
    const wat = `
    (module
      (import "env" "wait" (func $wait (param i32 i64) (result i64)))
      (func $loop (param $count i32) (result i64)
        (local $i i32) (local $sum i64) (local $half f64)
        (loop $again
          (local.set $sum (i64.add (i64.mul (local.get $sum) (i64.const 31)) (call $wait (local.get $i) (local.get $sum))))
          (local.set $half (f64.add (local.get $half) (f64.const 0.5)))
          (br_if $again (i32.lt_u (local.tee $i (i32.add (local.get $i) (i32.const 1))) (local.get $count))))
        (i64.add (local.get $sum) (i64.trunc_f64_s (local.get $half)))
      )
      (func (export "f") (param i32) (result i64) (i64.add (call $loop (local.get 0)) (i64.const 1)))
    )`;
    let calls = 0;
    const instance = await instantiate(wat, {
        env: {
            wait: new WebAssembly.Suspending((i, sum) => {
                if (!(++calls % 97))
                    gc();
                return Promise.resolve(sum ^ BigInt(i));
            })
        }
    });
    const f = WebAssembly.promising(instance.exports.f);
    const expected = (count) => {
        let sum = 0n;
        for (let i = 0; i < count; ++i)
            sum = BigInt.asIntN(64, sum * 31n + (sum ^ BigInt(i)));
        return BigInt.asIntN(64, sum + BigInt(count >> 1) + 1n);
    };
    const results = [];
    for (let i = 0; i < 50; ++i)
        results.push(f(i + 50));
    for (let i = 0; i < 50; ++i)
        assert.eq(await results[i], expected(i + 50));
}

// Most of these calls never go on. Some of them are garbage, some are still suspended when the VM is destroyed.
async function testAbandoned() {
    const wat = `
    (module
      (import "env" "wait" (func $wait (result i32)))
      (func $f (export "f") (param $depth i32) (result i32)
        (if (result i32) (local.get $depth)
          (then (call $f (i32.sub (local.get $depth) (i32.const 1))))
          (else (call $wait)))
      )
    )`;
    globalThis.suspended = [];
    const instance = await instantiate(wat, {
        env: {
            wait: new WebAssembly.Suspending(() => new Promise((resolve) => suspended.push(resolve)))
        }
    });
    const f = WebAssembly.promising(instance.exports.f);
    for (let round = 0; round < 10; ++round) {
        for (let i = 0; i < 1000; ++i)
            f(i % 30);
        if (round < 9)
            suspended.length = 0;
        await nextJob();
    }
    fullGC();
    assert.eq(suspended.length, 1000);
}

asyncTestStart(1);
(async function() {
    await testObjectsHeldByStack();
    await testSuspendedInLoop();
    await testAbandoned();
})().then(asyncTestPassed, (error) => {
    print(error, error.stack);
    $vm.abort();
});
