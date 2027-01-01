// jsc jsrandom.js -- FIRST COUNT: makes random programs (the same ones for the same numbers), runs each one many times
// over and prints one line per program with a sum of everything it computed. Run it with the compilers off
// (JSC_useJIT=0) and on, and compare the lines: see random.sh.
const first = +(arguments[0] || 0), count = +(arguments[1] || 50);
let seed; const R = (n) => { seed = Math.imul(seed ^ (seed >>> 15), 0x2c1b3c6d) + 0x9e3779b9 | 0; let z = Math.imul(seed ^ (seed >>> 13), 0x297a2d39); return ((z ^ (z >>> 16)) >>> 0) % n; };
const P = (...a) => a[R(a.length)];
const lit = () => P('0', '1', '-1', '2', '3', '7', '31', '32', '255', '65536', '1000003', '2147483647', '-2147483648', '4294967295', '0.5', '-0', '1.5', '5.42', '1e10', '9007199254740991', '1e300', 'NaN', 'Infinity', 'true', 'null', 'undefined', '"a"', '"12"', '""', '12n', '"xyz"', '-7n', '123456789012345678901234567890n');
const V = () => P('a', 'b', 'c', 'd', 'x', 'y');
const bin = () => P('+', '+', '-', '-', '*', '*', '/', '%', '&', '|', '^', '>>', '>>>'), cmp = () => P('<', '<=', '>', '>=', '==', '!=', '===', '!==');
const prop = () => P('p', 'q', 'r', 's', 'length');
function E(d) {
    if (d <= 0) return P(V, V, V, lit)();
    const e = () => E(d - 1);
    switch (R(31)) {
    case 0: case 1: case 2: case 3: case 4: case 5: return `S(() => ${e()} ${bin()} ${e()})`;
    case 30: return `S(() => { const l = ${e()}, r = ${e()}; return l << (typeof r === 'bigint' ? r & 63n : r); })`;
    case 6: case 7: case 8: return `(N(${e()}) ${P('+', '-', '*', '/', '%', '&', '|', '^', '<<', '>>', '>>>', '**')} N(${e()}))`;
    case 9: case 10: return `(${e()} ${cmp()} ${e()})`.replace(/^/, 'C(() => ') + ')';
    case 11: return `(${e()} ? ${e()} : ${e()})`;
    case 12: return `Math.${P('floor', 'ceil', 'round', 'trunc', 'abs', 'sqrt', 'sign', 'fround', 'clz32')}(N(${e()}))`;
    case 13: return `Math.${P('min', 'max', 'imul', 'pow')}(N(${e()}), N(${e()}))`;
    case 14: case 15: return `o.${prop()}`;
    case 16: return `T(${e()}).${prop()}`;
    case 17: return `arr[N(${e()}) & 7]`;
    case 18: return `typed[N(${e()}) & 15]`;
    case 19: return `f64[N(${e()}) & 7]`;
    case 20: return `str(${e()}).${P('length', 'charCodeAt(1)', 'slice(0, 5)', 'toUpperCase()', 'indexOf("1")', 'substring(1, 4)', 'at(0)')}`;
    case 21: return `(${P('-', '~', '+', '!')}N(${e()}))`;
    case 22: return `poly[N(${e()}) & 3].${prop()}`;
    case 23: return `H${R(3)}(${e()}, ${e()})`;
    case 24: return `(typeof ${e()})`;
    case 25: return `(N(${e()}) | 0)`;
    case 26: return `[${e()}, ${e()}, ${e()}].${P('length', 'indexOf(3)', 'join("-").length', 'map(z => N(z) + 1)[1]', 'reduce((s, z) => N(s) + N(z), 0)')}`;
    case 27: return `priv.${P('get()', `add(N(${e()}))`, 'v', 'constructor.name')}`;
    case 28: return `(${P('"p"', '"q"', '"zz"', '1')} in o ? ${e()} : ${e()})`;
    default: return `map.get(N(${e()}) & 7)`;
    }
}
function St(d) {
    switch (R(16)) {
    case 0: case 1: case 2: case 3: return `${V()} = ${E(3)};`;
    case 4: return `if (${E(2)}) { ${St(d - 1)} } else { ${St(d - 1)} }`;
    case 5: if (d > 0) return `for (let k = 0; k < ${1 + R(6)}; k++) { x = k; ${St(d - 1)} ${St(d - 1)} ${P('', 'if (N(a) > 1e6) break;', 'if (k & 1) continue;')} ${St(0)} }`;
    case 6: return `o.${P('p', 'q', 'r', 's')} = ${E(2)};`;
    case 7: return `arr[N(${E(1)}) & 7] = ${E(2)};`;
    case 8: return `typed[N(${E(1)}) & 15] = N(${E(2)});`;
    case 9: return `f64[N(${E(1)}) & 7] = N(${E(2)});`;
    case 10: return `try { ${St(d - 1)} if (N(${E(1)}) > 3) throw ${E(1)}; ${St(d - 1)} } catch (e) { b = e; } finally { c = N(c) + 1; }`;
    case 11: return `switch (N(${E(1)}) & 3) { case 0: ${St(0)} break; case 1: ${St(0)} case 2: ${St(0)} break; default: ${St(0)} }`;
    case 12: return `poly[N(${E(1)}) & 3].${P('p', 'q')} = ${E(2)};`;
    case 13: return `map.set(N(${E(1)}) & 7, ${E(2)});`;
    case 14: return `[${V()}, ${V()}] = [${E(1)}, ${E(1)}];`;
    default: return `for (const z of [${E(1)}, ${E(1)}, ...gen(N(${E(1)}) & 3)]) { y = N(y) + N(z); }`;
    }
}
const bits = new DataView(new ArrayBuffer(8));
const show = (v) => { const t = typeof v; if (t === 'number') { if (v !== v) return 'NaN'; bits.setFloat64(0, v); return 'n' + bits.getInt32(0).toString(36) + bits.getInt32(4).toString(36); } if (t === 'string') return 's' + v.length + v.slice(0, 40); if (t === 'object' && v) return 'o'; if (t === 'function') return 'f'; return t + String(v); };
const helpers = `
const N = (v) => { switch (typeof v) { case 'number': return v; case 'string': return +v; case 'bigint': return Number(BigInt.asIntN(40, v)); case 'boolean': return v ? 1 : 0; case 'undefined': return NaN; default: return v ? 9 : 0; } };
const S = (f) => { try { const v = f(); if (typeof v === 'bigint') return BigInt.asIntN(200, v); if (typeof v === 'string' && v.length > 200) return v.slice(0, 50); return v; } catch (e) { return e.name; } };
const C = (f) => { try { return f(); } catch (e) { return false; } };
const T = (v) => v === null || v === undefined ? { p: 1, length: 2 } : v;
const K = (a, b) => N(a) + N(b);
const str = (v) => typeof v === 'object' ? 'obj' : String(v);
function* gen(n) { for (let i = 0; i < n; i++) yield i * 1.5; }
class Priv { #n = 1; v = 2; get() { return this.#n; } add(k) { this.#n = (this.#n + k) | 0; return #n in this ? this.#n : 0; } }
class Sub extends Priv { get() { return super.get() + 1; } }`;
for (let s = first; s < first + count; s++) {
    seed = Math.imul(s + 1, 0x9e3779b1) | 0; for (let i = 0; i < 5; i++) R(2);
    const body = Array.from({ length: 4 + R(6) }, () => St(2)).join('\n  ');
    const src = `${helpers}
${[0, 1, 2].map(i => `function H${i}(a, b) { let c = 1, d = 2, x = 3, y = 4; const o = { p: a, q: b, r: 3, s: 4 }, arr = [1, 2.5, a, 'z', b, 6, 7, 8], typed = I, f64 = D, poly = L, priv = W, map = M; ${St(0).replace(/H\d\(/g, 'K(')} return ${E(1).replace(/H\d\(/g, 'K(')}; }`).join('\n')}
const I = new ${P('Int32Array', 'Uint32Array', 'Uint8Array', 'Int16Array', 'Uint8ClampedArray')}(16), D = new Float64Array(8), L = [{ p: 1, q: 2 }, { q: 3, p: 4, length: 5 }, { r: 1, get p() { return 7; }, set p(v) { this.r = v; }, q: 1 }, Object.create({ p: 8, q: 9 })], W = ${P('new Priv', 'new Sub')}, M = new Map([[1, 2], [3, 'x']]);
function main(a, b, o, arr) { let c = 1, d = 2.5, x = 0, y = 0; const typed = I, f64 = D, poly = L, priv = W, map = M;
  ${body}
  return [a, b, c, d, x, y, o.p, o.q, o.r, o.s, arr[0], arr[3], arr[7], typed[2], typed[9], f64[1], f64[6]]; }
return main;`;
    let main; try { main = new Function(src)(); } catch (e) { print(s, 'does not compile', e.message); continue; }
    let h = 0; const args = [[1, 2], [3, 4], [100, 7], [0.5, 2], [-0, 1e10], ['12', 3], [5n, 2n], [null, true], [2147483647, 1], [undefined, 'q']];
    for (let i = 0; i < 400; i++) {
        const [p, q] = i < 300 ? args[(i >> 5) % 3] : args[i % args.length];
        let r; try { r = main(p, q, { p: i & 15, q: 2, r: 'r', s: 1.25 }, [1, 2, 3, 4.5, 5, 6, 7, i]).map(show).join(); } catch (e) { r = 'E' + e.name; }
        for (let j = 0; j < r.length; j++) h = Math.imul(h ^ r.charCodeAt(j), 16777619);
        if (arguments[2] !== undefined) print(i, r);
    }
    print(s, (h >>> 0).toString(16)); if (arguments[2] === 'src') print(src);
}
