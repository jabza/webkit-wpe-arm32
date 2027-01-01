#!/bin/bash
# jsc.sh [jsc arguments]: runs the jsc built here on an emulated $CPU (QEMU's user mode).
#   NAME= the build (default $CPU), JSC= another jsc, QEMU= another qemu-arm, EMULATE= another processor for it, QEMU_MORE= more for QEMU
# Engine options also work as variables: JSC_useDFGJIT=0
. "$(dirname "$0")/env.sh"
exec "${QEMU:-qemu-arm}" -cpu "$EMULATE" $QEMU_MORE -L /usr/arm-linux-gnueabihf \
  -E LD_LIBRARY_PATH="$ARMHF_SYSROOT/usr/lib/arm-linux-gnueabihf" "${JSC:-$WORK/b/${NAME:-$CPU}/bin/jsc}" "$@"
