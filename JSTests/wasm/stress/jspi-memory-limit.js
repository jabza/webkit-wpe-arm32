//@ skip if $addressBits != 32
//@ requireOptions("--useJSPI=1", "--maxEvacuatedStackUsage=1000000")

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

// On 32-bit the stacks of all suspended calls together may take Options::maxEvacuatedStackUsage(). One more call gets a
// RangeError before its import runs. Calls that go on, fail or are garbage give their share back.

const wat = `
(module
  (import "env" "wait" (func $wait (result i32)))
  (func $f (export "f") (param $depth i32) (result i32)
    (if (result i32) (local.get $depth)
      (then (i32.add (call $f (i32.sub (local.get $depth) (i32.const 1))) (i32.const 1)))
      (else (call $wait)))
  )
  (func (export "catching") (param $depth i32) (result i32)
    (try (result i32) (do (call $f (local.get $depth))) (catch_all (i32.const -1)))
  )
)`;

const depth = 10;
let suspended = [];
let importCalls = 0;
let reenter = false;
let nested;
let fail = false;

const instance = await instantiate(wat, {
    env: {
        wait: new WebAssembly.Suspending(() => {
            ++importCalls;
            if (fail)
                throw new Error("import failed");
            if (reenter) {
                reenter = false;
                nested = f(depth);
            }
            return new Promise((resolve, reject) => suspended.push({ resolve, reject }));
        })
    }
}, { exceptions: true });
const f = WebAssembly.promising(instance.exports.f);
const catching = WebAssembly.promising(instance.exports.catching);

// Suspends calls until one is refused. Returns the promises of those that weren't.
async function fill() {
    const results = [];
    for (;;) {
        const before = importCalls;
        const result = f(depth);
        if (importCalls === before) {
            await assert.throwsAsync(result, RangeError, "Too many suspended WebAssembly calls");
            return results;
        }
        results.push(result);
        assert.truthy(results.length < 10000, "there should be a limit");
    }
}

async function test() {
    const results = await fill();
    const limit = results.length;
    assert.truthy(limit > 50, `${limit} calls are too few`);

    // As long as they wait there is no room, and Wasm can catch the error.
    for (let i = 0; i < 20; ++i) {
        await assert.throwsAsync(f(depth), RangeError, "Too many suspended WebAssembly calls");
        assert.eq(await catching(depth), -1);
    }
    assert.eq(importCalls, limit);

    // One goes on, and there is room for one.
    suspended.shift().resolve(7);
    assert.eq(await results.shift(), 7 + depth);
    // An exception from the import releases the reservation even before a slice exists.
    fail = true;
    await assert.throwsAsync(f(depth), Error, "import failed");
    fail = false;
    assert.eq(importCalls, limit + 1);

    // The import synchronously re-enters promising Wasm. The last slot already
    // belongs to the outer call even though that call hasn't suspended yet.
    reenter = true;
    results.push(f(depth));
    assert.eq(importCalls, limit + 2);
    await assert.throwsAsync(nested, RangeError, "Too many suspended WebAssembly calls");
    nested = undefined;

    // All of them end, one half with an error.
    suspended.forEach(({ resolve, reject }, i) => i % 2 ? resolve(i) : reject(i));
    for (let i = 0; i < limit; ++i) {
        let result;
        try {
            result = await results[i];
        } catch (error) {
            result = error + depth;
        }
        assert.eq(result, i + depth);
    }
    suspended = [];
    results.length = 0;
    assert.truthy(Math.abs((await fill()).length - limit) <= 1, "all of the memory should be free again");

    // Nobody can let these go on anymore. The collector finds them when the limit is reached: thirty times the limit in all.
    for (let i = 0; i < 30 * limit; ++i) {
        if (!(i % 20)) {
            suspended = [];
            await new Promise((resolve) => setTimeout(resolve, 0));
        }
        f(depth).catch((error) => {
            print(error, `at ${i}, ${limit} at once`);
            $vm.abort();
        });
    }
}

asyncTestStart(1);
test().then(asyncTestPassed, (error) => {
    print(error, error.stack);
    $vm.abort();
});
