// regexp-random.js SEED CASES [1]: random patterns and strings with a fixed seed; one line for each case (1: in full).
// Run it with the RegExp compiler on and off and compare the two outputs; where they differ, node --js-regexp-modifiers
// (another engine) tells who is right, though its modifiers, as in (?i:a), are new and have mistakes of their own.
const given = globalThis.process ? process.argv.slice(2) : arguments, print = globalThis.print || console.log;
let seed = (given[0] | 0) || 1; const cases = given[1] | 0, verbose = given[2] | 0;
function rnd(n) { seed ^= seed << 13; seed ^= seed >>> 17; seed ^= seed << 5; return (seed >>> 0) % n; }
const pick = a => a[rnd(a.length)];
const N = ["a", "b", "c", "A", "B", "0", "1", " ", "_", "-", "\n", "x", "s", "k"], L1 = ["\xe9", "\xc9", "\xdf", "\xff", "\xb5", "\xa0"], W = ["\u0142", "\u03a9", "\u03c9", "\u212a", "\u017f", "\u2028", "\u03bc"], S = ["\u{1f600}", "\u{10400}", "\u{10428}", "\ud83d", "\ude00"];
let simple = 0; let depth, groups, names, quantDepth, u, v, wide, nested, look;
function chr() { const r = rnd(20); if (r < 14) return pick(N); if (r < 17) return pick(L1); if (!wide) return pick(N); return r < 19 ? pick(W) : pick(S); }
function esc(c) { return /[\\^$.*+?()[\]{}|\/\-&]/.test(c) ? (u && c == "-" ? "\\x2d" : "\\" + c) : c == "\n" ? "\\n" : c == "\u2028" ? "\\u2028" : c; }
function cls() {
    const neg = rnd(3) == 0 ? "^" : ""; let s = "";
    if (v && rnd(3) == 0) return "[" + neg + pick(["\\w--\\d", "\\w&&[a-f]", "[a-z]--[bc]", "\\p{L}&&[\\x00-\\x7f]", "[0-9A-F]--[5-8]"]) + "]";
    for (let i = 1 + rnd(4); i--;) switch (rnd(8)) {
        case 0: s += pick(["\\d", "\\w", "\\s", "\\D", "\\W", "\\S"]); break;
        case 1: s += pick(["a-c", "0-5", "A-Z", "a-z", "\\x00-\\x1f", "\\xe0-\\xff", "b-x"]); break;
        case 2: if (wide) { s += u ? pick(["\\u{10000}-\\u{10500}", "\u03b1-\u03c9", "\\u0100-\\uffff"]) : pick(["\u03b1-\u03c9", "\\u0100-\\uffff"]); break; }
        default: s += esc(chr());
    }
    return "[" + neg + s + "]";
}
function atom() {
    const r = rnd(26);
    if (r < 9) { let s = ""; for (let i = 1 + rnd(3); i--;) s += esc(chr()); return s; }
    if (r < 10) return ".";
    if (r < 13) return pick(["\\d", "\\w", "\\s", "\\D", "\\W", "\\S"]);
    if (r < 16) return cls();
    if (r < 17 && u) return pick(["\\p{L}", "\\P{L}", "\\p{Lu}", "\\u{1f600}", "\\p{Script=Greek}"]);
    if (r < 18) return pick(["\\b", "\\B", "^", "$"]);
    if (r == 18 && groups && !simple) return "\\" + (1 + rnd(groups));
    if (r == 19 && names.length && !simple) return "\\k<" + pick(names) + ">";
    if (depth > 3) return esc(chr());
    depth++; let s;
    switch (rnd(8)) {
    case 0: case 1: groups++; s = "(" + alt() + ")"; break;
    case 2: case 3: s = "(?:" + alt() + ")"; break;
    case 4: { groups++; const n = "n" + groups; s = "(?<" + n + ">" + alt() + ")"; names.push(n); break; }
    case 5: look = 1; s = pick(["(?=", "(?!"]) + alt() + ")"; break;
    case 6: look = 1; s = pick(simple ? ["(?:", "(?!"] : ["(?<=", "(?<!"]) + alt() + ")"; break;
    case 7: s = pick(["(?i:", "(?-i:", "(?s:", "(?m-i:"]) + alt() + ")"; break;
    }
    depth--; return s;
}
function term() {
    if (rnd(5) < 2) {
        quantDepth++; if (quantDepth > 1) nested = 1; let a = atom(); quantDepth--;
        if (/^(\\b|\\B|\^|\$|\(\?=|\(\?!|\(\?<=|\(\?<!)/.test(a)) return a;
        if (simple && /^\((?!\?[=!])/.test(a)) return a + pick(["?", "??", "", ""]);
        if (simple && a.length > 1 && !/^(\\.|\[.*\]|\(.*\))$/s.test(a)) a = a[0] == "\\" ? "\\d" : a[0];
        if (a.length > 1 && !/^(\\.|\[.*\]|\(.*\))$/s.test(a)) a = "(?:" + a + ")";
        return a + pick(["*", "+", "?", "{2}", "{1,3}", "{0,2}", "{2,}", "{3}"]) + (rnd(3) ? "" : "?");
    }
    return atom();
}
function seq() { let s = ""; for (let i = 1 + rnd(4); i--;) s += term(); return s; }
function alt() { let s = seq(); while (rnd(4) == 0) s += "|" + (rnd(8) ? seq() : ""); return s; }
function str(n) { let s = ""; while (s.length < n) s += rnd(4) ? chr() : pick(["aaa", "bb", "abc", "ABC", "010", "  ", "ab\nab", "sS", "kK"]); return s; }
function h(x) { let r = 5381; for (let i = 0; i < x.length; i++) r = (r * 33 ^ x.charCodeAt(i)) | 0; return (r >>> 0).toString(36); }
let made = 0, tried = 0, hits = 0;
for (let c = 0; c < cases; c++) {
    depth = groups = quantDepth = nested = look = 0; names = [];
    simple = 1; const f = 2 + rnd(6); u = f == 0; v = f == 1; wide = rnd(3) == 0; u ||= v;
    let flags = (rnd(2) ? "g" : "") + (rnd(3) ? "" : "i") + (rnd(3) ? "" : "m") + (rnd(3) ? "" : "s") + (v ? "v" : u ? "u" : "") + (rnd(5) ? "" : "y") + (rnd(8) ? "" : "d");
    const p = alt(); let re; tried++;
    try { re = new RegExp(p, flags); } catch (e) { continue; }
    made++;
    let out = "";
    const subjects = [str(rnd(12)), str(nested ? 14 : 40), nested ? str(9) : rnd(6) ? str(90) : str(3000)];
    if (rnd(2)) { let lit = p.replace(/\\[nxubBkdDwWsSpP](\{[^}]*\}|<[^>]*>|\w*)|[\\^$.*+?()[\]{}|<>:=!-]/g, ""); subjects.push(lit.slice(0, nested ? 14 : 60)); }
    for (const t of subjects) {
        re.lastIndex = 0; let one = "";
        for (let k = 0; k < 12; k++) {
            const m = re.exec(t); if (!m) break; hits++;
            one += m.index + "," + re.lastIndex + ":" + m.map(x => x === undefined ? "U" : x.length + "'" + x.slice(0, 20)).join("|") + (m.groups ? Object.keys(m.groups).map(q => m.groups[q] === undefined ? "U" : m.groups[q].length).join() : "") + (m.indices ? JSON.stringify(m.indices) : "") + ";";
            if (!re.global && !re.sticky) break;
            if (m[0] === "") re.lastIndex++;
        }
        re.lastIndex = 0; one += "T" + re.test(t) + re.lastIndex; re.lastIndex = 0;
        one += "S" + t.search(re) + "R" + h(t.replace(re, "<$&$1>")) + "P" + h(t.split(re, 9).join("\0"));
        re.lastIndex = 0; if (rnd(4) == 0) one += "Q" + h(t.replace(re, (...a) => "[" + a.slice(0, 1 + groups).map(x => x === undefined ? "U" : x.length).join() + "]"));
        out += verbose ? one + "\n   " + JSON.stringify(t).slice(0, 300) + "\n  " : h(one) + " ";
    }
    print(c + " " + (verbose ? JSON.stringify(p) + " " + flags + "\n  " : h(p + flags) + " ") + out);
}
print("made " + made + " of " + tried + ", matches " + hits);
