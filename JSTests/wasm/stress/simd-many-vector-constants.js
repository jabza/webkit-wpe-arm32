//@ requireOptions("--useWasmSIMD=1")
//@ skip if !$isSIMDPlatform
// Embedded addresses of early constants must survive growth of the pool.
import { instantiate } from "../wabt-wrapper.js"
import * as assert from "../assert.js"

async function test() {
    const stores = [];
    const expected = [];
    for (let i = 0; i < 1024; ++i) {
        const lanes = [0x12345678 + i, 0x23456789 - i, i, i % 257];
        expected.push(...lanes);
        stores.push(`(v128.store offset=${i * 16} (i32.const 0) (v128.const i32x4 ${lanes.join(" ")}))`);
    }
    const e = (await instantiate(`(module (memory (export "m") 1)
        (func (export "fill") ${stores.join(" ")}))`, {}, { simd: true })).exports;
    e.fill();
    const result = new Int32Array(e.m.buffer);
    for (let i = 0; i < expected.length; ++i)
        assert.eq(result[i], expected[i]);
}
await assert.asyncTest(test());
