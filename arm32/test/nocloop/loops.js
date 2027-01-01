// The loops of no-c-loop.sh. It puts a line "const piece = ..., turns = ...;" in front. Prints one line of JSON: what the piece
// works out and, where instructions can't be counted, how long one turn takes (ns).
(function () {
    const now = () => Date.now();
    function plain(n) { let s = 7; for (let i = 0; i < n; ++i) s = (Math.imul(s, 31) + (i ^ (s >>> 3))) | 0; return s; }
    function get(o) { return o.x + o.y + o.x + o.y + o.x + o.y + o.x + o.y + o.x + o.y + o.x + o.y; } // reads through property caches
    function put(o, v) { o.x = v; o.y = v; o.x = v; o.y = v; o.x = v; o.y = v; }                      // writes through them
    function props(n) {
        const a = [{ x: 1, y: 2 }, { y: 3, x: 4 }, { z: 0, x: 5, y: 6 }];
        let s = 0;
        for (let i = 0; i < n; ++i) { const o = a[i % 3]; s = (s + get(o)) | 0; put(o, i & 15); }
        return s;
    }
    // (func (export "f") (param i32) (result i32) ...): the plain loop, in WebAssembly
    const bytes = new Uint8Array([0, 97, 115, 109, 1, 0, 0, 0, 1, 6, 1, 96, 1, 127, 1, 127, 3, 2, 1, 0, 7, 5, 1, 1, 102, 0, 0, 10, 43, 1, 41, 1, 2, 127, 65, 7, 33, 1,
        3, 64, 32, 1, 65, 31, 108, 32, 2, 32, 1, 65, 3, 118, 115, 106, 33, 1, 32, 2, 65, 1, 106, 34, 2, 32, 0, 73, 13, 0, 11, 32, 1, 11]);
    const out = {};
    try {
        const f = piece === 'plain' ? plain : piece === 'props' ? props
            : typeof WebAssembly === 'undefined' ? null : new WebAssembly.Instance(new WebAssembly.Module(bytes)).exports.f;
        if (!f) out.error = 'there is no WebAssembly';
        else {
            for (let i = 0; i < 6; ++i) f(20000); // enough to be compiled, in the foreground at once
            let t = now();
            if (turns > 0) { out.is = f(turns); out.ns = (now() - t) * 1e6 / turns; }
            else while (now() - t < -turns * 1000) out.is = f(20000); // that many seconds, so that compilers in the background get their turn
        }
    } catch (e) { out.error = String(e); }
    const text = JSON.stringify(out);
    if (typeof print === 'function') print(text);
    return text;
})()
