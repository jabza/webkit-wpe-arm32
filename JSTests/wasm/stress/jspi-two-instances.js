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

// The suspended stack has frames of two instances, each with its own memory. One memory and one table grow meanwhile.
async function testMemoryGrowsMeanwhile() {
    const inner = await instantiate(`
    (module
      (import "env" "wait" (func $wait (param i32) (result i32)))
      (memory (export "memory") 1 100)
      (table (export "table") 2 200 funcref)
      (func (export "f") (param i32) (result i32)
        (i32.store (i32.const 0) (local.get 0))
        (drop (call $wait (local.get 0)))
        (i32.store (i32.const 65536) (i32.const 9))
        (i32.add (i32.load (i32.const 0)) (i32.load (i32.const 65536)))
      )
    )`, {
        env: {
            wait: suspending(async (value) => {
                await 0;
                inner.exports.memory.grow(1);
                inner.exports.table.grow(3);
                return value;
            })
        }
    });
    const outer = await instantiate(`
    (module
      (import "env" "f" (func $f (param i32) (result i32)))
      (memory 1)
      (data (i32.const 8) "\\05\\00\\00\\00")
      (global $global (mut i64) (i64.const 3))
      (func (export "g") (param i32) (result i32)
        (i32.store (i32.const 0) (i32.const 100))
        (global.set $global (i64.const 0x700000000))
        (i32.add
          (call $f (local.get 0))
          (i32.add
            (i32.load (i32.const 0))
            (i32.add (i32.load (i32.const 8)) (i32.wrap_i64 (i64.shr_u (global.get $global) (i64.const 32))))))
      )
    )`, { env: { f: inner.exports.f } });
    const g = WebAssembly.promising(outer.exports.g);
    for (let i = 0; i < 20; ++i)
        assert.eq(await g(i), i + 9 + 100 + 5 + 7);
}

// A tail call into another instance leaves a frame that restores the caller's instance. It's part of the suspended stack.
async function testTailCall() {
    const inner = await instantiate(`
    (module
      (import "env" "wait" (func $wait (param i32) (result i32)))
      (memory 1)
      (func (export "f") (param i32) (result i32) (i32.add (call $wait (local.get 0)) (i32.load (i32.const 0))))
    )`, { env: { wait: suspending((value) => value < 0 ? Promise.reject(new Error("rejected")) : Promise.resolve(value * 2)) } });
    const outer = await instantiate(`
    (module
      (import "env" "f" (func $f (param i32) (result i32)))
      (memory 1)
      (data (i32.const 0) "\\05")
      (func $tail (param i32) (result i32) (return_call $f (local.get 0)))
      (func (export "g") (param i32) (result i32) (i32.add (call $tail (local.get 0)) (i32.load (i32.const 0))))
    )`, { env: { f: inner.exports.f } }, { tail_call: true });
    const g = WebAssembly.promising(outer.exports.g);
    for (let i = 0; i < 20; ++i) {
        assert.eq(await g(i), i * 2 + 5);
        await assert.throwsAsync(g(-1), Error, "rejected");
    }
}

asyncTestStart(1);
(async function() {
    await testMemoryGrowsMeanwhile();
    await testTailCall();
})().then(asyncTestPassed, (error) => {
    print(error, error.stack);
    $vm.abort();
});
