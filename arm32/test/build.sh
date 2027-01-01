#!/bin/bash
# build.sh [NAME] [cmake arguments]: builds the jsc shell for 32-bit ARM in $WORK/b/NAME (default: $CPU). JOBS= processes (default 2)
set -e
. "$(dirname "$0")/env.sh"
n=${1:-$CPU}; [ $# = 0 ] || shift
cmake -G Ninja -S "$WEBKIT_SRC" -B "$WORK/b/$n" -DCMAKE_TOOLCHAIN_FILE="$H/toolchain.cmake" -DPORT=JSCOnly -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_FLAGS_RELEASE="-O2 -DNDEBUG" -DCMAKE_C_FLAGS_RELEASE="-O2 -DNDEBUG" -DENABLE_API_TESTS=OFF -DDEVELOPER_MODE=OFF \
  -DNEVER_C_LOOP=ON "$@"
ninja -j"${JOBS:-2}" -C "$WORK/b/$n" jsc
