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

// Errors that come after a suspended call went on, or from the promise it waited for. They are caught at every depth,
// or not at all. What the catching function had in its locals has to be right.

class JSError extends Error { }

const Throw = 0, Unreachable = 1, CallThrowingImport = 2, OutOfBounds = 3, DivideByZero = 4, NoError = 5, Reject = 6, RejectWithWasmException = 7;

const wat = `
(module
  (import "env" "wait" (func $wait (param i32) (result i32)))
  (import "env" "throwJSError" (func $throwJSError))
  (memory 1)
  (tag $tag (export "tag") (param i32 i64))
  (func $f (export "f") (param $depth i32) (param $catchAt i32) (param $how i32) (result i32)
    (local $long i64) (local $double f64)
    (local.set $long (i64.mul (i64.extend_i32_s (local.get $depth)) (i64.const 0x100000001)))
    (local.set $double (f64.convert_i32_s (local.get $depth)))
    (if (i32.eqz (local.get $depth)) (then
      (drop (call $wait (local.get $how)))
      (if (i32.eq (local.get $how) (i32.const ${Throw})) (then (throw $tag (i32.const 41) (i64.const 0x1234567890))))
      (if (i32.eq (local.get $how) (i32.const ${Unreachable})) (then (unreachable)))
      (if (i32.eq (local.get $how) (i32.const ${CallThrowingImport})) (then (call $throwJSError)))
      (if (i32.eq (local.get $how) (i32.const ${OutOfBounds})) (then (drop (i32.load (i32.const -8)))))
      (if (i32.eq (local.get $how) (i32.const ${DivideByZero})) (then (drop (i32.div_s (i32.const 1) (i32.load (i32.const 0))))))
      (return (i32.const 5))))
    (if (result i32) (i32.eq (local.get $depth) (local.get $catchAt))
      (then
        (try (result i32)
          (do (call $f (i32.sub (local.get $depth) (i32.const 1)) (local.get $catchAt) (local.get $how)))
          (catch $tag
            (drop)
            (i32.add (i32.wrap_i64 (i64.shr_u (local.get $long) (i64.const 32))) (i32.trunc_f64_s (local.get $double)))
            (i32.add)
            (drop (call $wait (i32.const ${NoError}))))
          (catch_all
            (i32.add (i32.wrap_i64 (local.get $long)) (i32.const 1000)))))
      (else
        (i32.add (call $f (i32.sub (local.get $depth) (i32.const 1)) (local.get $catchAt) (local.get $how)) (i32.const 0))))
  )
)`;

async function rejects(promise, errorType) {
    let error;
    try {
        await promise;
    } catch (e) {
        error = e;
    }
    assert.truthy(error instanceof errorType, `${error} should be a ${errorType.name}`);
}

async function test() {
    const instance = await instantiate(wat, {
        env: {
            wait: new WebAssembly.Suspending((how) => {
                if (how === Reject)
                    return Promise.reject(new JSError);
                if (how === RejectWithWasmException)
                    return Promise.reject(new WebAssembly.Exception(instance.exports.tag, [41, 5n]));
                return Promise.resolve(0);
            }),
            throwJSError: () => { throw new JSError; }
        }
    }, { exceptions: true });
    const f = WebAssembly.promising(instance.exports.f);

    for (const depth of [1, 2, 7, 40]) {
        for (const catchAt of [1, Math.ceil(depth / 2), depth]) {
            assert.eq(await f(depth, catchAt, NoError), 5);
            assert.eq(await f(depth, catchAt, Throw), 41 + 2 * catchAt);
            assert.eq(await f(depth, catchAt, RejectWithWasmException), 41 + 2 * catchAt);
            assert.eq(await f(depth, catchAt, CallThrowingImport), 1000 + catchAt);
            assert.eq(await f(depth, catchAt, Reject), 1000 + catchAt);
            for (const trap of [Unreachable, OutOfBounds, DivideByZero]) {
                await rejects(f(depth, catchAt, trap), WebAssembly.RuntimeError);
                gc();
            }
        }
    }
    for (const depth of [0, 1, 30]) {
        await rejects(f(depth, -1, Throw), WebAssembly.Exception);
        await rejects(f(depth, -1, RejectWithWasmException), WebAssembly.Exception);
        await rejects(f(depth, -1, CallThrowingImport), JSError);
        await rejects(f(depth, -1, Reject), JSError);
    }
}

asyncTestStart(1);
test().then(asyncTestPassed, (error) => {
    print(error, error.stack);
    $vm.abort();
});
