//@ requireOptions("--useWasmSIMD=1")
//@ skip if !$isSIMDPlatform
// Instructions a compiler may join with the next one: a load with replace_lane behind it, extract_lane with a store behind it, and
// any_true or all_true with a branch behind it. They have to trap, and to leave everything else alone, as the two do one by one.
import { instantiate } from "../wabt-wrapper.js"
import * as assert from "../assert.js"

const lanes = [
    ["i8x16", 16, "i32.load8_u", "i32.store8", "i8x16.extract_lane_u", 1],
    ["i8x16", 16, "i32.load8_s", "i32.store8", "i8x16.extract_lane_s", 1],
    ["i16x8", 8, "i32.load16_u", "i32.store16", "i16x8.extract_lane_u", 2],
    ["i16x8", 8, "i32.load16_s", "i32.store16", "i16x8.extract_lane_s", 2],
    ["i32x4", 4, "i32.load", "i32.store", "i32x4.extract_lane", 4],
    ["f32x4", 4, "f32.load", "f32.store", "f32x4.extract_lane", 4],
    ["i64x2", 2, "i64.load", "i64.store", "i64x2.extract_lane", 8],
    ["f64x2", 2, "f64.load", "f64.store", "f64x2.extract_lane", 8],
    // These look alike, but the sizes don't match.
    ["i32x4", 4, "i32.load8_u", "i32.store8", "i32x4.extract_lane", 1],
    ["i32x4", 4, "i32.load16_s", "i32.store16", "i32x4.extract_lane", 2],
    ["i64x2", 2, "i64.load32_s", "i64.store32", "i64x2.extract_lane", 4],
    ["i16x8", 8, "i32.load", "i32.store", "i16x8.extract_lane_s", 4],
];
const tests = ["v128.any_true", "i8x16.all_true", "i16x8.all_true", "i32x4.all_true", "i64x2.all_true"];

let functions = "";
for (const [i, [shape, count, load, store, extract]] of lanes.entries()) {
    for (const lane of new Set([0, count / 2, count - 1])) {
        functions += `
    (func (export "load${i}_${lane}") (param $p i32)
        (local $v v128)
        (local.set $v (v128.load (i32.const 0)))
        (v128.store offset=16 (i32.const 0) (${shape}.replace_lane ${lane} (local.get $v) (${load} offset=64 (local.get $p))))
        ;; the operand is still the same
        (v128.store offset=32 (i32.const 0) (local.get $v)))
    (func (export "store${i}_${lane}") (param $p i32)
        (${store} offset=64 (local.get $p) (${extract} ${lane} (v128.load (i32.const 0)))))`;
    }
}
for (const [i, test] of tests.entries()) {
    functions += `
    (func (export "test${i}") (result i32)
        (local $v v128) (local $w v128) (local $r i32)
        (local.set $v (v128.load (i32.const 0)))
        (local.set $w (v128.load (i32.const 16)))
        (${test} (local.get $v))
        (if (then (local.set $r (i32.const 1))) (else (local.set $r (i32.const 2))))
        (block $b (br_if $b (${test} (local.get $v))) (local.set $r (i32.or (local.get $r) (i32.const 4))))
        (if (i32.eqz (${test} (local.get $v))) (then (local.set $r (i32.or (local.get $r) (i32.const 8)))))
        (local.set $r (i32.or (local.get $r) (i32.shl (${test} (local.get $v)) (i32.const 4))))
        ;; with a value that goes into the if, and one that goes out of the block with the branch
        (i32.const 0)
        (local.get $w)
        (${test} (local.get $v))
        (if (param v128) (result v128) (then (i32x4.add (local.get $w))) (else (i32x4.sub (local.get $w))))
        (v128.store offset=32)
        (i32.const 0)
        (block $c (result v128)
            (local.get $w)
            (br_if $c (${test} (local.get $v)))
            (drop)
            (local.get $v))
        (v128.store offset=48)
        (local.get $r))`;
}

const wat = `
(module
    (memory (export "memory") 1 1)${functions}
)
`;

async function test() {
    const instance = await instantiate(wat, {}, { simd: true });
    const e = instance.exports, bytes = new Uint8Array(e.memory.buffer), words = new Int32Array(e.memory.buffer);
    const fill = () => {
        for (let i = 0; i < 256; ++i)
            bytes[i] = i * 37 + 129;
    };

    for (let turn = 0; turn < 10; ++turn) {
        for (const [i, [, count, , , , size]] of lanes.entries()) {
            const laneSize = 16 / count, isSigned = i > 8;
            for (const lane of new Set([0, count / 2, count - 1])) {
                for (const pointer of [0, 1, 7]) {
                    fill();
                    const expected = bytes.slice(0, 16), source = bytes.slice(64 + pointer, 64 + pointer + size);
                    const sign = isSigned && source[size - 1] >= 128 ? 255 : 0;
                    for (let k = 0; k < laneSize; ++k)
                        expected[lane * laneSize + k] = k < size ? source[k] : sign;
                    e["load" + i + "_" + lane](pointer);
                    for (let k = 0; k < 16; ++k) {
                        assert.eq(bytes[16 + k], expected[k]);
                        assert.eq(bytes[32 + k], bytes[k]);
                    }

                    fill();
                    const before = bytes.slice(0, 256);
                    e["store" + i + "_" + lane](pointer);
                    const top = before[lane * laneSize + laneSize - 1] >= 128 ? 255 : 0;
                    for (let k = 0; k < 256; ++k) {
                        const at = k - 64 - pointer;
                        assert.eq(bytes[k], at >= 0 && at < size ? at < laneSize ? before[lane * laneSize + at] : top : before[k]);
                    }
                }

                // The last place that is allowed, and the first that isn't.
                const last = 65536 - 64 - size;
                e["load" + i + "_" + lane](last);
                e["store" + i + "_" + lane](last);
                fill();
                const before = bytes.slice(0, 256);
                for (const pointer of [last + 1, 65536, -1, -64, -65]) {
                    assert.throws(() => e["load" + i + "_" + lane](pointer), WebAssembly.RuntimeError, "Out of bounds memory access");
                    assert.throws(() => e["store" + i + "_" + lane](pointer), WebAssembly.RuntimeError, "Out of bounds memory access");
                }
                for (let k = 0; k < 256; ++k)
                    assert.eq(bytes[k], before[k]);
            }
        }

        for (let i = 0; i < tests.length; ++i) {
            const size = [16, 1, 2, 4, 8][i];
            const vectors = [() => 0, () => 1, () => 255, k => k ? 0 : 1, k => k == 15 ? 128 : 0, k => k ? 1 : 0, k => k & 1, k => k & 2, k => k & 4, k => k & 8, k => k >= 8 ? 0 : 3, k => k < 4 || k > 11 ? 9 : 0];
            for (const vector of vectors) {
                fill();
                for (let k = 0; k < 16; ++k)
                    bytes[k] = vector(k);
                let isTrue = i > 0;
                for (let k = 0; k < 16; k += size) {
                    const isSet = bytes.slice(k, k + size).some(b => b);
                    isTrue = i ? isTrue && isSet : isTrue || isSet;
                }
                assert.eq(e["test" + i](), isTrue ? 1 | 16 : 2 | 4 | 8);
                for (let k = 0; k < 4; ++k) {
                    assert.eq(words[8 + k], isTrue ? words[4 + k] * 2 | 0 : 0);
                    assert.eq(words[12 + k], isTrue ? words[4 + k] : words[k]);
                }
            }
        }
    }
}

await assert.asyncTest(test());
