# For every 32-bit ARM: JavaScript and WebAssembly are compiled, and CMake stops if a compiler stays off.
# ENABLE_WEBASSEMBLY_BBQJIT shows OFF in CMake's cache all the same; PlatformEnable.h switches it on.
# cmake -C arm32/profiles/arm32.cmake ...    A later -D on the command line wins.
set(NEVER_C_LOOP ON CACHE BOOL "")
set(ENABLE_C_LOOP OFF CACHE BOOL "")
set(ENABLE_JIT ON CACHE BOOL "")
set(ENABLE_DFG_JIT ON CACHE BOOL "")
set(ENABLE_WEBASSEMBLY ON CACHE BOOL "")
