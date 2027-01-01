// Every numeric WebAssembly instruction with many values, in every form BBQ has code for: both operands in
// registers, one or both constant, operands used again afterwards. Prints one line per instruction with a sum of
// all results (two builds can be compared with diff) and WRONG for a result that isn't what JavaScript's own numbers
// and BigInt give. jsc wasmops.js [-- NAME-PATTERN [FORM]]; a FORM (reg same tmp tmpx xtmp full tc ct xc cx cc) prints every result of it.
const I32 = 0x7f, I64 = 0x7e, F32 = 0x7d, F64 = 0x7c;
const ops = [];
const add = (from, names, params, result) => names.split(' ').forEach((n, i) => ops.push([[from + i], n, params, result]));
const cmpi = 'eqz eq ne lt_s lt_u gt_s gt_u le_s le_u ge_s ge_u', cmpf = 'eq ne lt gt le ge';
const pre = (p, s) => s.split(' ').map(x => p + '.' + x).join(' ');
add(0x45, 'i32.eqz', [I32], I32); add(0x46, pre('i32', cmpi.slice(4)), [I32, I32], I32);
add(0x50, 'i64.eqz', [I64], I32); add(0x51, pre('i64', cmpi.slice(4)), [I64, I64], I32);
add(0x5b, pre('f32', cmpf), [F32, F32], I32); add(0x61, pre('f64', cmpf), [F64, F64], I32);
add(0x67, pre('i32', 'clz ctz popcnt'), [I32], I32);
const ari = 'add sub mul div_s div_u rem_s rem_u and or xor shl shr_s shr_u rotl rotr';
add(0x6a, pre('i32', ari), [I32, I32], I32); add(0x79, pre('i64', 'clz ctz popcnt'), [I64], I64); add(0x7c, pre('i64', ari), [I64, I64], I64);
const un = 'abs neg ceil floor trunc nearest sqrt', bi = 'add sub mul div min max copysign';
add(0x8b, pre('f32', un), [F32], F32); add(0x92, pre('f32', bi), [F32, F32], F32); add(0x99, pre('f64', un), [F64], F64); add(0xa0, pre('f64', bi), [F64, F64], F64);
add(0xa7, 'i32.wrap_i64', [I64], I32); add(0xa8, 'i32.trunc_f32_s i32.trunc_f32_u', [F32], I32); add(0xaa, 'i32.trunc_f64_s i32.trunc_f64_u', [F64], I32);
add(0xac, 'i64.extend_i32_s i64.extend_i32_u', [I32], I64); add(0xae, 'i64.trunc_f32_s i64.trunc_f32_u', [F32], I64); add(0xb0, 'i64.trunc_f64_s i64.trunc_f64_u', [F64], I64);
add(0xb2, 'f32.convert_i32_s f32.convert_i32_u', [I32], F32); add(0xb4, 'f32.convert_i64_s f32.convert_i64_u', [I64], F32); add(0xb6, 'f32.demote_f64', [F64], F32);
add(0xb7, 'f64.convert_i32_s f64.convert_i32_u', [I32], F64); add(0xb9, 'f64.convert_i64_s f64.convert_i64_u', [I64], F64); add(0xbb, 'f64.promote_f32', [F32], F64);
add(0xbc, 'i32.reinterpret_f32', [F32], I32); add(0xbd, 'i64.reinterpret_f64', [F64], I64); add(0xbe, 'f32.reinterpret_i32', [I32], F32); add(0xbf, 'f64.reinterpret_i64', [I64], F64);
add(0xc0, 'i32.extend8_s i32.extend16_s', [I32], I32); add(0xc2, 'i64.extend8_s i64.extend16_s i64.extend32_s', [I64], I64);
[['i32', I32, 0], ['i64', I64, 4]].forEach(([p, t, o]) => ['f32_s', 'f32_u', 'f64_s', 'f64_u'].forEach((n, i) => ops.push([[0xfc, o + i], p + '.trunc_sat_' + n, [i < 2 ? F32 : F64], t])));
for (const t of [I32, I64, F32, F64]) ops.push([null, 'select.' + { 127: 'i32', 126: 'i64', 125: 'f32', 124: 'f64' }[t], [t, t, I32], t]);

const V = {
    [I32]: [0, 1, 2, 3, 7, 8, 15, 16, 31, 32, 33, 63, 64, 100, 255, 256, 32767, 32768, 65535, 65536, 1000003, 0x7ffffffe, 0x7fffffff, 0x80000000, 0x80000001, 0xdeadbeef, 0xffff0000, 0xfffffff0, 0xfffffffe, 0xffffffff].map(x => x | 0),
    [I64]: ['0', '1', '2', '3', '7', '31', '32', '33', '63', '64', '65', '100', '255', '65536', '2147483647', '2147483648', '4294967295', '4294967296', '4294967297', '1234567890123', '0x123456789abcdef0', '0x7fffffff00000000', '0x7fffffffffffffff', '0x8000000000000000', '0x8000000000000001', '0x80000000ffffffff', '0xdeadbeefcafebabe', '0xffffffff00000000', '0xffffffff80000000', '0xfffffffffffffffe', '0xffffffffffffffff'].map(x => BigInt.asIntN(64, BigInt(x))),
    [F32]: [0, -0, 1, -1, 0.5, 1.5, 2.5, -2.5, 3.7, 5.42, 1e-40, 1e10, 2147483648, -2147483648, 4294967040, 4294967296, 9.2e18, 1.8e19, 1e30, 3.4e38, Infinity, -Infinity, NaN].map(Math.fround),
    [F64]: [0, -0, 1, -1, 0.5, 1.5, 2.5, -2.5, 3.7, 5.42, 1e-310, 1e10, 2147483647, 2147483648, -2147483648, -2147483649, 4294967295, 4294967296, 9007199254740993, 9223372036854774784, 9223372036854775808, -9223372036854775808, 18446744073709549568, 1e30, 1e300, Infinity, -Infinity, NaN] };
const u = (n) => { const o = []; do { let b = n & 127; n >>>= 7; o.push(n ? b | 128 : b); } while (n); return o; };
const s = (v) => { v = BigInt(v); const o = []; for (;;) { const b = Number(v & 127n); v >>= 7n; if ((v === 0n && !(b & 64)) || (v === -1n && b & 64)) { o.push(b); return o; } o.push(b | 128); } };
const dv = new DataView(new ArrayBuffer(8));
const konst = (t, v) => { if (t === I32) return [0x41, ...s(v)]; if (t === I64) return [0x42, ...s(v)]; const n = t === F32 ? 4 : 8; t === F32 ? dv.setFloat32(0, v, true) : dv.setFloat64(0, v, true); return [t === F32 ? 0x43 : 0x44, ...Array.from({ length: n }, (_, i) => dv.getUint8(i))]; };
const bits = (t, v) => { if (t === I32) return [v | 0, 0]; if (t === I64) { dv.setBigInt64(0, v, true); return [dv.getInt32(0, true), dv.getInt32(4, true)]; } if (v !== v) return [-1, 1]; dv.setFloat64(0, v, true); return [dv.getInt32(0, true), dv.getInt32(4, true)]; };
const str = (x) => [...u(x.length), ...Array.from(x, c => c.charCodeAt(0))], vec = (a) => [...u(a.length), ...a.flat()], sec = (id, a) => [id, ...u(a.length), ...a];
const store = { [I32]: 0x36, [I64]: 0x37, [F32]: 0x38, [F64]: 0x39 }, load = { [I32]: 0x28, [I64]: 0x29, [F32]: 0x2a, [F64]: 0x2b };
function module(fns) { // fns: [params, result, body, locals]
    const types = fns.map(f => [0x60, ...vec(f[0]), ...vec(f[1] ? [f[1]] : [])]);
    return new Uint8Array([0, 97, 115, 109, 1, 0, 0, 0, ...sec(1, vec(types)), ...sec(3, vec(fns.map((_, i) => u(i)))), ...sec(5, [1, 0, 1]),
        ...sec(7, vec([[...str('m'), 2, 0], ...fns.map((_, i) => [...str('f' + i), 0, ...u(i)])])),
        ...sec(10, vec(fns.map(f => { const b = [...vec((f[3] || []).map(t => [1, t])), ...f[2], 0x0b]; return [...u(b.length), ...b]; })))]);
}
const sets = (typeof arguments !== 'undefined' && arguments[0]) ? ops.filter(o => o[1].match(arguments[0])) : ops;
// What each instruction must give, worked out with BigInt and Number instead of WebAssembly ('trap' for a trap).
const signed = (n, v) => BigInt.asIntN(n, v), uns = (n, v) => BigInt.asUintN(n, BigInt(v));
const fx = { ne: (a, b) => a !== b, eq: (a, b) => a === b, lt: (a, b) => a < b, gt: (a, b) => a > b, le: (a, b) => a <= b, ge: (a, b) => a >= b };
const nearest = (x) => { if (!isFinite(x) || Math.abs(x) >= 2 ** 52 || x === 0) return x; const f = Math.floor(x), d = x - f; const r = d < 0.5 ? f : d > 0.5 ? f + 1 : f % 2 === 0 ? f : f + 1; return r === 0 && x < 0 ? -0 : r; };
const f64bits = (v) => { dv.setFloat64(0, v, true); return dv.getBigUint64(0, true); };
function expect(name, a, b, c) {
    let [ty, op] = name.split('.');
    if (ty === 'select') return c ? a : b;
    const int = ty[0] === 'i', n = +ty.slice(1), out = (v) => n === 32 ? Number(signed(32, v)) : signed(64, v), round = n === 32 ? Math.fround : (x) => x;
    if (typeof a === 'number' && !int && !op.includes('_')) switch (op) {
        case 'abs': return Math.abs(a); case 'neg': return -a; case 'ceil': return Math.ceil(a); case 'floor': return Math.floor(a); case 'trunc': return Math.trunc(a);
        case 'nearest': return nearest(a); case 'sqrt': return round(Math.sqrt(a)); case 'add': return round(a + b); case 'sub': return round(a - b); case 'mul': return round(a * b); case 'div': return round(a / b);
        case 'min': return Math.min(a, b); case 'max': return Math.max(a, b); case 'copysign': return Object.is(Math.sign(b), -0) || b < 0 ? -Math.abs(a) : Math.abs(a); default: return fx[op](a, b) ? 1 : 0; }
    let m = op.match(/^(convert_i(32|64)_([su])|demote_f64|promote_f32|reinterpret_(...)|trunc(_sat)?_f(32|64)_([su])|extend(8|16|32)_s|extend_i32_([su])|wrap_i64)$/);
    if (m) {
        if (m[2]) { const v = m[3] === 'u' ? uns(+m[2], a) : BigInt(a); if (n === 64) return Number(v); const g = v < 0n, w = g ? -v : v, l = w.toString(2).length; if (l <= 24) return Number(v); // to f32 with one rounding
            const k = BigInt(l - 24), q = w >> k, rest = w - (q << k), half = 1n << (k - 1n); const e = (rest > half || (rest === half && q & 1n) ? q + 1n : q) << k; return Number(g ? -e : e); }
        if (op === 'demote_f64') return Math.fround(a); if (op === 'promote_f32') return a;
        if (m[4]) { if (ty === 'i32') { dv.setFloat32(0, a, true); return dv.getInt32(0, true); } if (ty === 'i64') return signed(64, f64bits(a)); if (ty === 'f32') { dv.setInt32(0, a, true); return dv.getFloat32(0, true); } dv.setBigInt64(0, a, true); return dv.getFloat64(0, true); }
        if (m[6]) { const u = m[7] === 'u', lo = u ? 0n : -(1n << BigInt(n - 1)), hi = (1n << BigInt(u ? n : n - 1)) - 1n; if (a !== a) return m[5] ? out(0n) : 'trap'; const t = isFinite(a) ? BigInt(Math.trunc(a)) : a > 0 ? hi + 1n : lo - 1n; if (t < lo || t > hi) return m[5] ? out(t < lo ? lo : hi) : 'trap'; return out(t); }
        if (m[8]) return out(signed(+m[8], BigInt(a))); if (m[9]) return m[9] === 'u' ? uns(32, a) : BigInt(a); return Number(signed(32, a));
    }
    if (typeof a === 'number' && !int) return fx[op](a, b) ? 1 : 0;
    const A = BigInt(a), B = b === undefined ? 0n : BigInt(b), ua = uns(n, A), ub = uns(n, B), sh = ub % BigInt(n), N = BigInt(n), bin = ua.toString(2).padStart(n, '0');
    switch (op) {
        case 'eqz': return A === 0n ? 1 : 0; case 'clz': return out(BigInt((bin + '1').indexOf('1'))); case 'ctz': return out(BigInt(('1' + bin).split('').reverse().join('').indexOf('1'))); case 'popcnt': return out(BigInt(bin.split('1').length - 1));
        case 'add': return out(A + B); case 'sub': return out(A - B); case 'mul': return out(A * B); case 'and': return out(A & B); case 'or': return out(A | B); case 'xor': return out(A ^ B);
        case 'div_s': return B === 0n || (B === -1n && A === -(1n << (N - 1n))) ? 'trap' : out(A / B); case 'div_u': return ub === 0n ? 'trap' : out(ua / ub);
        case 'rem_s': return B === 0n ? 'trap' : out(A % B); case 'rem_u': return ub === 0n ? 'trap' : out(ua % ub);
        case 'shl': return out(ua << sh); case 'shr_s': return out(A >> sh); case 'shr_u': return out(ua >> sh); case 'rotl': return out((ua << sh) | (ua >> (N - sh))); case 'rotr': return out((ua >> sh) | (ua << (N - sh)));
    }
    const [f, g] = op.split('_'); return (g === 'u' ? fx[f](ua, ub) : fx[f](A, B)) ? 1 : 0;
}
let bad = 0, wrong = 0, now = '';
for (const [code, name, params, result] of sets) {
    const op = code || [0x1b], sum = {}, cmp = name.match(/^f(..).(eq|ne|lt|gt|le|ge)$/); let calls = 0; const w0 = wrong;
    const mix = (k, t, v) => { if (typeof arguments !== 'undefined' && arguments[1] === k) print(name, k, now, String(v)); const [a, b] = bits(t, v); sum[k] = Math.imul((sum[k] || 0) ^ a, 0x01000193) ^ b; sum[k] = Math.imul(sum[k] ^ (sum[k] >>> 15), 0x85ebca6b | 0); };
    const fns = [], uses = [], consts = {};
    // form "reg": the operands are locals, used again afterwards: written to memory after the instruction.
    const r = params.length, back = params.flatMap((t, i) => [0x41, 8 * i, 0x20, i, store[t], 0, 0]);
    fns.push([params, result, [...params.flatMap((_, i) => [0x20, i]), ...op, 0x21, r, ...back, 0x20, r], [result]]); uses.push(['reg', null]);
    // form "same": both operands are the same local.
    if (r > 1) { fns.push([[params[0], I32], result, [0x20, 0, 0x20, 0, ...(r > 2 ? [0x20, 1] : []), ...op]]); uses.push(['same', null]); }
    // form "tmp": operands that nobody needs afterwards, so that the result can be given their registers; other values wait
    // on the stack meanwhile (form "full" has so many of them that there are hardly any registers left).
    const temp = (t, i) => t === I32 ? [0x20, i, 0x41, 5, 0x73, 0x41, 5, 0x73] : t === I64 ? [0x20, i, 0x42, 5, 0x85, 0x42, 5, 0x85] : [0x20, i, ...Array(2).fill(t === F32 ? 0x8c : 0x9a)];
    for (const [k, how] of [['tmp', params.map(() => 1)], ['tmpx', [1, 0, 0]], ['xtmp', [0, 1, 1]], ['full', params.map(() => 1)]]) {
        const wait = k === 'full' ? 4 : 0, keep = [], drop = [];
        for (let i = 0; i < wait; i++) { keep.push(...temp(params[0], 0), ...temp(params[r - 1], r - 1)); drop.push(0x21, r, 0x1a, 0x1a, 0x20, r); }
        fns.push([params, result, [...keep, ...params.flatMap((t, i) => how[i] ? temp(t, i) : [0x20, i]), ...op, ...drop], [result]]); uses.push([k, null]); }
    if (r > 1) for (const c of V[params[1]].filter((_, i) => i % 4 === 1)) { consts[uses.length] = [c]; fns.push([params, result, [...temp(params[0], 0), ...konst(params[1], c), ...(r > 2 ? temp(I32, 2) : []), ...op]]); uses.push(['tc', 1]);
        consts[uses.length] = [V[params[0]][V[params[1]].indexOf(c) % V[params[0]].length]]; fns.push([params, result, [...konst(params[0], consts[uses.length][0]), ...temp(params[1], 1), ...(r > 2 ? temp(I32, 2) : []), ...op]]); uses.push(['ct', 0]); }
    // constants on one side, or on all.
    const pick = (t) => V[t].filter((_, i) => V[t].length < 24 || i % 1 === 0);
    if (r > 1) for (const c of pick(params[1])) { fns.push([params, result, [0x20, 0, ...konst(params[1], c), ...(r > 2 ? [0x20, 2] : []), ...op]]); consts[uses.length] = [c]; uses.push(['xc', 1]);
        fns.push([params, result, [...konst(params[0], c), 0x20, 1, ...(r > 2 ? [0x20, 2] : []), ...op]].map((x, i) => x)); consts[uses.length] = [c]; uses.push(['cx', 0]); }
    for (const a of pick(params[0])) { if (r === 1) { fns.push([[I32], result, [...konst(params[0], a), ...op]]); consts[uses.length] = [a]; uses.push(['cc', null]); }
        else for (const b of pick(params[1]).filter((_, i) => i % 3 === 0)) { fns.push([[I32], result, [...konst(params[0], a), ...konst(params[1], b), ...(r > 2 ? [0x20, 0] : []), ...op]]); consts[uses.length] = [a, b]; uses.push(['cc', null]); } }
    const e = new WebAssembly.Instance(new WebAssembly.Module(module(fns))).exports, mem = new DataView(e.m.buffer);
    const get = { [I32]: (o) => mem.getInt32(o, true), [I64]: (o) => mem.getBigInt64(o, true), [F32]: (o) => mem.getFloat32(o, true), [F64]: (o) => mem.getFloat64(o, true) };
    uses.forEach(([k, side], n) => {
        const f = e['f' + n], conds = r > 2 ? [0, 1, -1] : [1];
        const call = (...a) => { calls++; now = '#' + n + ' ' + a.join(' '); const w = k === 'cc' ? [...consts[n], a[0]] : k === 'same' ? [a[0], a[0], a[1]] : a.slice(); if (k === 'xc' || k === 'tc') w[1] = consts[n][0]; if (k === 'cx' || k === 'ct') w[0] = consts[n][0]; const want = expect(cmp ? 'f64.' + cmp[2] : name, ...(k === 'cc' && r === 1 ? [w[0]] : w)); let v; try { v = f(...a); } catch (x) { if (want !== 'trap' && wrong++ < 40) print('WRONG', name, k, now, 'trap, not', String(want)); mix(k, I32, String(x).includes('ivision') ? 77 : 99); return; } mix(k, result, v); if (!Object.is(v, want) && wrong++ < 40) print('WRONG', name, k, now, String(v), 'not', String(want));
            if (k === 'reg') params.forEach((t, i) => { const g = get[t](8 * i); if (!Object.is(g, a[i])) { if (bad++ < 40) print('OPERAND CHANGED', name, i, String(a[i]), String(g)); } }); };
        if (k === 'cc') conds.forEach(c => call(c));
        else if (k === 'same') V[params[0]].forEach(a => conds.forEach(c => call(a, c)));
        else if (r === 1) V[params[0]].forEach(a => call(a));
        else if (k === 'xc' || k === 'tc') V[params[0]].forEach(a => conds.forEach(c => call(a, a, c)));
        else if (k === 'cx' || k === 'ct') V[params[1]].forEach(b => conds.forEach(c => call(b, b, c)));
        else V[params[0]].forEach(a => V[params[1]].forEach(b => conds.forEach(c => call(a, b, c))));
    });
    print(name, calls, Object.entries(sum).map(([k, v]) => k + ':' + (v >>> 0).toString(16)).join(' '));
}
// Loads and stores: every width, aligned and not, with and without an offset, address and value in registers or constant,
// up to and over the end of the memory (one page of 64 KiB). The answer comes from a DataView.
const L = [['i32.load', 0x28, I32, 4, (d, o) => d.getInt32(o, true)], ['i64.load', 0x29, I64, 8, (d, o) => d.getBigInt64(o, true)], ['f32.load', 0x2a, F32, 4, (d, o) => d.getFloat32(o, true)], ['f64.load', 0x2b, F64, 8, (d, o) => d.getFloat64(o, true)],
    ['i32.load8_s', 0x2c, I32, 1, (d, o) => d.getInt8(o)], ['i32.load8_u', 0x2d, I32, 1, (d, o) => d.getUint8(o)], ['i32.load16_s', 0x2e, I32, 2, (d, o) => d.getInt16(o, true)], ['i32.load16_u', 0x2f, I32, 2, (d, o) => d.getUint16(o, true)],
    ['i64.load8_s', 0x30, I64, 1, (d, o) => BigInt(d.getInt8(o))], ['i64.load8_u', 0x31, I64, 1, (d, o) => BigInt(d.getUint8(o))], ['i64.load16_s', 0x32, I64, 2, (d, o) => BigInt(d.getInt16(o, true))], ['i64.load16_u', 0x33, I64, 2, (d, o) => BigInt(d.getUint16(o, true))],
    ['i64.load32_s', 0x34, I64, 4, (d, o) => BigInt(d.getInt32(o, true))], ['i64.load32_u', 0x35, I64, 4, (d, o) => BigInt(d.getUint32(o, true))]];
const S = [['i32.store', 0x36, I32, 4, (d, o, v) => d.setInt32(o, v, true)], ['i64.store', 0x37, I64, 8, (d, o, v) => d.setBigInt64(o, v, true)], ['f32.store', 0x38, F32, 4, (d, o, v) => d.setFloat32(o, v, true)], ['f64.store', 0x39, F64, 8, (d, o, v) => d.setFloat64(o, v, true)],
    ['i32.store8', 0x3a, I32, 1, (d, o, v) => d.setInt8(o, v)], ['i32.store16', 0x3b, I32, 2, (d, o, v) => d.setInt16(o, v, true)], ['i64.store8', 0x3c, I64, 1, (d, o, v) => d.setInt8(o, Number(v & 255n))], ['i64.store16', 0x3d, I64, 2, (d, o, v) => d.setInt16(o, Number(v & 65535n), true)], ['i64.store32', 0x3e, I64, 4, (d, o, v) => d.setInt32(o, Number(v & 0xffffffffn), true)]];
const offs = [0, 1, 4, 7, 255, 4096, 65000, 65528, 65536, 0x7fffffff, 0xfffffff8], addrs = [0, 1, 2, 3, 4, 8, 13, 256, 528, 536, 65520, 65527, 65528, 65529, 65532, 65533, 65534, 65535, 65536, 0x7fffffff, -8, -1];
const vals = { [I32]: [0x12345678, -2, 0x80], [I64]: [0x123456789abcdef0n, -2n, 0x80n], [F32]: [1.5, -0, Math.fround(5.42)], [F64]: [5.42, -0, 1e300] };
const pick2 = (typeof arguments !== 'undefined' && arguments[0]) ? (x) => x[0].match(arguments[0]) : () => true;
const image = new Uint8Array(65536); for (let i = 0, x = 7; i < 65536; i++) { x = Math.imul(x, 1103515245) + 12345 | 0; image[i] = x >>> 16; }
const same = (a, b) => Object.is(a, b) || (a !== a && b !== b);
for (const [name, code, t, size, ref] of L.filter(pick2)) {
    const fns = [], what = []; let calls = 0;
    for (const o of offs) { fns.push([[I32], t, [0x20, 0, code, 0, ...u(o)]]); what.push([o, null]); fns.push([[I32], t, [0x20, 0, 0x41, 9, 0x6a, 0x41, 9, 0x6b, code, 0, ...u(o)]]); what.push([o, null]);
        for (const a of addrs) { fns.push([[I32], t, [...konst(I32, a), code, 0, ...u(o)]]); what.push([o, a]); } }
    const e = new WebAssembly.Instance(new WebAssembly.Module(module(fns))).exports, d = new DataView(e.m.buffer); new Uint8Array(e.m.buffer).set(image);
    what.forEach(([o, a], n) => { for (const x of a === null ? addrs : [0]) { calls++; const at = (a === null ? x : a) >>> 0, want = at + o + size > 65536 ? 'trap' : ref(d, at + o); let v; try { v = e['f' + n](x); } catch (y) { v = 'trap'; } if (!same(v, want) && wrong++ < 40) print('WRONG', name, 'offset', o, 'address', at, a === null ? 'register' : 'constant', String(v), 'not', String(want)); } });
    print(name, calls);
}
for (const [name, code, t, size, ref] of S.filter(pick2)) {
    const fns = [], what = []; let calls = 0;
    for (const o of offs) { fns.push([[I32, t], null, [0x20, 0, 0x20, 1, code, 0, ...u(o)]]); what.push([o, null, null]);
        for (const v of vals[t]) { fns.push([[I32, t], null, [0x20, 0, ...konst(t, v), code, 0, ...u(o)]]); what.push([o, null, v]); }
        for (const a of addrs) { fns.push([[I32, t], null, [...konst(I32, a), 0x20, 1, code, 0, ...u(o)]]); what.push([o, a, null]); fns.push([[I32, t], null, [...konst(I32, a), ...konst(t, vals[t][0]), code, 0, ...u(o)]]); what.push([o, a, vals[t][0]]); } }
    const e = new WebAssembly.Instance(new WebAssembly.Module(module(fns))).exports, got = new Uint8Array(e.m.buffer), ours = new Uint8Array(65536), d = new DataView(ours.buffer); got.set(image); ours.set(image);
    what.forEach(([o, a, v], n) => { for (const x of a === null ? addrs : [0]) for (const y of v === null ? vals[t] : [vals[t][0]]) { calls++; const at = ((a === null ? x : a) >>> 0) + o, trap = at + size > 65536; let r = false; if (!trap) ref(d, at, v === null ? y : v); try { e['f' + n](x, y); } catch (z) { r = true; }
        let same = r === trap; for (let i = Math.max(0, Math.min(at, 65536) - 16); i < Math.min(65536, at + 24); i++) same = same && got[i] === ours[i];
        if (!same) { if (wrong++ < 40) print('WRONG', name, 'offset', o, 'address', at - o, a === null ? 'register' : 'constant', 'value', String(v === null ? y : v), v === null ? 'register' : 'constant', r ? 'trap' : 'no trap'); got.set(ours); } } });
    print(name, calls);
}
print('done', wrong, 'wrong,', bad, 'operands changed');
