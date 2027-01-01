//@ runDefault("--useRegExpJIT=0")
//@ runDefault

// U+212A (the sign for Kelvin), U+017F (long s), U+1E9E, U+2126 and U+0131 have another case in Unicode, but without the
// flag u or v they match only themselves: Canonicalize() never goes from a letter above U+007F to one below, and
// "K".toUpperCase() is no U+212A.
function shouldBe(actual, expected, what) {
    if (actual !== expected)
        throw new Error(what + ": " + actual + " instead of " + expected);
}

const cases = [
    ["\u212a", ["k", "K"], true],
    ["\u017f", ["s", "S"], true],
    ["\u1e9e", ["\xdf"], true],
    ["\u2126", ["\u03c9", "\u03a9"], true],
    ["\u0131", ["i", "I"], false],
    ["\u0130", ["i", "I"], false],
];

for (const [letter, others, twinsInUnicode] of cases) {
    for (const other of others) {
        for (const subject of [other, other + "\u0142", "x".repeat(50) + other + "\u0142"]) {
            for (const quantifier of ["", "+", "+?", "{1}", "{1,2}", "{1,2}?"]) {
                const what = JSON.stringify(letter + quantifier) + " in " + JSON.stringify(subject);
                shouldBe(new RegExp(letter + quantifier, "i").test(subject), false, what);
                shouldBe(new RegExp(letter + quantifier, "iu").test(subject), twinsInUnicode, what + " with u");
                shouldBe(new RegExp("(?<=" + letter + quantifier + ")", "i").test(subject), false, what + " behind");
            }
            shouldBe(new RegExp(letter + "*$", "i").exec(other + other).index, 2, letter + "*$");
        }
        shouldBe(new RegExp(other, "i").test(letter + "\u0142"), false, other + " in " + letter);
    }
    shouldBe(new RegExp(letter, "i").test(letter), true, letter);
}

shouldBe(/k+/i.exec("aKkK\u212a")[0], "KkK", "k+");
shouldBe(/\u03c9+/i.exec("a\u03c9\u03a9\u2126")[0], "\u03c9\u03a9", "\u03c9+");
