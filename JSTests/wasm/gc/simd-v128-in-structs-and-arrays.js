//@ requireOptions("--useWasmSIMD=1")
//@ skip if !$isSIMDPlatform
// v128 as a field of structs and as the element of arrays, in every instruction that makes, reads, writes, fills or copies them.
import * as assert from "../assert.js";
import { instantiate } from "./wast-wrapper.js";

const wat = `
(module
    (memory (export "memory") 1)
    (type $S (struct (field $a i32) (field $v (mut v128)) (field $b (mut i64)) (field $w (mut v128))))
    (type $A (array (mut v128)))
    (data $d "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKL")
    (global $s (mut (ref null $S)) (ref.null $S))
    (global $c (ref $S) (struct.new $S (i32.const 7) (v128.const i32x4 1 2 3 4) (i64.const 8) (v128.const i32x4 5 6 7 8)))
    (global $t (ref $A) (array.new $A (v128.const i32x4 9 10 11 12) (i32.const 3)))

    (func $vector (param $x i32) (result v128)
        (i32x4.add (i32x4.splat (local.get $x)) (v128.const i32x4 0 1 2 3)))

    (func (export "structs") (param $x i32)
        (local $s (ref null $S)) (local $d (ref null $S))
        (local.set $s (struct.new $S (local.get $x) (call $vector (local.get $x)) (i64.const -1) (call $vector (i32.add (local.get $x) (i32.const 100)))))
        (local.set $d (struct.new_default $S))
        (global.set $s (local.get $s))
        (v128.store (i32.const 0) (struct.get $S $v (local.get $s)))
        (v128.store (i32.const 16) (struct.get $S $w (local.get $s)))
        (v128.store (i32.const 32) (struct.get $S $v (local.get $d)))
        (v128.store (i32.const 48) (struct.get $S $w (local.get $d)))
        (struct.set $S $v (local.get $d) (struct.get $S $w (local.get $s)))
        (struct.set $S $w (local.get $s) (v128.const i32x4 0 0 0 0))
        (v128.store (i32.const 64) (struct.get $S $v (local.get $d)))
        (v128.store (i32.const 80) (struct.get $S $w (global.get $s)))
        (i64.store (i32.const 96) (struct.get $S $b (local.get $s)))
        (i32.store (i32.const 104) (struct.get $S $a (local.get $s)))
        (v128.store (i32.const 112) (i32x4.add (struct.get $S $v (global.get $c)) (struct.get $S $w (global.get $c)))))

    (func (export "arrays") (param $x i32) (param $i i32)
        (local $a (ref null $A)) (local $b (ref null $A))
        (local.set $a (array.new $A (call $vector (local.get $x)) (i32.const 8)))
        (local.set $b (array.new_default $A (i32.const 8)))
        (array.set $A (local.get $a) (local.get $i) (call $vector (i32.const 1000)))
        (array.set $A (local.get $a) (i32.const 7) (call $vector (i32.const 2000)))
        (array.copy $A $A (local.get $b) (i32.const 1) (local.get $a) (i32.const 2) (i32.const 6))
        (array.fill $A (local.get $a) (i32.const 0) (call $vector (i32.const 3000)) (i32.const 2))
        (v128.store (i32.const 0) (array.get $A (local.get $a) (local.get $i)))
        (v128.store (i32.const 16) (array.get $A (local.get $a) (i32.const 7)))
        (v128.store (i32.const 32) (array.get $A (local.get $a) (i32.const 1)))
        (v128.store (i32.const 48) (array.get $A (local.get $b) (i32.const 0)))
        (v128.store (i32.const 64) (array.get $A (local.get $b) (i32.sub (local.get $i) (i32.const 1))))
        (v128.store (i32.const 80) (array.get $A (local.get $b) (i32.const 6)))
        (v128.store (i32.const 96) (array.get $A (array.new_fixed $A 3 (call $vector (i32.const 5)) (call $vector (local.get $x)) (call $vector (i32.const 6))) (i32.const 1)))
        (v128.store (i32.const 112) (array.get $A (array.new_data $A $d (i32.const 4) (i32.const 2)) (i32.const 1)))
        (v128.store (i32.const 128) (array.get $A (global.get $t) (i32.const 2))))

    (func (export "read") (param $i i32)
        (v128.store (i32.const 0) (array.get $A (array.new_default $A (i32.const 4)) (local.get $i))))
    (func (export "write") (param $i i32)
        (array.set $A (array.new_default $A (i32.const 4)) (local.get $i) (v128.load (i32.const 0))))
    (func (export "readNull")
        (v128.store (i32.const 0) (struct.get $S $w (ref.null $S))))
    (func (export "writeNull")
        (struct.set $S $w (ref.null $S) (v128.load (i32.const 0))))

    ;; a list whose elements each hold a v128, so that the collector moves through them while v128s are in registers
    (type $L (struct (field $v v128) (field $next (ref null $L))))
    (func (export "list") (param $n i32)
        (local $l (ref null $L)) (local $sum v128)
        (loop $make
            (local.set $l (struct.new $L (call $vector (local.get $n)) (local.get $l)))
            (local.set $n (i32.sub (local.get $n) (i32.const 1)))
            (br_if $make (local.get $n)))
        (loop $add
            (local.set $sum (i32x4.add (local.get $sum) (struct.get $L $v (local.get $l))))
            (local.set $l (struct.get $L $next (local.get $l)))
            (br_if $add (i32.eqz (ref.is_null (local.get $l)))))
        (v128.store (i32.const 0) (local.get $sum)))
)
`;

function test() {
    const e = instantiate(wat).exports;
    const words = new Int32Array(e.memory.buffer), bytes = new Uint8Array(e.memory.buffer);
    const vector = x => [x, x + 1, x + 2, x + 3], zero = [0, 0, 0, 0];
    const check = (...expected) => {
        for (const [i, v] of expected.entries()) {
            for (let k = 0; k < 4; ++k)
                assert.eq(words[4 * i + k], v[k]);
        }
    };

    for (let x = 0; x < 200; ++x) {
        words.fill(-1);
        e.structs(x);
        check(vector(x), vector(x + 100), zero, zero, vector(x + 100), zero, [-1, -1, x, -1], [6, 8, 10, 12]);

        for (const i of [2, 3, 6]) {
            words.fill(-1);
            e.arrays(x, i);
            // a: 3000 3000 x ... with 1000 at i, and 2000 at 7. b: 0, then a's from 2 on, and 0.
            check(vector(1000), vector(2000), vector(3000), zero, vector(1000), vector(2000), vector(x));
            assert.eq(String.fromCharCode(...bytes.slice(112, 128)), "klmnopqrstuvwxyz");
            for (let k = 0; k < 4; ++k)
                assert.eq(words[32 + k], 9 + k);
        }
    }

    for (const i of [4, 5, -1, 0x10000000, 0x7fffffff]) {
        assert.throws(() => e.read(i), WebAssembly.RuntimeError, "Out of bounds array.get");
        assert.throws(() => e.write(i), WebAssembly.RuntimeError, "Out of bounds array.set");
    }
    assert.throws(() => e.readNull(), WebAssembly.RuntimeError, "");
    assert.throws(() => e.writeNull(), WebAssembly.RuntimeError, "");
    e.read(3);
    check(zero);
    e.write(3);

    for (const n of [1, 100, 20000]) {
        e.list(n);
        const sum = n * (n + 1) / 2;
        check([sum, sum + n, sum + 2 * n, sum + 3 * n]);
    }
}

test();
