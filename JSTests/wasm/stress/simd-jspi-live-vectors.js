//@ requireOptions("--useWasmSIMD=1", "--useJSPI=1")
//@ skip if !$isSIMDPlatform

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

// Load more than the eight vector registers. The import replaces the source
// bytes on each wait. A reload after suspension cannot satisfy this check.
async function test() {
    const count = 12;
    const each = f => Array.from({ length: count }, (_, i) => f(i)).join("\n");
    const wat = `(module
        (import "env" "wait" (func $wait))
        (memory (export "mem") 1)
        (func (export "run")
            ${each(i => "(local $v" + i + " v128)")}
            ${each(i => "(local.set $v" + i + " (v128.load (i32.const " + (16 * i) + ")))")}
            (call $wait)
            (call $wait)
            ${each(i => "(v128.store (i32.const " + (512 + 16 * i) + ") (local.get $v" + i + "))")}
        )
    )`;
    let waits = 0;
    let bytes;
    const wait = new WebAssembly.Suspending(async () => {
        ++waits;
        bytes.fill(0, 0, 16 * count);
        await Promise.resolve();
    });
    const instance = await instantiate(wat, { env: { wait } }, { simd: true });
    bytes = new Uint8Array(instance.exports.mem.buffer);
    const run = WebAssembly.promising(instance.exports.run);
    for (let round = 0; round < 8; ++round) {
        const expected = Uint8Array.from({ length: 16 * count }, (_, i) => 1 + (i * 37 + round * 23) % 255);
        bytes.set(expected);
        bytes.fill(0, 512, 512 + expected.length);
        await run();
        assert.eq(waits, (round + 1) * 2);
        for (let i = 0; i < expected.length; ++i)
            assert.eq(bytes[512 + i], expected[i]);
    }
}

asyncTestStart(1);
test().then(asyncTestPassed, (error) => {
    print(error, error.stack);
    $vm.abort();
});
