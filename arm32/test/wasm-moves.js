// wasm-moves.js: random ways to hand v128, f64, f32, i32 and i64 on: call, return_call, return_call_indirect, results of a function, parameters of a loop.
// With more of them than fit into registers, in another order, and shifted by 8 bytes. Right is what JavaScript works out itself.
// node wasm-moves.js [first seed] [how many] [plain]   or   jsc wasm-moves.js -- first how-many plain      (plain: without v128, for an engine that has no SIMD)
const A = typeof process !== "undefined" ? process.argv.slice(2) : typeof arguments !== "undefined" ? arguments : [], first = +(A[0] || 1), many = +(A[1] || 300), plain = A[2] === "plain", say = typeof console !== "undefined" && console.log ? x => console.log(x) : print;
let s = 0; const rnd = n => { s ^= s << 13; s ^= s >>> 17; s ^= s << 5; return (s >>> 0) % n; };
const T = { i32: [0x7f, 4, [0x28, 2], [0x36, 2]], i64: [0x7e, 8, [0x29, 3], [0x37, 3]], f32: [0x7d, 4, [0x2a, 2], [0x38, 2]], f64: [0x7c, 8, [0x2b, 3], [0x39, 3]], v128: [0x7b, 16, [0xfd, 0, 4], [0xfd, 11, 4]] };
const u = n => { const r = []; do { let b = n & 127; n >>>= 7; r.push(n ? b | 128 : b); } while (n); return r; }, i = n => { const r = []; for (;;) { const b = n & 127; n >>= 7; if (n === 0 && !(b & 64) || n === -1 && b & 64) { r.push(b); return r; } r.push(b | 128); } };
const vec = l => [...u(l.length), ...l.flat()], sec = (k, b) => [k, ...u(b.length), ...b], str = t => [...u(t.length), ...[...t].map(c => c.charCodeAt(0))], body = (loc, code) => { const b = [...vec(loc), ...code, 0x0b]; return [...u(b.length), ...b]; };
const load = (t, a) => [0x41, ...i(a), ...T[t][2], 0], KINDS = ["call", "tail", "indirect", "results", "loop", "direct", "direct"]; // direct: a tail call out of a function without parameters, its values straight from memory: the new ones land on the places of those that wait
function make(seed) {
  s = seed * 2654435761 >>> 0 || 1; for (let k = 0; k < 9; k++) rnd(2);
  const kind = KINDS[rnd(7)], names = plain ? ["f64", "f32", "i32", "i64", "f64"] : rnd(3) ? ["v128", "f64", "f32", "v128", "i32", "i64", "v128", "f64"] : ["v128", "f64"], n = 1 + rnd(24), from = [], to = [], order = [];
  for (let k = 0; k < n; k++) from.push(names[rnd(names.length)]);
  const m = rnd(4) ? n : 1 + rnd(24); // handed on: the same ones in another order, or some of them, some twice
  if (m === n) { for (let k = 0; k < n; k++) order.push(k); const how = rnd(3); if (how) for (let k = how === 1 ? 2 : n; k-- > 1;) { const a = rnd(n), b = rnd(n); [order[a], order[b]] = [order[b], order[a]]; } if (rnd(3) === 0) { const k = rnd(n); order.splice(k, 1); order.splice(rnd(n), 0, k); } } else for (let k = 0; k < m; k++) order.push(rnd(n));
  for (const k of order) to.push(from[k]);
  const store = (list, at, get) => list.flatMap((t, k) => [0x41, ...i(at + 16 * k), ...get(k), ...T[t][3], 0]), G = k => [0x20, ...u(k)], give = order.flatMap(G), ty = l => vec(l.map(t => [T[t][0]])), many = kind === "results";
  // types: 0 from -> (to, if it gives results), 1 to -> (), 2 () -> (), 3 to -> to
  const types = [[0x60, ...ty(from), ...(many ? ty(to) : [0])], [0x60, ...ty(to), 0], [0x60, 0, 0], [0x60, ...ty(to), 0]];
  const locals = to.map(t => [1, T[t][0]]), set = base => to.map((_, k) => [0x21, ...u(base + to.length - 1 - k)]).flat();
  const a = kind === "call" ? [...give, 0x10, 1] : kind === "tail" ? [...give, 0x12, 1] : kind === "direct" ? [0] : kind === "indirect" ? [...give, 0x41, 0, 0x13, 1, 0] : many ? give : [...give, 0x03, 1, ...set(n), ...store(to, 4096, k => G(n + k)), 0x0b];
  const b = store(to, 4096, G), start = kind === "direct" ? [...order.flatMap((f, k) => load(from[f], 16 * f)), 0x12, 1] : [...from.flatMap((t, k) => load(t, 16 * k)), 0x10, 0, ...(many ? [...set(0), ...store(to, 4096, G)] : [])];
  const bytes = new Uint8Array([0, 0x61, 0x73, 0x6d, 1, 0, 0, 0, ...sec(1, vec(types)), ...sec(3, vec([[0], [1], [2]])), ...sec(4, [1, 0x70, 0, 1]), ...sec(5, [1, 0, 1]), ...sec(7, vec([[...str("m"), 2, 0], [...str("s"), 0, 2]])), ...sec(9, [1, 0, 0x41, 0, 0x0b, 1, 1]), ...sec(10, vec([body(kind === "loop" ? locals : [], a), body([], b), body(many ? locals : [], start)]))]);
  return { kind, from, to, order, bytes };
}
let wrong = 0, by = {};
for (let seed = first; seed < first + many; seed++) {
  const c = make(seed); by[c.kind] = by[c.kind] || [0, 0]; by[c.kind][0]++; let bad = "";
  try {
    const x = new WebAssembly.Instance(new WebAssembly.Module(c.bytes)).exports, m = new Uint8Array(x.m.buffer); for (let k = 0; k < 16 * c.from.length; k++) m[k] = 1 + (k * 7 + seed) % 120; // never a NaN
    x.s(); c.order.forEach((f, k) => { for (let b = 0; b < T[c.to[k]][1]; b++) if (!bad && m[4096 + 16 * k + b] !== m[16 * f + b]) bad = `value ${k} (${c.to[k]}) byte ${b}`; });
  } catch (e) { bad = String(e); }
  if (bad) { wrong++; by[c.kind][1]++; if (wrong < 9) say(`WRONG seed ${seed} ${c.kind} (${c.from}) -> [${c.order}]: ${bad}`); }
}
say(`${many} programs, ${wrong} wrong; by kind, tried and wrong: ${JSON.stringify(by)}`);
if (wrong) throw new Error("WebAssembly argument or result mismatch");
