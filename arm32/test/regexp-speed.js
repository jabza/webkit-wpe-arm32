// regexp-speed.js: time of typical patterns, one line each
const text = (() => { let s = ""; let x = 7; const w = ["the", "radio", "of", "Frequency", "145.500", "signal", "http://example.org/a?b=1&c=2", "<div class=\"box one\">", "</div>", "name@example.org", "2026-12-31", "\n", "  ", "function(a,b){return a+b}", "kHz", "and", "to", "\"quoted text\"", "#ff8800", "x1"]; while (s.length < 20000) { x = (x * 1103515245 + 12345) & 0x7fffffff; s += w[(x >> 8) % w.length] + " "; } return s; })();
const wide = text.slice(0, 10000) + "\u0142" + text.slice(10000);
const css = ".a > b:hover #id [x=\"y\"] , p::before ".repeat(30);
const T = [
 ["words", () => text.match(/\w+/g).length, 20],
 ["words 16 bit", () => wide.match(/\w+/g).length, 20],
 ["url", () => text.match(/https?:\/\/[^\s"'<>]+/g).length, 40],
 ["mail", () => text.match(/[\w.+-]+@[\w-]+\.[\w.]+/g).length, 10],
 ["date with groups", () => text.replace(/(\d{4})-(\d{2})-(\d{2})/g, "$3.$2.$1").length, 40],
 ["named groups", () => { let n = 0; for (const m of text.matchAll(/(?<y>\d{4})-(?<m>\d\d)/g)) n += m.groups.y.length; return n; }, 30],
 ["literal", () => text.split(/Frequency/).length, 100],
 ["no case", () => text.match(/frequency|RADIO/gi).length, 20],
 ["alternatives", () => text.match(/\b(?:the|of|and|to|a|in)\b/g).length, 20],
 ["tag", () => text.match(/<([a-z][\w-]*)\b[^>]*>/g).length, 40],
 ["trim", () => { let n = 0; for (let i = 0; i < 2000; i++) n += "   some text here  ".replace(/^\s+|\s+$/g, "").length; return n; }, 5],
 ["short test", () => { let n = 0; for (let i = 0; i < 5000; i++) n += /^[a-z]+\d$/.test(i & 1 ? "abcdef1" : "abcdef") ? 1 : 0; return n; }, 5],
 ["css (jquery)", () => { let n = 0, s = css, r = /^[\x20\t\r\n\f]*(?:([>+~])|([#.]?(?:\\.|[\w-]|[^\x00-\x7f])+)|\[[^\]]*\]|,|::?[\w-]+)/; for (let m; s && (m = r.exec(s)); s = s.slice(m[0].length)) n++; return n; }, 5],
 ["number", () => text.match(/[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?/g).length, 20],
 ["escape", () => text.replace(/[&<>"']/g, c => "&#" + c.charCodeAt(0) + ";").length, 20],
 ["quoted", () => text.match(/"(?:[^"\\]|\\.)*"/g).length, 20],
 ["repeated groups", () => text.match(/(?:[a-z]+\.)+[a-z]+/g).length, 10],
 ["back reference", () => (text.match(/(["']).*?\1/g) || []).length, 10],
 ["u flag", () => wide.match(/\p{L}+/gu).length, 5],
 ["once each (compile)", () => { let n = 0; for (let i = 0; i < 200; i++) n += new RegExp("ab" + i + "[c-f]+\\d*").test("xxab" + i + "cde12") ? 1 : 0; return n; }, 1],
];
const given = typeof arguments == "undefined" ? [] : arguments, only = given[0], f = +(given[1] || 1);
for (const [n, g, k] of T) { if (only && only != "all" && n != only) continue; g(); let best = 1e9, r; for (let i = 0; i < 5; i++) { const t = preciseTime(); for (let j = 0; j < k * f; j++) r = g(); best = Math.min(best, preciseTime() - t); } print(n.padEnd(22), String(r).padStart(7), (best * 1000 / k / f).toFixed(2), "ms"); }
