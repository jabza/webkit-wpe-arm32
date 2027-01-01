// after it: run it as often as the argument says
{ const b = new Benchmark(+arguments[0]); for (let i = 0; i < +arguments[0]; i++) { if (b.prepareForNextIteration) b.prepareForNextIteration(); b.runIteration(); } print('done'); }
