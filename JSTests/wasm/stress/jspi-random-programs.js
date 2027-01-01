//@ requireOptions("--useJSPI=1")

/*
 * Copyright (C) 2027 The webkit-wpe-arm32 contributors
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE CONTRIBUTORS ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
 * THE POSSIBILITY OF SUCH DAMAGE.
 */

import { compile } from "../wabt-wrapper.js"
import * as assert from "../assert.js"

// Random programs full of values, calls and imports. Each has to give the same whether its imports answer at once or
// suspend it, and whether it is suspended alone or with others.

const options = { sat_float_to_int: true, sign_extension: true };
const types = ["i32", "i64", "f32", "f64"];
const range = (count, f) => Array.from({ length: count }, (_, i) => f(i));

function createRandom(seed) {
    let state = seed >>> 0;
    return (limit) => {
        state = (Math.imul(state, 1103515245) + 12345) >>> 0;
        return (state >>> 8) % limit;
    };
}

const conversions = {
    i32i64: "i64.extend_i32_s", i32f32: "f32.convert_i32_s", i32f64: "f64.convert_i32_s",
    i64i32: "i32.wrap_i64", i64f32: "f32.convert_i64_s", i64f64: "f64.convert_i64_s",
    f32i32: "i32.trunc_sat_f32_s", f32i64: "i64.trunc_sat_f32_s", f32f64: "f64.promote_f32",
    f64i32: "i32.trunc_sat_f64_s", f64i64: "i64.trunc_sat_f64_s", f64f32: "f32.demote_f64",
};
const convert = (from, to, expression) => from === to ? expression : `(${conversions[from + to]} ${expression})`;

function createProgram(seed) {
    const random = createRandom(seed);
    const randomType = () => types[random(types.length)];
    const imports = range(3, () => ({ params: range(random(12), randomType), result: randomType() }));
    const functions = range(3 + random(6), () => ({ params: range(random(9), randomType), locals: range(1 + random(12), randomType), result: randomType() }));

    const body = (self) => {
        const { params, locals, result } = functions[self];
        const variables = [...params, ...locals];
        let calls = 0;
        const expression = (type, depth) => {
            const isFloat = type[0] === "f";
            const operands = (params) => params.map((param) => expression(param, depth + 2)).join(" ");
            switch (random(depth > 3 ? 2 : 9)) {
            case 0:
                return `(${type}.const ${isFloat ? (random(2000) - 1000) / 8 : random(100000) - 50000})`;
            case 1: {
                const index = random(variables.length);
                return convert(variables[index], type, `(local.get ${index})`);
            }
            case 2: {
                if (calls++ >= 4)
                    break;
                const callee = random(imports.length);
                return convert(imports[callee].result, type, `(call $import${callee} ${operands(imports[callee].params)})`);
            }
            case 3: {
                if (self + 1 >= functions.length || calls++ >= 4)
                    break;
                const callee = self + 1 + random(functions.length - self - 1);
                return convert(functions[callee].result, type, `(call $f${callee} ${operands(functions[callee].params)})`);
            }
            case 4:
                return `(if (result ${type}) ${expression("i32", depth + 1)} (then ${expression(type, depth + 1)}) (else ${expression(type, depth + 1)}))`;
            case 5: {
                const index = random(variables.length);
                return convert(variables[index], type, `(local.tee ${index} ${expression(variables[index], depth + 1)})`);
            }
            }
            return `(${type}.${["add", "sub", isFloat ? "sub" : "xor"][random(3)]} ${expression(type, depth + 1)} ${expression(type, depth + 1)})`;
        };
        const statements = range(3 + random(5), () => {
            const index = random(variables.length);
            return `(local.set ${index} ${expression(variables[index], 0)})`;
        });
        return [...statements, expression(result, 0)].join("\n");
    };

    const params = ({ params }) => params.length ? `(param ${params.join(" ")})` : "";
    const wat = `
    (module
      ${imports.map((f, i) => `(import "env" "import${i}" (func $import${i} ${params(f)} (result ${f.result})))`).join("\n")}
      ${functions.map((f, i) => `(func $f${i} ${params(f)} (result ${f.result}) (local ${f.locals.join(" ")}) ${body(i)})`).join("\n")}
      (export "f" (func $f0))
    )`;
    return { wat, imports, params: functions[0].params };
}

let suspensions = 0;

async function testProgram(seed) {
    const { wat, imports, params } = createProgram(seed);
    const module = await compile(wat, options);

    const answer = (index, values) => {
        let sum = index + 1;
        for (const value of values) {
            const integer = typeof value === "bigint" ? value ^ (value >> 32n) : Number.isFinite(value) ? BigInt(Math.trunc(value)) : 77n;
            sum = (Math.imul(sum, 31) + Number(BigInt.asIntN(32, integer))) | 0;
        }
        const type = imports[index].result;
        return type === "i64" ? BigInt(sum) * 0x100001n : type === "i32" ? sum : sum / 16;
    };
    const create = (wrap) => new WebAssembly.Instance(module, {
        env: Object.fromEntries(imports.map((_, index) => ["import" + index, wrap(index)]))
    }).exports.f;

    const expectedCalls = [], calls = [];
    const plain = create((index) => (...values) => {
        const result = answer(index, values);
        expectedCalls.push(index, ...values, result);
        return result;
    });
    const suspended = WebAssembly.promising(create((index) => new WebAssembly.Suspending((...values) => {
        const result = answer(index, values);
        calls.push(index, ...values, result);
        if (!(++suspensions % 50))
            gc();
        return suspensions % 3 ? Promise.resolve(result) : new Promise((resolve) => setTimeout(() => resolve(result), 0));
    })));

    const inputs = params.map((type, i) => type === "i64" ? BigInt(i * 77777 - seed) << 20n : type === "i32" ? i * 12345 - seed : i * 1.5 - seed);
    const expected = plain(...inputs);
    const name = `program ${seed}`;
    assert.eq(await suspended(...inputs), expected, name);
    assert.eq(calls.length, expectedCalls.length, name);
    calls.forEach((value, i) => assert.eq(value, expectedCalls[i], name));
    for (const result of await Promise.all(range(5, () => suspended(...inputs))))
        assert.eq(result, expected, name);
}

asyncTestStart(1);
(async function() {
    for (let seed = 1; seed <= 100; ++seed)
        await testProgram(seed);
})().then(asyncTestPassed, (error) => {
    print(error, error.stack);
    $vm.abort();
});
