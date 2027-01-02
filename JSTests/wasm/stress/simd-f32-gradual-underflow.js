//@ requireOptions("--useWasmSIMD=1")
//@ skip if !$isSIMDPlatform
// Compare bits, including both zero signs. ARMv7 NEON alone flushes subnormals.
import { instantiate } from "../wabt-wrapper.js"
import * as assert from "../assert.js"

async function test() {
    const cases = [
        ["add", 1, 0, 1],
        ["sub", 0x00800001, 0x00800000, 1],
        ["mul", 0x00800000, 0x3f000000, 0x00400000],
        ["min", 0, 0x80000000, 0x80000000],
        ["max", 0x80000000, 0, 0],
        ["pmin", 1, 0, 0],
        ["pmax", 0, 1, 1],
        ["pmin", 0x80000000, 0, 0x80000000],
        ["pmax", 0x80000000, 0, 0x80000000],
        ["gt", 1, 0, -1],
        ["lt", 0x80000001, 0, -1],
        ["eq", 1, 0, 0],
        ["ne", 1, 0, -1],
    ];
    const funcs = [...new Set(cases.map(c => c[0]))].map(op => `
        (func (export "${op}") (param i32 i32)
            (v128.store (i32.const 0)
                (f32x4.${op} (i32x4.splat (local.get 0)) (i32x4.splat (local.get 1)))))`);
    const e = (await instantiate(`(module (memory (export "m") 1) ${funcs.join(" ")})`, {}, { simd: true })).exports;
    const lanes = new Int32Array(e.m.buffer, 0, 4);
    for (let [op, x, y, result] of cases) {
        e[op](x, y);
        for (let lane of lanes)
            assert.eq(lane, result | 0);
    }
}
await assert.asyncTest(test());
