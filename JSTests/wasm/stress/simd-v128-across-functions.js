//@ requireOptions("--useWasmSIMD=1")
//@ skip if !$isSIMDPlatform
// v128 as arguments and results, in registers and on the stack, also in a function's very first call, in tail calls whose arguments
// move over each other, in blocks with values, and as the payload of an exception.
import { instantiate } from "../wabt-wrapper.js"
import * as assert from "../assert.js"

const count = 12;
const range = n => Array.from({ length: n }, (_, i) => i);
const params = n => range(n).map(i => `(param $v${i} v128)`).join(" ");
const splat = i => `(i32x4.add (i32x4.splat (local.get $x)) (v128.const i32x4 ${4 * i} ${4 * i + 1} ${4 * i + 2} ${4 * i + 3}))`;
const store = (i, value) => `(v128.store offset=${16 * i} (i32.const 0) ${value})`;

let wat = `
(module
    (import "m" "clobber" (func $clobber (param f64) (result f64)))
    (memory (export "memory") 1)
    (tag $e (param v128 i32 v128))
    (global $g (mut v128) (v128.const i32x4 1 2 3 4))

    (func $takes (param $a i32) ${params(count)} (param $b f64)
        ${range(count).map(i => store(i, `(local.get $v${i})`)).join("\n        ")}
        (i32.store offset=${16 * count} (i32.const 0) (local.get $a))
        (f64.store offset=${16 * count + 8} (i32.const 0) (local.get $b)))
    (func (export "arguments") (param $x i32)
        (call $takes (local.get $x) ${range(count).map(splat).join("\n            ")} (f64.const 2.5)))

    (func $gives (param $x i32) (result ${range(count).map(() => "v128").join(" ")} i32)
        ${range(count).map(splat).join("\n        ")}
        (local.get $x))
    (func (export "results") (param $x i32)
        ${range(count).map(i => `(local $r${i} v128)`).join(" ")}
        (local $result i32)
        (local.set $result (call $gives (local.get $x)))
        (i32.store offset=${16 * count} (i32.const 0) (local.get $result))
        ${range(count).map(i => `(local.set $r${count - 1 - i})`).join("\n        ")}
        ${range(count).map(i => store(i, `(local.get $r${i})`)).join("\n        ")})

    ;; each turn hands the vectors on by one place, one of them in a place that is 8 bytes further
    (func $rotate (param $n i32) ${params(count)}
        (if (i32.eqz (local.get $n))
            (then
                (return_call $takes (i32.const 77) ${range(count).map(i => `(local.get $v${i})`).join(" ")} (f64.const 2.5))))
        (return_call $rotateShifted (i32.sub (local.get $n) (i32.const 1)) ${range(count).map(i => `(local.get $v${(i + 1) % count})`).join(" ")} (i32.const 5)))
    (func $rotateShifted (param $n i32) ${params(count)} (param $unused i32)
        (return_call $rotateFloats (local.get $n) (f64.const 1) (f64.const 2) (f64.const 3) ${range(count).map(i => `(local.get $v${i})`).join(" ")}))
    (func $rotateFloats (param $n i32) (param f64 f64 f64) ${params(count)}
        (return_call $rotate (local.get $n) ${range(count).map(i => `(local.get $v${i})`).join(" ")}))
    (func (export "tailCalls") (param $x i32) (param $n i32)
        (call $rotate (local.get $n) ${range(count).map(splat).join("\n            ")}))

    (func (export "blocks") (param $x i32) (param $n i32)
        (local $a v128) (local $b v128)
        ${splat(0)}
        ${splat(1)}
        (loop $l (param v128 v128) (result v128 v128)
            (local.set $a)
            (local.set $b)
            (local.get $a)
            (i32x4.add (local.get $b) (v128.const i32x4 1 0 0 0))
            (local.set $n (i32.sub (local.get $n) (i32.const 1)))
            (br_if $l (local.get $n)))
        (local.set $a)
        (local.set $b)
        ${store(0, "(local.get $b)")}
        ${store(1, "(local.get $a)")})

    (func $throws (param $x i32)
        (throw $e ${splat(0)} (local.get $x) ${splat(1)}))
    (func (export "exceptions") (param $x i32)
        (local $a v128) (local $n i32) (local $first v128)
        (local.set $a ${splat(2)})
        (block $out
            (try
                (do (call $throws (local.get $x)))
                (catch $e
                    (local.set $a (i32x4.add (local.get $a)))
                    (local.set $n)
                    (local.set $first)
                    (v128.store offset=16 (i32.const 0) (i32x4.add (local.get $first) (local.get $a)))
                    (i32.store offset=32 (i32.const 0) (local.get $n))
                    (v128.store (i32.const 0) (local.get $a))))))

    (func (export "calls") (param $x i32)
        (local $a v128) (local $b v128)
        (local.set $a ${splat(0)})
        (local.set $b ${splat(1)})
        (drop (call $clobber (f64.const 1)))
        ;; one vector waits on the stack for the call to return
        (local.get $a)
        (drop (call $clobber (f64.const 2)))
        (i32x4.add (local.get $b))
        (local.set $a)
        (global.set $g (i32x4.add (global.get $g) (local.get $b)))
        ${store(0, "(local.get $a)")}
        ${store(1, "(local.get $b)")}
        ${store(2, "(global.get $g)")})
)
`;

function vector(x, i) { return range(4).map(k => x + 4 * i + k); }

async function test() {
    // The first call is the one that compiles, so each instance makes its own.
    for (let turn = 0; turn < 3; ++turn) {
        const instance = await instantiate(wat, { m: { clobber(x) { return Math.sin(x) * 3 + Math.sqrt(x); } } }, { simd: true, exceptions: true, tail_call: true });
        const e = instance.exports;
        const words = new Int32Array(e.memory.buffer), doubles = new Float64Array(e.memory.buffer);
        const check = (at, expected) => {
            for (let k = 0; k < 4; ++k)
                assert.eq(words[4 * at + k], expected[k] | 0);
        };
        for (let x = 0; x < 300; x += 7) {
            words.fill(0);
            e.arguments(x);
            for (let i = 0; i < count; ++i)
                check(i, vector(x, i));
            assert.eq(words[4 * count], x);
            assert.eq(doubles[2 * count + 1], 2.5);

            words.fill(0);
            e.results(x);
            for (let i = 0; i < count; ++i)
                check(i, vector(x, i));
            assert.eq(words[4 * count], x);

            for (const n of [0, 1, 2, 5]) {
                words.fill(0);
                e.tailCalls(x, n);
                for (let i = 0; i < count; ++i)
                    check(i, vector(x, (i + n) % count));
                assert.eq(words[4 * count], 77);
            }

            e.blocks(x, 5);
            // Five turns, and each swaps the two after it added 1 to the lower one.
            const [a, b] = [vector(x, 0), vector(x, 1)];
            let pair = [a, b];
            for (let n = 0; n < 5; ++n)
                pair = [pair[1], [pair[0][0] + 1, ...pair[0].slice(1)]];
            check(0, pair[0]);
            check(1, pair[1]);

            e.exceptions(x);
            const sum = vector(x, 2).map((v, k) => v + vector(x, 1)[k]);
            check(0, sum);
            check(1, sum.map((v, k) => v + vector(x, 0)[k]));
            assert.eq(words[8], x);
        }

        let global = [1, 2, 3, 4];
        for (let x = 0; x < 50; ++x) {
            e.calls(x);
            global = global.map((v, k) => v + vector(x, 1)[k]);
            check(0, vector(x, 0).map((v, k) => v + vector(x, 1)[k]));
            check(1, vector(x, 1));
            check(2, global);
        }
    }
}

await assert.asyncTest(test());
