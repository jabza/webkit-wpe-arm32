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

// Values of every kind are alive while a call is suspended, more of them than there are registers. They have to be
// what they were when it goes on, and so do the arguments and results that the import passes on the stack.

const range = (count, f) => Array.from({ length: count }, (_, i) => f(i));
const kinds = ["i32", "f64", "i64", "f32", "externref"];

const isReference = (i) => kinds[i % kinds.length] === "externref";
const signature = (count) => range(count, (i) => kinds[i % kinds.length]).join(" ");
const locals = (count) => range(count, (i) => `(local.get ${i})`).join(" ");

function argument(i, seed) {
    switch (kinds[i % kinds.length]) {
    case "i32":
        return seed * 1000 + i;
    case "f64":
        return seed * 1e100 + i / 3;
    case "i64":
        return (BigInt(seed + 1) << 40n) + BigInt(i);
    case "f32":
        return Math.fround(seed + i / 8);
    case "externref":
        return { seed, i };
    }
}

function answer(value) {
    switch (typeof value) {
    case "object":
        return value;
    case "bigint":
        return -value;
    }
    return -1 - value;
}

async function test(count, calls) {
    // $outer keeps its parameters over the call, and returns them together with what came back.
    const wat = `
    (module
      (type $all (func (param ${signature(count)}) (result ${signature(count)})))
      (import "env" "wait" (func $wait (type $all)))
      (func $inner (type $all)
        (call $wait ${locals(count)})
      )
      (func (export "outer") (param ${signature(count)}) (result ${signature(count)} ${signature(count)})
        ${locals(count)}
        (call $inner ${locals(count)})
      )
    )`;

    const suspended = [];
    const instance = await instantiate(wat, {
        env: {
            wait: new WebAssembly.Suspending((...values) => new Promise((resolve) => suspended.push({ values, resolve })))
        }
    }, { multi_value: true, reference_types: true });
    const outer = WebAssembly.promising(instance.exports.outer);

    const inputs = range(calls, (call) => range(count, (i) => argument(i, call)));
    const results = inputs.map((values) => outer(...values));
    assert.eq(suspended.length, calls);

    for (let call = calls; call--;) {
        const { values, resolve } = suspended[call];
        assert.eq(values.length, count);
        values.forEach((value, i) => assert.eq(value, inputs[call][i], `argument ${i} of ${count}`));
        resolve(values.map(answer));
        gc();
    }

    for (let call = 0; call < calls; ++call) {
        const result = await results[call];
        assert.eq(result.length, 2 * count);
        for (let i = 0; i < count; ++i) {
            assert.eq(result[i], inputs[call][i], `local ${i} of ${count}`);
            assert.eq(result[count + i], answer(inputs[call][i]), `result ${i} of ${count}`);
        }
    }
}

asyncTestStart(1);
(async function() {
    for (const count of [1, 2, 3, 5, 9, 17, 60, 200])
        await test(count, 20);
})().then(asyncTestPassed, (error) => {
    print(error, error.stack);
    $vm.abort();
});
