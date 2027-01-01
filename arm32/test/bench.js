// jsc bench.js -- NAME: one piece of fixed work per name, the same in every build; prints its result. See bench.sh.
const B = {
    empty() { return 0; },
    objects() { // property reads and writes, small objects, methods: what pages do most
        class T { constructor(i, n) { this.id = i; this.next = n; this.count = 0; this.state = 1; } run(q) { this.count++; this.state = (this.state * 5 + q) & 0xffff; return this.next; } }
        class U extends T { run(q) { this.count += 2; return super.run(q ^ 3); } }
        let l = null, first; for (let i = 0; i < 60; i++) { l = i % 3 ? new T(i, l) : new U(i, l); if (!i) first = l; } first.next = l;
        let t = l; for (let i = 0; i < 400000; i++) t = t.run(i); let s = 0; for (let i = 0; i < 60; i++) { s = (s * 31 + t.state + t.count) | 0; t = t.next; } return s; },
    shapes() { // the same property on many kinds of object
        const os = []; for (let i = 0; i < 12; i++) { const o = {}; for (let k = 0; k < i; k++) o['k' + k] = k; o.v = i; os.push(o); }
        let s = 0; for (let i = 0; i < 200000; i++) { const o = os[i % 12]; s = (s + o.v) | 0; o.v = s & 255; } return s; },
    floats() { // the numbers of planets around a sun
        const b = [[0, 0, 0, 0, 0, 0, 39.4], [4.8, -1.1, -.1, .6, 2.8, -.02, .03], [8.3, 4.1, -.4, -1, 1.8, .008, .01], [12.8, -15.1, -.2, 1, .8, -.01, .001]].map(([x, y, z, vx, vy, vz, m]) => ({ x, y, z, vx, vy, vz, m }));
        for (let n = 0; n < 12000; n++) { for (let i = 0; i < 4; i++) { const p = b[i]; for (let j = i + 1; j < 4; j++) { const q = b[j], dx = p.x - q.x, dy = p.y - q.y, dz = p.z - q.z, d = dx * dx + dy * dy + dz * dz, m = .01 / (d * Math.sqrt(d)); p.vx -= dx * q.m * m; p.vy -= dy * q.m * m; p.vz -= dz * q.m * m; q.vx += dx * p.m * m; q.vy += dy * p.m * m; q.vz += dz * p.m * m; } } for (const p of b) { p.x += .01 * p.vx; p.y += .01 * p.vy; p.z += .01 * p.vz; } }
        return b[1].x; },
    typed() { // sums over an array of bytes, as for a picture
        const a = new Uint8Array(65536); let h = 1; for (let r = 0; r < 12; r++) for (let i = 0; i < a.length; i++) { h = Math.imul(h, 16777619) ^ i; a[i] = (a[i] + h) & 255; } let s = 0; for (const x of a) s += x; return s; },
    strings() { let s = '', n = 0; for (let i = 0; i < 12000; i++) { s += String.fromCharCode(97 + i % 26) + i; if (s.length > 2000) { n += s.split('a').map(x => x.toUpperCase()).join('-').length + s.indexOf('zz') + s.charCodeAt(77); s = s.slice(1000); } } return n; },
    arrays() { let s = 0; for (let r = 0; r < 40; r++) { const a = Array.from({ length: 1000 }, (_, i) => (i * 7919 + r) % 1009); a.sort((x, y) => x - y); s += a.filter(x => x & 1).map(x => x * 2).reduce((x, y) => x + y, 0); const b = [...a]; while (b.length > 900) { b.push(b.shift() + 1); b.pop(); } s += b.length; } return s; },
    maps() { const m = new Map, z = new Set; let s = 0; for (let i = 0; i < 60000; i++) { const k = (i * 31) % 997; m.set(k, (m.get(k) || 0) + i); z.add('k' + (k & 63)); } for (const [k, v] of m) s = (s + k * v) | 0; return s + z.size; },
    closures() { const c = (n) => { let v = n; return { up: () => ++v, get: () => v }; }; let s = 0; for (let i = 0; i < 30000; i++) { const k = c(i); k.up(); k.up(); s = (s + k.get()) | 0; } return s; },
    generators() { function* g(n) { for (let i = 0; i < n; i++) yield i; } let s = 0; for (let r = 0; r < 300; r++) for (const x of g(100)) s += x; return s; },
    json() { let o = { a: [1, 2.5, 'x', null, true], b: { c: 'text', d: [{ e: 1 }, { e: 2 }] } }, n = 0; for (let i = 0; i < 3000; i++) { const t = JSON.stringify(o); n += t.length; o = JSON.parse(t); o.b.d[0].e = i & 7; } return n; },
    regexp() { let n = 0; const t = 'date 2026-12-31, mail nobody@example.org, number 14.074 MHz; '.repeat(20); for (let i = 0; i < 40; i++) { n += (t.match(/\d+(\.\d+)?/g) || []).length; n += t.replace(/[aeiou]/g, 'x').length; } return n; },
    exceptions() { let n = 0; for (let i = 0; i < 20000; i++) { try { if (i % 5 === 0) throw new Error('x'); n++; } catch (e) { n += 2; } finally { n++; } } return n; },
    calls() { const f = (n) => n < 2 ? n : f(n - 1) + f(n - 2); return f(24); },
    wasm() { // whole numbers, 64-bit numbers, floats and memory in WebAssembly
        const c = [3, 2, 0x7f, 1, 0x7e, 1, 0x7c, 0x03, 0x40, 0x20, 2, 0x20, 1, 0x7c, 0x42, 0x83, 0x80, 0x80, 0x08, 0x7e, 0x42, 7, 0x85, 0x21, 2, 0x20, 1, 0xa7, 0x41, 0xf8, 0xff, 3, 0x71, 0x22, 3, 0x20, 3, 0x29, 3, 0, 0x20, 2, 0x7c, 0x37, 3, 0, 0x20, 4, 0x44, 0, 0, 0, 0, 0, 0, 0xf0, 0x3f, 0xa0, 0x21, 4, 0x20, 1, 0x42, 1, 0x7c, 0x22, 1, 0x20, 0, 0xac, 0x53, 0x0d, 0, 0x0b, 0x20, 2, 0xa7, 0x20, 4, 0xaa, 0x6a, 0x0b];
        c.splice(0, 7, 4, 1, 0x7e, 1, 0x7e, 1, 0x7f, 1, 0x7c);
        const m = new Uint8Array([0, 97, 115, 109, 1, 0, 0, 0, 1, 6, 1, 0x60, 1, 0x7f, 1, 0x7f, 3, 2, 1, 0, 5, 3, 1, 0, 1, 7, 5, 1, 1, 102, 0, 0, 10, c.length + 2 > 127 ? 0 : c.length + 2, 1, c.length, ...c]);
        const f = new WebAssembly.Instance(new WebAssembly.Module(m)).exports.f; let s = 0; for (let i = 0; i < times; i++) s = (s + f(100000)) | 0; return s; } };
const times = +arguments[1] || 4, n = arguments[0]; let r = B[n](); print(n, r);
