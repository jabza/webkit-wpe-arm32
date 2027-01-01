// array["length"] = n through the inline cache has to borrow registers on 32-bit, and has to give them back: also when it
// then turns out that the cache can't do it and the slow path needs the name.

function shouldBe(actual, expected, what) {
    if (actual !== expected)
        throw new Error(`${what}: expected ${expected}, got ${actual}`);
}

const makers = {
    int32: () => [1, 2, 3, 4, 5],
    double: () => [1.5, 2.5, 3.5, 4.5, 5.5],
    contiguous: () => ["a", "b", {}, null, 5],
};

function store(array, name, n) { array[name] = n; return name; }
noInline(store);

// The same with much to keep alive around it.
function storeBusy(array, name, n, p, q, r, s, t) {
    let a = p + 1, b = q + 2, c = r + 3, d = s + 4, e = t + 5, f = p ^ q, g = r ^ s;
    array[name] = n;
    return name + (a + b + c + d + e + f + g) + name;
}
noInline(storeBusy);

for (let i = 0; i < testLoopCount; ++i) {
    for (const kind in makers) {
        for (const n of [2, 0, 5, 7, "3"]) { // shorter, empty, the same, longer, no number
            const a = makers[kind](), b = makers[kind]();
            shouldBe(store(a, "length", n), "length", `${kind}, ${n}: the name`);
            shouldBe(a.length, Number(n), `${kind}, ${n}: the length`);
            shouldBe(a[1] === undefined, Number(n) < 2, `${kind}, ${n}: what stays`);
            shouldBe(a[n], undefined, `${kind}, ${n}: what goes`);
            shouldBe(Object.keys(a).length, Math.min(5, Number(n)), `${kind}, ${n}: how many stay`);
            shouldBe(storeBusy(b, "length", n, i, 2, 3, 4, 5), "length" + ((i + 1) + 4 + 6 + 8 + 10 + (i ^ 2) + 7) + "length", `${kind}, ${n}: what was alive`);
            shouldBe(b.length, Number(n), `${kind}, ${n}: the length, busy`);
        }
    }
}

let thrown = null;
const a = [1, 2, 3];
try { store(a, "length", -1); } catch (e) { thrown = e; }
shouldBe(thrown instanceof RangeError, true, "a length of -1");
shouldBe(a.length, 3, "the length after that");
