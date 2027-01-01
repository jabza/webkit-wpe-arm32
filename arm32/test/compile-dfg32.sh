#!/bin/bash
# Run on a configured ARM Ninja build. Compile the non-unified translation
# unit so the header order of other DFG source files cannot hide a missing include.
set -eu
dir=${1:?usage: compile-dfg32.sh BUILD_DIR}
grep -Fxq '#define ENABLE_DFG_JIT 1' "$dir/cmakeconfig.h"
# GCC builds have it in JavaScriptCore.dir, Clang builds in JavaScriptCoreJIT.dir.
object=$(ninja -C "$dir" -t targets all | sed -n 's/^\(.*\/DFGSpeculativeJIT32_64\.cpp\.o\): .*/\1/p')
ninja -C "$dir" -j"${JOBS:-2}" "${object:?not in this build}"
