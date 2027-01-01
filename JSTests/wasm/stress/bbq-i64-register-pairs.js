// A 64-bit value takes two registers where registers have 32 bits, and BBQ has only a few of them there. Every i64 operation has to
// be right wherever its operands and its result end up: all registers taken, the result in one half of an operand, a pair that moves
// onto itself the other way round. So this puts other values below the operands, and makes room above them, in many ways.

const I32 = 0x7f, I64 = 0x7e, F64 = 0x7c;
const mask = (1n << 64n) - 1n, s64 = v => BigInt.asIntN(64, v), u64 = v => BigInt.asUintN(64, v), s32 = v => BigInt.asIntN(32, v);
const count = b => b & 63n, rotl = (a, n) => s64((u64(a) << n) | (u64(a) >> (64n - n)));
const bits = v => u64(v).toString(2).padStart(64, "0");
const float = new DataView(new ArrayBuffer(8));

// name: [code, what it does with two i64 or one, the result's type]
const binary = {
    add: [0x7c, (a, b) => s64(a + b)], sub: [0x7d, (a, b) => s64(a - b)], mul: [0x7e, (a, b) => s64(a * b)],
    div_s: [0x7f, (a, b) => a == s64(1n << 63n) && b == -1n ? "trap" : s64(a / b)], div_u: [0x80, (a, b) => s64(u64(a) / u64(b))], rem_s: [0x81, (a, b) => a % b], rem_u: [0x82, (a, b) => s64(u64(a) % u64(b))],
    and: [0x83, (a, b) => a & b], or: [0x84, (a, b) => a | b], xor: [0x85, (a, b) => a ^ b],
    shl: [0x86, (a, b) => s64(a << count(b))], shr_s: [0x87, (a, b) => a >> count(b)], shr_u: [0x88, (a, b) => s64(u64(a) >> count(b))],
    rotl: [0x89, (a, b) => rotl(a, count(b))], rotr: [0x8a, (a, b) => rotl(a, count(-b))],
    eq: [0x51, (a, b) => a == b, I32], lt_s: [0x53, (a, b) => a < b, I32], gt_u: [0x56, (a, b) => u64(a) > u64(b), I32], le_u: [0x58, (a, b) => u64(a) <= u64(b), I32],
};
const unary = {
    eqz: [0x50, a => !a, I32], clz: [0x79, a => BigInt(bits(a).indexOf("1") < 0 ? 64 : bits(a).indexOf("1"))], ctz: [0x7a, a => BigInt(a ? 63 - bits(a).lastIndexOf("1") : 64)],
    popcnt: [0x7b, a => BigInt(bits(a).replace(/0/g, "").length)], extend32_s: [0xc4, a => s32(a)], convert_s: [0xb9, a => Number(a), F64], convert_u: [0xba, a => Number(u64(a)), F64],
};
// On memory: [code of the whole 64 bits, code of the lowest 32 bits, what is left in memory]
const atomic = {
    store: [0x18, 0x1d, (old, a) => a], add: [0x1f, 0x24, (old, a) => old + a], sub: [0x26, 0x2b, (old, a) => old - a], and: [0x2d, 0x32, (old, a) => old & a],
    or: [0x34, 0x39, (old, a) => old | a], xor: [0x3b, 0x40, (old, a) => old ^ a], xchg: [0x42, 0x47, (old, a) => a], cmpxchg: [0x49, 0x4e, (old, a, b) => old == a ? b : old],
};

const values = [0n, 1n, -1n, 32n, 37n, 0x123456789abcdef1n, -0x0edcba9876543210n, 0x80000000n, -0x8000000000000000n, 0xffffffffn];
const pairs = []; for (let i = 0; i < values.length; ++i) for (const j of [1, 3, 4, 8]) pairs.push([values[i], values[(i + j) % values.length]]);

const orTrap = f => { try { return f(); } catch (e) { if (e instanceof WebAssembly.RuntimeError || e instanceof RangeError) return "trap"; throw e; } };

function leb(v) { const out = []; for (v = BigInt(v);;) { const b = Number(v & 127n); v >>= 7n; if ((v == 0n && !(b & 64)) || (v == -1n && b & 64)) return [...out, b]; out.push(b | 128); } }
function uleb(n) { const out = []; do { const b = n & 127; n >>>= 7; out.push(n ? b | 128 : b); } while (n); return out; }
const section = (id, items) => { const body = [...uleb(items.length), ...items.flat()]; return [id, ...uleb(body.length), ...body]; };

// Locals: 0 and 1 the operands (i64), 2 the values below (i64), 3 the same as i32, 4 the room made above, 5 the result or its bits.
function build(below, above, cases) {
    const body = ({ code, form, constants, type, memory }) => {
        const out = below.flatMap(t => [0x20, t == I64 ? 2 : 3]), operand = i => form[i] == "r" ? [0x20, i] : [0x42, ...leb(constants[i])];
        if (memory)
            out.push(0x41, 8);
        for (let i = 0; i < form.length; ++i)
            out.push(...operand(i));
        out.push(...above.flatMap(t => [0x20, t == I64 ? 2 : 3]), ...above.slice().reverse().flatMap(t => t == I64 ? [0x21, 4] : [0x1a]), ...code);
        if (type)
            out.push(...type == I32 ? [0xad] : type == F64 ? [0xbd] : [], 0x21, 5);
        // The values below have to be there still: their sum goes to the global.
        out.push(0x42, 0, 0x21, 4, ...below.slice().reverse().flatMap(t => [...t == I32 ? [0xac] : [], 0x20, 4, 0x7c, 0x21, 4]), 0x20, 4, 0x24, 0, 0x20, 5, 0x0b);
        return [...uleb(out.length + 3), 1, 2, I64, ...out];
    };
    return new Uint8Array([0, 0x61, 0x73, 0x6d, 1, 0, 0, 0, ...section(1, [[0x60, 4, I64, I64, I64, I32, 1, I64]]), ...section(3, cases.map(() => 0)), ...section(5, [[0, 1]]), ...section(6, [[I64, 1, 0x42, 0, 0x0b]]),
        ...section(7, [[1, 0x67, 3, 0], [1, 0x6d, 2, 0], ...cases.map((_, i) => { const name = String(i); return [name.length, ...[...name].map(c => c.charCodeAt(0)), 0, ...uleb(i)]; })]), ...section(10, cases.map(body))]);
}

let bad = 0;
const check = (got, want, what) => { if (got !== want && ++bad < 20) print(what(), "is", got, "and not", want); };
const layouts = [[]]; for (let n = 0; n < layouts.length && layouts.length < 31; ++n) layouts.push([...layouts[n], I32], [...layouts[n], I64]);
let turn = 0;
for (const below of layouts) {
    for (const above of [[], [I32], [I64], [I64, I64, I64]]) {
        const cases = [];
        for (const [name, [code, run, type = I64]] of Object.entries(binary)) {
            for (const form of ["rr", "rc", "cr"])
                cases.push({ name, code: [code], run, type, form, constants: pairs[turn++ % pairs.length] });
        }
        for (const [name, [code, run, type = I64]] of Object.entries(unary))
            cases.push({ name, code: [code], run, type, form: "r" });
        for (const [name, [wide, narrow, run]] of Object.entries(atomic)) {
            const form = name == "cmpxchg" ? "rr" : "r";
            for (const memory of [64, 32])
                cases.push({ name: "atomic " + name, code: [0xfe, memory == 64 ? wide : narrow, memory == 64 ? 3 : 2, 0], run, type: name == "store" ? 0 : I64, form, memory });
        }
        const { g, m, ...functions } = new WebAssembly.Instance(new WebAssembly.Module(build(below, above, cases))).exports, memory = new DataView(m.buffer);
        for (const [i, { name, run, type, form, constants, memory: size }] of cases.entries()) {
            for (let k = 0; k < 4; ++k) {
                const [x, y] = pairs[turn++ % pairs.length], a = form[0] == "c" ? constants[0] : x, b = form[1] == "c" ? constants[1] : y, old = k % 2 ? a : 0x0123456789abcdefn;
                if (size)
                    memory.setBigInt64(8, old, true);
                const got = orTrap(() => functions[i](x, y, 0x1111111111n, 5)), what = () => `${name} of ${a} and ${b}, ${form}, with [${below}] below and [${above}] above`;
                if (size) {
                    const cut = v => BigInt.asUintN(size, v);
                    if (type)
                        check(u64(got), cut(old), what);
                    // Of 64 bits in memory the access can leave the upper ones alone.
                    check(memory.getBigUint64(8, true), u64(old) - cut(old) + cut(run(cut(old), cut(a), cut(b))), () => "memory after " + what());
                } else {
                    let want = orTrap(() => run(a, b));
                    if (want == "trap") {
                        check(got, want, what);
                        continue;
                    }
                    if (type == F64) {
                        float.setFloat64(0, want);
                        want = float.getBigInt64(0);
                    }
                    check(got, BigInt(want), what);
                }
                check(g.value, below.reduce((sum, t) => sum + (t == I64 ? 0x1111111111n : 5n), 0n), () => "what was below " + what());
            }
        }
    }
}
if (bad)
    throw new Error(bad + " wrong");
