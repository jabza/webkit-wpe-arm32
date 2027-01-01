// A branch on an i64 compared with 0: two of these are decided before they run, and have to be real branches all the same.

import { instantiate } from "../wabt-wrapper.js";
import * as assert from "../assert.js";

const compare = { eq: v => v == 0n, ne: v => v != 0n, lt_s: v => v < 0n, gt_s: v => v > 0n, le_s: v => v <= 0n, ge_s: v => v >= 0n,
    lt_u: v => false, gt_u: v => v != 0n, le_u: v => v == 0n, ge_u: v => true };
const turned = { lt_s: "gt_s", gt_s: "lt_s", le_s: "ge_s", ge_s: "le_s", lt_u: "gt_u", gt_u: "lt_u", le_u: "ge_u", ge_u: "le_u" };

let wat = "(module";
for (const name in compare) {
    for (const [suffix, condition] of [["", `(i64.${name} (local.get 0) (i64.const 0))`], ["_turned", `(i64.${turned[name] ?? name} (i64.const 0) (local.get 0))`]]) {
        wat += `
            (func (export "if_${name}${suffix}") (param i64) (result i32) (if (result i32) ${condition} (then (i32.const 1)) (else (i32.const 2))))
            (func (export "br_if_${name}${suffix}") (param i64) (result i32) (block (br_if 0 ${condition}) (return (i32.const 2))) (i32.const 1))`;
    }
}

const { exports } = await instantiate(wat + ")");
for (const name in exports) {
    const taken = compare[name.replace(/^(br_)?if_|_turned$/g, "")];
    for (const v of [0n, 1n, -1n, 0x80000000n, 0x100000000n, -0x8000000000000000n])
        assert.eq(exports[name](v), taken(v) ? 1 : 2, name + " " + v);
}
