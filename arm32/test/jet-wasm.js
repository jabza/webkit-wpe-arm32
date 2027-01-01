// JetStream 2's WebAssembly programs, as its driver runs them: FILE.js's loader and FILE.wasm, in the folder we're in
var Module = { preRun: [], postRun: [], print() { }, printErr() { }, wasmBinary: new Uint8Array(read(arguments[0] + ".wasm", "binary")), totalDependencies: 0 }, top = { currentResolve() { } }, globalObject = this, out = print, started;
var benchmarkTime = () => 0, reportCompileTime = () => { started = true; }, reportRunTime = () => { if (started) out("done"); }, abort = e => { out("stopped", e); }; quit = () => { }; print = printErr = () => { };
load(arguments[0] + ".js"); Promise.resolve().then(() => doRun()).catch(e => out("error", e, e.stack));
