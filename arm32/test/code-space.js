// code-space.js: what happens when the space for machine code runs out in the middle of a WebAssembly program: an error one can catch, or a dead process?
// jsc --jitMemoryReservationSize=4194304 code-space.js [-- how many of the 1500 functions to call]
const u = n => { const r = []; do { let b = n & 127; n >>>= 7; r.push(n ? b | 128 : b); } while (n); return r; }, sec = (k, b) => [k, ...u(b.length), ...b], F = 1500, say = typeof console !== "undefined" && console.log ? x => console.log(x) : print;
const one = [0, 0x20, 0]; for (let k = 0; k < 200; k++) one.push(0x41, k & 63, 0x6a, 0x41, 3, 0x6c, 0x41, 7, 0x73, 0x20, 0, 0x6a); one.push(0x0b); const body = [...u(one.length), ...one];
const all = [...u(F + 1)]; for (let k = 0; k < F; k++) for (const b of body) all.push(b);
const go = [0, 0x20, 0, 0x20, 0, 0x11, 0, 0, 0x0b]; all.push(...u(go.length), ...go);
const fn = [...u(F + 1)]; for (let k = 0; k <= F; k++) fn.push(0); const el = [1, 0, 0x41, 0, 0x0b, ...u(F)]; for (let k = 0; k < F; k++) el.push(...u(k));
const m = new WebAssembly.Module(new Uint8Array([0, 0x61, 0x73, 0x6d, 1, 0, 0, 0, ...sec(1, [1, 0x60, 1, 0x7f, 1, 0x7f]), ...sec(3, fn), ...sec(4, [1, 0x70, 0, ...u(F)]), ...sec(7, [1, 1, 0x67, 0, ...u(F)]), ...sec(9, el), ...sec(10, all)]));
const g = new WebAssembly.Instance(m).exports.g; let n = 0; const K = typeof arguments !== "undefined" && arguments.length === 1 ? +arguments[0] : F; try { for (; n < K; n++) g(n); say("all " + n + " functions ran"); } catch (e) { say("after " + n + " functions: " + e); }
