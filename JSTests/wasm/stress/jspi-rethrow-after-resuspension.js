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

// A plain JS rejection stays live in the catch while Wasm suspends again.
// If the second wait succeeds, rethrow the original object. If it fails, its error wins.
const wat = `
(module
  (import "env" "fail" (func $fail))
  (import "env" "cleanup" (func $cleanup))
  (func (export "run")
    (try
      (do (call $fail))
      (catch_all
        (call $cleanup)
        (rethrow 0))))
)`;

async function test() {
    const original = new Error("original");
    const replacement = new Error("replacement");
    let cleanupStarted, cleanup;
    const instance = await instantiate(wat, {
        env: {
            fail: new WebAssembly.Suspending(() => Promise.reject(original)),
            cleanup: new WebAssembly.Suspending(() => {
                cleanupStarted.resolve();
                return cleanup.promise;
            })
        }
    }, { exceptions: true });
    const run = WebAssembly.promising(instance.exports.run);

    for (const failCleanup of [false, true]) {
        cleanupStarted = Promise.withResolvers();
        cleanup = Promise.withResolvers();
        const result = run();
        await cleanupStarted.promise;
        if (failCleanup)
            cleanup.reject(replacement);
        else
            cleanup.resolve();
        const expected = failCleanup ? replacement : original;
        assert.eq(await assert.throwsAsync(result, Error, expected.message), expected);
    }
}

asyncTestStart(1);
test().then(asyncTestPassed, (error) => {
    print(error, error.stack);
    $vm.abort();
});
