#!/bin/bash
# Pass a fresh build directory and the arguments for an ARM32 cross toolchain.
# Check the generated header, not just the requested CMake cache values.
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
dir=${1:?usage: jsc-without-capstone.sh BUILD_DIR [cmake arguments]}
shift
cmake -S "$root" -B "$dir" -G Ninja -C "$root/arm32/profiles/arm32.cmake" \
    -DPORT=JSCOnly -DENABLE_API_TESTS=OFF -DDEVELOPER_MODE=OFF -DUSE_CAPSTONE=OFF "$@"
for option in USE_CAPSTONE ENABLE_C_LOOP; do
    grep -Fxq "#define $option 0" "$dir/cmakeconfig.h"
done
for option in ENABLE_JIT ENABLE_DFG_JIT ENABLE_WEBASSEMBLY; do
    grep -Fxq "#define $option 1" "$dir/cmakeconfig.h"
done
echo "JSCOnly without Capstone OK"
