// wasm-random.js FIRST COUNT [src] [simd]: random WebAssembly programs, a line per seed with a sum of all they work out (results, traps,
// memory, globals). Run it with two engines and compare; it runs in node too. With src, each call's result. With simd, half of what they
// do is about v128: everything but relaxed SIMD.
const given = globalThis.process ? process.argv.slice(2) : typeof arguments == "undefined" ? [] : arguments, print = globalThis.print || console.log;
const first = +(given[0] || 1), count = +(given[1] || 50), src = given.includes("src"), simd = given.includes("simd");
let x; const rnd = n => { x = Math.imul(x ^ x >>> 15, 0x2c1b3c6d); x = Math.imul(x ^ x >>> 12, 0x297a2d39) ^ seed; x ^= x >>> 15; return (x >>> 0) % n; }; let seed;
const pick = a => a[rnd(a.length)];
const I32 = 0x7f, I64 = 0x7e, F32 = 0x7d, F64 = 0x7c, V = 0x7b, NUMBERS = [I32, I64, F32, F64], T = simd ? [...NUMBERS, V] : NUMBERS, pickType = () => simd && rnd(3) ? V : pick(T);
const uleb = n => { const o = []; do { let b = n & 127; n >>>= 7; o.push(n ? b | 128 : b); } while (n); return o; };
const sleb = v => { const o = []; v = BigInt(v); for (;;) { const b = Number(v & 127n); v >>= 7n; if (v == 0n && !(b & 64) || v == -1n && b & 64) { o.push(b); return o; } o.push(b | 128); } };
const dv = new DataView(new ArrayBuffer(8)), f32 = v => { dv.setFloat32(0, v, true); return [0, 1, 2, 3].map(i => dv.getUint8(i)); }, f64 = v => { dv.setFloat64(0, v, true); return [0, 1, 2, 3, 4, 5, 6, 7].map(i => dv.getUint8(i)); };
const ints = [0n, 1n, -1n, 2n, 7n, 31n, 32n, 33n, 63n, 64n, 255n, 256n, 4095n, 4096n, 65535n, 0x7fffffffn, 0x80000000n, 0xffffffffn, 0x100000000n, 0x123456789abcdef0n, -0x8000000000000000n, 0x7fffffffffffffffn, -0x80000000n, -0x80000001n, 0xff00ff00ff00ff00n, 0xffffffff00000000n];
const floats = [0, -0, 1, -1, 0.5, 1.5, -2.5, 3.7, 1e10, -1e10, 1e-10, 2147483647, 2147483648, -2147483648, -2147483649, 4294967295, 4294967296, 9223372036854775807, -9223372036854775808, 18446744073709551615, 1e300, 1e-310, 3.4e38, Infinity, -Infinity, NaN];
const big = () => rnd(3) ? pick(ints) : BigInt.asIntN(64, BigInt(rnd(2 ** 32)) << 32n | BigInt(rnd(2 ** 32)));
const value = t => t == V ? lanes() : t == I32 ? Number(BigInt.asIntN(32, big())) : t == I64 ? BigInt.asIntN(64, big()) : t == F32 ? Math.fround(pick(floats)) : rnd(3) ? pick(floats) : (rnd(2 ** 32) - 2 ** 31) * Math.pow(2, rnd(80) - 40);
const constant = (t, v) => t == V ? [...vec(12), ...v] : t == I32 ? [0x41, ...sleb(v)] : t == I64 ? [0x42, ...sleb(v)] : t == F32 ? [0x43, ...f32(v)] : [0x44, ...f64(v)];
const range = (a, b) => Array.from({ length: b - a + 1 }, (_, i) => a + i);
// what each type can come from: [operands, code, does it make a NaN's bits visible?]
const OPS = { [I32]: [[[I32], [0x45]], ...range(0x46, 0x4f).map(c => [[I32, I32], [c]]), [[I64], [0x50]], ...range(0x51, 0x5a).map(c => [[I64, I64], [c]]), ...range(0x5b, 0x60).map(c => [[F32, F32], [c]]), ...range(0x61, 0x66).map(c => [[F64, F64], [c]]),
    ...range(0x67, 0x69).map(c => [[I32], [c]]), ...range(0x6a, 0x78).map(c => [[I32, I32], [c]]), [[I64], [0xa7]], [[I64], [0xa7]], [[F32], [0xa8]], [[F32], [0xa9]], [[F64], [0xaa]], [[F64], [0xab]], [[F32], [0xbc], 1], [[I32], [0xc0]], [[I32], [0xc1]], ...range(0, 3).map(c => [[c < 2 ? F32 : F64], [0xfc, c]])],
  [I64]: [...range(0x79, 0x7b).map(c => [[I64], [c]]), ...range(0x7c, 0x8a).flatMap(c => [[[I64, I64], [c]], [[I64, I64], [c]]]), [[I64, I64], [0x7e]], [[I64, I64], [0x7e]], [[I32], [0xac]], [[I32], [0xad]], [[F32], [0xae]], [[F32], [0xaf]], [[F64], [0xb0]], [[F64], [0xb1]], [[F64], [0xbd], 1], ...range(0xc2, 0xc4).map(c => [[I64], [c]]), ...range(4, 7).map(c => [[c < 6 ? F32 : F64], [0xfc, c]])],
  [F32]: [...range(0x8b, 0x91).map(c => [[F32], [c]]), ...range(0x92, 0x97).map(c => [[F32, F32], [c]]), [[F32, F32], [0x98], 1], [[I32], [0xb2]], [[I32], [0xb3]], [[I64], [0xb4]], [[I64], [0xb5]], [[F64], [0xb6]], [[I32], [0xbe]]],
  [F64]: [...range(0x99, 0x9f).map(c => [[F64], [c]]), ...range(0xa0, 0xa5).map(c => [[F64, F64], [c]]), [[F64, F64], [0xa6], 1], [[I32], [0xb7]], [[I32], [0xb8]], [[I64], [0xb9]], [[I64], [0xba]], [[F32], [0xbb]], [[I64], [0xbf]]] };
// v128. The numbers are those of the instructions. What ends in a NaN gets the one NaN for it, and as NEON takes an f32 below the smallest
// normal one as 0, so do these programs: in front of each instruction on f32x4 and behind it.
const vec = c => [0xfd, ...uleb(c)], repeat = (n, f) => range(1, n).flatMap(f), small = [0, 1, -1, 2, 7, 31, 127, 128, 255, 256, -128, 32767, -32768, 65535];
const lanes = () => [() => { const v = f32(pick(floats)); return repeat(4, () => v); }, () => repeat(4, () => f32(pick(floats))), () => repeat(2, () => f64(pick(floats))), () => { const b = rnd(256); return repeat(16, () => b); }, () => repeat(8, () => { const v = pick(small); return [v & 255, v >> 8 & 255]; }), () => repeat(4, () => { const v = pick(small); return [v & 255, v >> 8 & 255, v >> 16 & 255, v >>> 24]; }), () => repeat(16, () => rnd(256))][rnd(7)]();
const splat32 = v => [...vec(12), ...repeat(4, () => [v & 255, v >> 8 & 255, v >> 16 & 255, v >>> 24])];
const UNARY = [96, 97, 128, 129, 160, 161, 193, 192, 98, 77, 135, 136, 124, 137, 138, 125, 167, 168, 126, 169, 170, 127, 199, 200, 201, 202, 224, 225, 227, 103, 104, 105, 106, 250, 251, 248, 249, 236, 237, 239, 116, 117, 122, 148, 94, 95, 254, 255, 252, 253];
const BINARY = [110, 113, 111, 114, 112, 115, 118, 120, 119, 121, 123, ...range(35, 76), 142, 145, 143, 146, 144, 147, 149, 150, 152, 151, 153, 155, 174, 177, 181, 182, 184, 183, 185, 206, 209, 213, 213, 213, ...range(214, 219), 78, 80, 81, 79, 101, 102, 133, 134, ...range(156, 159), ...range(188, 191), ...range(220, 223), 186, 130, 14, 14, ...range(228, 235), ...range(240, 247)];
const TAKES32 = new Set([...range(65, 70), ...range(228, 235), 227, 103, 104, 105, 106, 248, 249, 95]), GIVES32 = new Set([...range(228, 235), 227, 103, 104, 105, 106, 94]), GIVES64 = new Set([...range(240, 247), 239, 116, 117, 122, 148, 95]);
const SHIFTS = [107, 108, 109, 139, 140, 141, 171, 172, 173, 203, 204, 205], TESTS = [83, 99, 131, 163, 195, 100, 132, 164, 196], SPLATS = { 15: I32, 16: I32, 17: I32, 18: I64, 19: F32, 20: F64 };
const EXTRACTS = { 21: [I32, 16], 22: [I32, 16], 24: [I32, 8], 25: [I32, 8], 27: [I32, 4], 29: [I64, 2], 31: [F32, 4], 33: [F64, 2] }, REPLACES = { 23: [I32, 16], 26: [I32, 8], 28: [I32, 4], 30: [I64, 2], 32: [F32, 4], 34: [F64, 2] };
// i8x16.shuffle's operand: the patterns with an instruction of their own, and others
const shuffle = () => {
  const size = 1 << rnd(4), n = 16 / size, whole = f => range(0, n - 1).flatMap(i => range(0, size - 1).map(j => f(i) * size + j)), k = rnd(17), h = rnd(2), at = rnd(2 * n);
  return [() => range(0, 15).map(i => i + k), () => whole(i => (h * n / 2 + (i >> 1)) % n + (i & 1) * n), () => whole(i => (2 * i + h) % (2 * n)), () => whole(i => (i & ~1) + h + (i & 1) * n), () => whole(() => at), () => whole(i => i ^ (k & (n - 1))), () => whole(() => rnd(2 * n))][rnd(7)]();
};
const LOADS = { [I32]: [[0x28, 2], [0x2c, 0], [0x2d, 0], [0x2e, 1], [0x2f, 1]], [I64]: [[0x29, 3], [0x30, 0], [0x31, 0], [0x32, 1], [0x33, 1], [0x34, 2], [0x35, 2]], [F32]: [[0x2a, 2]], [F64]: [[0x2b, 3]], [V]: [[vec(0), 4], [vec(0), 4], [vec(0), 4], ...range(1, 6).map(c => [vec(c), 3]), ...range(0, 3).map(a => [vec(7 + a), a]), [vec(92), 2], [vec(93), 3]] };
const STORES = { [I32]: [[0x36, 2], [0x3a, 0], [0x3b, 1]], [I64]: [[0x37, 3], [0x3c, 0], [0x3d, 1], [0x3e, 2]], [F32]: [[0x38, 2]], [F64]: [[0x39, 3]], [V]: [[vec(11), 4]] };

// atomic accesses, in the order of their codes: [type, log2 of the size]
const ATOMS = [[I32, 2], [I64, 3], [I32, 0], [I32, 1], [I64, 0], [I64, 1], [I64, 2]], atom = (t, first) => { const c = pick([0, 1, 2, 3, 4, 5, 6].filter(j => ATOMS[j][0] == t)); return [first + c, ATOMS[c][1]]; };
const STRUCT = 0, LONGS = 1, BYTES = 2, VECTORS = 3, REFS = simd ? [STRUCT, LONGS, BYTES, VECTORS] : [STRUCT, LONGS, BYTES], FIELDS = [[I32, I32], [I64, I64], [F32, F32], [F64, F64], [I32, 0x78], [I64, I64], ...simd ? [[V, V], [I32, I32], [V, V]] : []], S = 0, L = 1, B = 2, Q = 3; // the types with their fields; the locals that hold one of each, counted from a function's first own one

function make() {
  const funcs = [], types = ["struct", "longs", "bytes", "vectors"].slice(0, REFS.length), shapes = [], shape = (params, results) => { const k = params + ">" + results; if (!types.includes(k)) { types.push(k); shapes.push([0x60, ...uleb(params.length), ...params, ...uleb(results.length), ...results]); } return types.indexOf(k); };
  const EX = shape([I64, I32, F64, ...simd ? [V] : []], []);
  for (let n = 2 + rnd(4), i = 0; i < n; ++i) {
    const own = () => i + 1 < n ? pickType() : pick(NUMBERS); // JavaScript can't call a function with a v128 in its type: the last one never has any
    const params = range(1, 1 + rnd(8)).map(own), results = range(1, rnd(3) ? 1 : 2 + rnd(3)).map(own), refs = params.length, types = REFS.map(() => 0);
    const locals = [...params, ...types, ...range(1, 2 + rnd(8)).map(pickType), ...T, I32]; // the last ones: a place for NaNs to be looked at, one per type, and the loops' count
    const spare = t => locals.length - 1 - T.length + T.indexOf(t), counter = locals.length - 1; let fuel = 60 + rnd(200), loops = 0;
    const local = t => { const o = []; for (let j = 0; j < locals.length - 1 - T.length; ++j) if (locals[j] == t) o.push(j); return o.length ? pick(o) : -1; };
    const plain = (t, e) => t == F32 || t == F64 ? [...constant(t, NaN), ...e, 0x22, ...uleb(spare(t)), 0x20, ...uleb(spare(t)), 0x20, ...uleb(spare(t)), t == F32 ? 0x5c : 0x62, 0x1b] : e; // any NaN becomes the one NaN
    const masked = (d, mask) => [...expr(I32, d + 1), ...constant(I32, mask), 0x71], address = d => masked(d, 0xfff8 - 64), place = (c, a) => [...[c].flat(), rnd(a + 1), ...uleb(rnd(57))];
    const kept = e => [...e, 0x22, ...uleb(spare(V))], again = [0x20, ...uleb(spare(V))];
    const normal = e => [...kept(e), ...again, ...splat32(0x7f800000), ...vec(78), ...splat32(0), ...vec(56), ...splat32(0x80000000), ...vec(80), ...vec(78)]; // and each f32 that isn't becomes 0 with its sign
    const sameNaN = (e, equal) => [...kept(e), ...splat32(equal == 65 ? 0x7fc00000 : 0), ...again, ...again, ...vec(equal), ...vec(82)];
    const vector = d => {
      const q = rnd(22), c = q < 7 ? pick(BINARY) : pick(UNARY), a = () => TAKES32.has(c) ? normal(expr(V, d + 1)) : expr(V, d + 1), end = e => GIVES32.has(c) ? normal(sameNaN(e, 65)) : GIVES64.has(c) ? sameNaN(e, 71) : e;
      if (q < 10) return end([...a(), ...q < 7 ? a() : [], ...vec(c)]);
      if (q < 12) return [...expr(V, d + 1), ...rnd(2) ? constant(I32, rnd(70)) : expr(I32, d + 1), ...vec(pick(SHIFTS))];
      if (q == 12) return [...expr(V, d + 1), ...expr(V, d + 1), ...expr(V, d + 1), ...vec(82)];
      if (q == 13) { const c = pick(Object.keys(SPLATS)), t = SPLATS[c]; return [...plain(t, expr(t, d + 1)), ...vec(+c)]; }
      if (q == 14) { const c = pick(Object.keys(REPLACES)), [t, n] = REPLACES[c]; return [...expr(V, d + 1), ...plain(t, expr(t, d + 1)), ...vec(+c), rnd(n)]; }
      if (q == 15) { const e = rnd(4); return [...address(d), ...expr(V, d + 1), ...place(vec(84 + e), e), rnd(16 >> e)]; }
      if (q == 16) { const [load, e, replace] = pick([[0x2c, 0, 23], [0x2d, 0, 23], [0x2e, 1, 26], [0x2f, 1, 26], [0x28, 2, 28], [0x2a, 2, 32], [0x29, 3, 30], [0x2b, 3, 34]]); return [...expr(V, d + 1), ...address(d), ...place(load, e), ...vec(replace), rnd(16 >> e)]; }
      return [...expr(V, d + 1), ...expr(V, d + 1), ...vec(13), ...shuffle()];
    };
    const atomic = (c, a) => [0xfe, c, a, ...uleb(rnd(32) ? rnd(57 >> a) << a : rnd(57))], ref = l => [0x20, ...uleb(refs + l)], drops = n => range(1, n).map(() => 0x1a);
    const callee = (ok, d) => { const c = loops ? [] : funcs.map((f, j) => [f, j]).filter(([f]) => ok(f)); if (!c.length) return; const [f, j] = pick(c), a = f.params.flatMap(p => expr(p, d + 1)); return [f, a, j]; };
    const expr = (t, d) => {
      const k = --fuel < 0 || d > 7 ? rnd(2) : rnd(34), l = local(t);
      if (k < 1 || k < 2 && l < 0) return constant(t, value(t));
      if (k < 5 && l >= 0) return [0x20, ...uleb(l)];
      if (k < 7 && l >= 0) return [...expr(t, d + 1), 0x22, ...uleb(l)];
      if (k == 7) return [...address(d), ...place(...pick(LOADS[t]))];
      if (k == 8) return [...expr(t, d + 1), ...expr(t, d + 1), ...expr(I32, d + 1), 0x1b];
      if (k == 9) return [...expr(I32, d + 1), 0x04, t, ...block(d + 1), ...expr(t, d + 1), 0x05, ...block(d + 1), ...expr(t, d + 1), 0x0b];
      if (k == 10) return [0x02, t, ...block(d + 1), ...expr(t, d + 1), ...expr(I32, d + 1), 0x0d, 0, 0x1a, ...expr(t, d + 1), 0x0b];
      if (k == 11) return [0x23, ...uleb(T.indexOf(t))];
      if (k == 12 || k == 13) { const c = callee(f => f.results[0] == t, d); if (c) return [...c[1], ...k == 12 ? [0x10, ...uleb(c[2])] : [...constant(I32, c[2]), 0x11, ...uleb(shape(c[0].params, c[0].results)), 0], ...drops(c[0].results.length - 1)]; }
      if (k == 14 || k == 15) { // several values into a block and out of it, past the end or by a branch
        const u = pick(T), v = pick(T), inner = [...block(d + 1), ...expr(I32, d + 1), 0x0d, 0, ...drops(2), ...expr(u, d + 1), ...expr(v, d + 1)];
        if (k == 14) return [...expr(t, d + 1), ...expr(u, d + 1), ...expr(v, d + 1), 0x02, ...uleb(shape([t, u, v], [t, u, v])), ...inner, 0x0b, ...drops(2)];
        return [0x02, ...uleb(shape([], [t, u, v])), ...expr(t, d + 1), ...expr(u, d + 1), ...expr(v, d + 1), ...inner, 0x0b, ...drops(2)];
      }
      if (k == 16) { const f = pick(range(0, FIELDS.length - 1).filter(f => FIELDS[f][0] == t)); return [...ref(S), 0xfb, FIELDS[f][1] == 0x78 ? 3 + rnd(2) : 2, STRUCT, f]; }
      if (k == 17 && t == V) return [...ref(Q), ...masked(d, rnd(16) ? 7 : 15), 0xfb, 0x0b, VECTORS];
      if (k == 17 && t > F32) return t == I64 ? [...ref(L), ...masked(d, rnd(16) ? 7 : 15), 0xfb, 0x0b, LONGS] : [...ref(B), ...masked(d, rnd(16) ? 7 : 15), 0xfb, 0x0c + rnd(2), BYTES];
      if (k == 18) { // thrown perhaps, caught always
        const a = [...expr(I64, d + 1), ...expr(I32, d + 1), ...plain(F64, expr(F64, d + 1)), ...simd ? expr(V, d + 1) : [], 0x08, 0];
        return [0x06, t, ...block(d + 1), ...expr(I32, d + 1), 0x04, 0x40, ...a, 0x0b, ...expr(t, d + 1), 0x07, 0, ...simd ? [0x24, 4] : [], 0x24, 3, 0x1a, 0x24, 1, ...expr(t, d + 1), 0x0b];
      }
      if (k < 22 && t > F32) {
        if (k == 19) return [...address(d), ...atomic(...atom(t, 0x10))];
        if (k == 20) return [...address(d), ...expr(t, d + 1), ...atomic(...atom(t, 0x1e + 7 * rnd(6)))];
        return [...address(d), ...rnd(2) ? constant(t, t == I32 ? 0 : 0n) : expr(t, d + 1), ...expr(t, d + 1), ...atomic(...atom(t, 0x48))];
      }
      if (t == V) return vector(d);
      if (simd && rnd(2)) {
        if (t == I32 && rnd(2)) { const test = [...expr(V, d + 1), ...vec(pick(TESTS))]; return rnd(2) ? test : [...test, 0x04, t, ...expr(t, d + 1), 0x05, ...expr(t, d + 1), 0x0b]; }
        const c = pick(Object.keys(EXTRACTS).filter(c => EXTRACTS[c][0] == t)); return [...expr(V, d + 1), ...vec(+c), rnd(EXTRACTS[c][1])];
      }
      const [from, code, bits] = pick(OPS[t]), c = code[0]; // most divisors are made odd, most conversions don't trap: else hardly a program comes to its end
      if ((c >= 0x6d && c <= 0x70 || c >= 0x7f && c <= 0x82) && rnd(16)) return [...expr(t, d + 1), ...expr(t, d + 1), ...constant(t, t == I32 ? 1 : 1n), t == I32 ? 0x72 : 0x84, c];
      if ((c >= 0xa8 && c <= 0xab || c >= 0xae && c <= 0xb1) && rnd(16)) return [...expr(from[0], d + 1), 0xfc, c < 0xae ? c - 0xa8 : c - 0xae + 4];
      return [...from.flatMap(f => bits ? plain(f, expr(f, d + 1)) : expr(f, d + 1)), ...code];
    };
    const statement = d => {
      const t = pickType(), l = local(t);
      switch (rnd(simd ? 19 : 17)) {
      case 0: case 1: case 2: if (l >= 0) return [...expr(t, d), 0x21, ...uleb(l)]; // else the next one
      case 3: case 4: { const a = address(d); return [...a, ...plain(t, expr(t, d)), ...place(...pick(STORES[t]))]; }
      case 5: return [...plain(t, expr(t, d)), 0x24, ...uleb(T.indexOf(t))];
      case 6: return [...expr(I32, d), 0x04, 0x40, ...block(d + 1), 0x0b];
      case 7: case 8: if (!loops && d < 3) { ++loops; const o = [...constant(I32, 1 + rnd(9)), 0x21, ...uleb(counter), 0x03, 0x40, ...block(d + 1), ...block(d + 1), 0x20, ...uleb(counter), ...constant(I32, 1), 0x6b, 0x22, ...uleb(counter), 0x0d, 0, 0x0b]; --loops; return o; }
      case 9: if (!loops && d < 3) { // a loop that hands values on to its next turn
        ++loops; const u = pick(T), o = [...constant(I32, 1 + rnd(9)), 0x21, ...uleb(counter), ...expr(t, d + 1), ...expr(u, d + 1), 0x03, ...uleb(shape([t, u], [t, u])), ...block(d + 1), ...drops(1), ...expr(u, d + 1), 0x20, ...uleb(counter), ...constant(I32, 1), 0x6b, 0x22, ...uleb(counter), 0x0d, 0, 0x0b, 0x1a, 0x1a]; --loops; return o; }
      case 10: { const i = rnd(2) ? I32 : I64; return [...address(d), ...expr(i, d + 1), ...atomic(...atom(i, 0x17))]; }
      case 11: { const f = rnd(FIELDS.length); return [...ref(S), ...plain(FIELDS[f][0], expr(FIELDS[f][0], d + 1)), 0xfb, 5, STRUCT, f]; }
      case 12: return rnd(2) ? [...ref(L), ...masked(d, 7), ...expr(I64, d + 1), 0xfb, 0x0e, LONGS] : [...ref(B), ...masked(d, 7), ...expr(I32, d + 1), 0xfb, 0x0e, BYTES];
      case 13: return [0x02, 0x40, 0x02, 0x40, 0x02, 0x40, ...masked(d, 3), 0x0e, 2, 0, 1, 2, 0x0b, ...block(d + 1), 0x0b, ...block(d + 1), 0x0b];
      case 14: { const c = callee(f => f.results.length > 1, d); if (c) return [...c[1], 0x10, ...uleb(c[2]), ...c[0].results.slice().reverse().flatMap(r => { const l = local(r); return l >= 0 ? [0x21, ...uleb(l)] : [0x1a]; })]; }
      case 15: { const c = callee(f => String(f.results) == String(results), d); if (c) return [...expr(I32, d), 0x04, 0x40, ...c[1], ...rnd(2) ? [0x12, ...uleb(c[2])] : [...constant(I32, c[2]), 0x13, ...uleb(shape(c[0].params, c[0].results)), 0], 0x0b]; }
      default: return [...expr(t, d), 0x1a];
      case 17: {
        const [extract, n, store, a] = pick([[21, 16, 0x3a, 0], [22, 16, 0x3a, 0], [24, 8, 0x3b, 1], [25, 8, 0x3b, 1], [27, 4, 0x36, 2], [31, 4, 0x38, 2], [29, 2, 0x37, 3], [33, 2, 0x39, 3], [88, 16], [89, 8], [90, 4], [91, 2]]), to = address(d), from = expr(V, d + 1);
        return extract < 88 ? [...to, ...from, ...vec(extract), rnd(n), ...place(store, a)] : [...to, ...from, ...place(vec(extract), extract - 88), rnd(n)];
      }
      case 18: return rnd(2) ? [...ref(Q), ...masked(d, 7), ...expr(V, d + 1), 0xfb, 0x0e, VECTORS] : [...ref(Q), ...constant(I32, rnd(4)), ...expr(V, d + 1), ...constant(I32, rnd(5)), 0xfb, 0x10, VECTORS];
      }
    };
    const block = d => { const o = []; for (let j = rnd(d > 4 ? 2 : 4); j > 0 && fuel > 0; --j) o.push(...statement(d)); return o; };
    const body = [...FIELDS.flatMap(([t]) => constant(t, value(t))), 0xfb, 0, STRUCT, 0x21, ...uleb(refs + S), ...constant(I64, value(I64)), ...constant(I32, 8), 0xfb, 6, LONGS, 0x21, ...uleb(refs + L), ...constant(I32, value(I32)), ...constant(I32, 8), 0xfb, 6, BYTES, 0x21, ...uleb(refs + B), ...simd ? [...expr(V, 9), ...constant(I32, 8), 0xfb, 6, VECTORS, 0x21, ...uleb(refs + Q)] : []];
    for (let j = 2 + rnd(8); j > 0; --j) body.push(...statement(0));
    for (let j = 0; simd && j < locals.length; ++j) if (locals[j] == V && j != spare(V)) body.push(...constant(I32, 0xfe00 - 16 * j), 0x20, ...uleb(j), ...vec(11), 0, 0); // what JavaScript can't see has to get into memory
    if (simd) body.push(...constant(I32, 0xfe00), 0x23, 4, ...vec(11), 0, 0);
    body.push(...results.flatMap(t => expr(t, 0)), 0x0b); shape(params, results);
    funcs.push({ params, results, body: [...uleb(locals.length - params.length), ...REFS.flatMap(r => [1, 0x63, r]), ...locals.slice(params.length + REFS.length).flatMap(t => [1, t]), ...body] });
  }
  const section = (id, items) => { const b = [...uleb(items.length), ...items.flat()]; return [id, ...uleb(b.length), ...b]; }, name = s => [s.length, ...[...s].map(c => c.charCodeAt(0))], n = funcs.length;
  const bytes = [0, 0x61, 0x73, 0x6d, 1, 0, 0, 0, ...section(1, [[0x5f, FIELDS.length, ...FIELDS.flatMap(([, t]) => [t, 1])], [0x5e, I64, 1], [0x5e, 0x78, 1], ...simd ? [[0x5e, V, 1]] : [], ...shapes]), ...section(3, funcs.map(f => uleb(shape(f.params, f.results)))), ...section(4, [[0x70, 0, n]]), ...section(5, [[0, 1]]), ...section(13, [[0, EX]]),
    ...section(6, T.map(t => [t, 1, ...constant(t, value(t)), 0x0b])), ...section(7, [[...name("m"), 2, 0], ...T.map((_, i) => [...name("g" + i), 3, i]), ...funcs.map((_, i) => [...name("f" + i), 0, ...uleb(i)])]), ...section(9, [[0, 0x41, 0, 0x0b, n, ...funcs.map((_, i) => i)]]), ...section(10, funcs.map(f => [...uleb(f.body.length), ...f.body]))];
  return [new Uint8Array(bytes), funcs];
}

const show = v => typeof v == "bigint" ? BigInt.asUintN(64, v).toString(16) : Object.is(v, -0) ? "-0" : String(v);
for (seed = first; seed < first + count; ++seed) {
  x = Math.imul(seed, 0x9e3779b1) ^ 0x5bd1e995; let h = 0x811c9dc5; const note = s => { for (let i = 0; i < s.length; ++i) h = Math.imul(h ^ s.charCodeAt(i), 0x01000193); };
  const [bytes, funcs] = make(); let e;
  try { e = new WebAssembly.Instance(new WebAssembly.Module(bytes)).exports; } catch (error) { print(seed, "no module:", error.message); continue; }
  const memory = new Uint32Array(e.m.buffer); for (let i = 0; i < memory.length; ++i) memory[i] = rnd(4) ? 0 : rnd(2 ** 32);
  for (let turn = 0; turn < 6; ++turn) for (const [i, f] of funcs.entries()) {
    if (f.params.includes(V) || f.results.includes(V)) continue;
    const args = f.params.map(value); let r; try { r = show(e["f" + i](...args)); } catch (error) { r = error instanceof WebAssembly.RuntimeError ? "trap" : String(error); }
    note(r); if (src) { let m = 0; for (const v of memory) m = Math.imul(m ^ v, 0x01000193) ^ m >>> 15; print(" f" + i + "(" + args.map(show).join(", ") + ") =", r, "memory", (m >>> 0).toString(16), "globals", NUMBERS.map((_, j) => show(e["g" + j].value)).join(" ")); }
  }
  for (const v of memory) h = Math.imul(h ^ v, 0x01000193) ^ h >>> 15; for (let j = 0; j < 4; ++j) note(show(e["g" + j].value));
  print(seed, (h >>> 0).toString(16), bytes.length); if (given.includes("hex")) print([...bytes].map(b => b.toString(16).padStart(2, "0")).join(""));
}
