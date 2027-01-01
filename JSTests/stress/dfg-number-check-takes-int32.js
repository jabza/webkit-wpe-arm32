//@ runDefault("--useConcurrentJIT=0")

// The DFG asks "is this a number?" of a RegExp's lastIndex, among others. On 32-bit it took an int32 for none: each
// function that holds such a check was thrown out at its first turn and compiled again.

function match(string) { return string.match(/b(c)/); }
noInline(match);

function test(string) { return /b(c)/.test(string); }
noInline(test);

function replace(string) { return string.replace(/b(c)/, "x"); }
noInline(replace);

function prototypeOf(value) { return Object.getPrototypeOf(value); }
noInline(prototypeOf);

function isNumberPrototype(value) { return prototypeOf(value) === Number.prototype; }

const cases = [
    [match, () => match("abcd")[1] === "c"],
    [test, () => test("abcd")],
    [replace, () => replace("abcd") === "axd"],
    [prototypeOf, i => isNumberPrototype(i & 1 ? i : i + 0.5)],
];

for (const [func, holds] of cases) {
    for (let i = 0; i < testLoopCount; ++i) {
        if (!holds(i))
            throw new Error(`${func.name}: wrong at turn ${i}`);
    }
    if (numberOfDFGCompiles(func) > 1)
        throw new Error(`${func.name}: compiled ${numberOfDFGCompiles(func)} times`);
}

// Something else than a number is still found.
for (const [value, prototype] of [["a", String.prototype], [true, Boolean.prototype], [{}, Object.prototype], [Symbol(), Symbol.prototype], [1n, BigInt.prototype], [NaN, Number.prototype], [-0, Number.prototype]]) {
    if (prototypeOf(value) !== prototype)
        throw new Error(`wrong prototype of ${String(value)}`);
}
for (const value of [null, undefined]) {
    let thrown = null;
    try { prototypeOf(value); } catch (e) { thrown = e; }
    if (!(thrown instanceof TypeError))
        throw new Error(`no TypeError for ${value}`);
}
