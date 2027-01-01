# What broke fast JavaScript on 32-bit ARM in March 2026

Read from WebKit's sources, then tried in our build (last section).

**1. `365ecfc0`, 9 March, bug 309395, 308910@main: "Combine HandlerIC with DataIC in PropertyInlineCache".** Property inline caches had three ways:

| Way | Who used it |
|---|---|
| Handlers | 64-bit only. `canUseHandlerIC()` in `Options.cpp` was false for `JSVALUE32_64` |
| Data without handlers: `useDataIC` true, `Options::useHandlerIC()` false | **Baseline and the unlinked DFG on 32-bit** |
| Repatching | The rest |

The change took the middle one away, as it had "bitrotted" and no longer worked on 64-bit, and sets `useHandlerIC = true` in `initializeFromUnlinkedPropertyInlineCache` and `initializeFromDFGUnlinkedPropertyInlineCache` for everybody. So 32-bit was sent to handlers it never had. Gone with it: `CodeBlock::useDataIC()`, `Options::useHandlerIC`, `InlineCacheHandler::createNonHandlerSlowPath` and `slowPathStartLocation` in the unlinked caches.

**2. The same day, bug 309496, "[ARMv7] Disable inline caching", was opened.** It went in on 13 March as "[ARMv7] Disable JIT" (`65307538`, 309239@main): "This is no longer working after recent breakage, disabling to keep EWS green".

**3. In between:** `d042d9b7` (12 March, bug 309568) split `PropertyInlineCache` into subclasses, handlers for Baseline and DFG, repatching for FTL "and 32-bit DFG". `d2c63be2` (10 March) added a cache for `RegExp#lastIndex`. `ffb03436` (6 March) only changed names (`StructureStubInfo` is now `PropertyInlineCache`).

**Two ways to mend it:** (a) give 32-bit its third way back in 2.54's new classes, or (b) write 32-bit handlers. "Give 32-bit its property inline caches back" and "The 32-bit DFG uses repatching inline caches" do (a), as that code was proven in 2.52.

## Tried

Each half was put back to what 2.54 does, one at a time, in our build:

- **Baseline sent to handlers again** (the first one undone): results stay right, but reading and writing properties takes as long as with `forceICFailure=1` (about 5,700 ns a turn against 1,100).
- **The DFG's caches taken from the handler list again** (the second one undone): the process aborts as soon as the DFG compiles a property access.

`useRegExpJIT` was off on 32-bit in 2.52 too, so that isn't something 2.54 lost. Here it's on.
