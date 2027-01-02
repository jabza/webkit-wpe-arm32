// before a piece of JetStream 2: what its driver gives it, and the same "random" numbers every time
// Math.random is WebKit's, from PerformanceTests/JetStream2/JetStreamDriver.js: Copyright (C) 2018-2024 Apple Inc. All rights reserved.
// BSD 2-Clause; conditions and disclaimer are in Source/WebCore/LICENSE-APPLE
var isInBrowser = false, performance = { now: () => preciseTime() * 1000 }, console = { log() { }, error: print, warn: print, assert(x, m) { if (!x) throw new Error(m); } };
{ let seed = 49734321; Math.random = () => { seed = ((seed + 0x7ed55d16) + (seed << 12)) & 0xffffffff; seed = ((seed ^ 0xc761c23c) ^ (seed >>> 19)) & 0xffffffff; seed = ((seed + 0x165667b1) + (seed << 5)) & 0xffffffff; seed = ((seed + 0xd3a2646c) ^ (seed << 9)) & 0xffffffff; seed = ((seed + 0xfd7046c5) + (seed << 3)) & 0xffffffff; seed = ((seed ^ 0xb55a4f09) ^ (seed >>> 16)) & 0xffffffff; return (seed & 0xfffffff) / 0x10000000; }; }
