#!/bin/bash
# build.sh: makes insn.so, which counts instructions in QEMU, for no-c-loop.sh and speed.py. Needs gcc, pkg-config, libglib2.0-dev
# and QEMU's own qemu-plugin.h of the same version as qemu-arm, which is fetched into $WORK.
set -e
. "$(dirname "$0")/../env.sh"; cd "$(dirname "$0")"
v=$("${QEMU:-qemu-arm}" --version | sed -n '1s/.*version \([0-9.]*\).*/\1/p')
mkdir -p "$WORK/qemu-$v"
[ -s "$WORK/qemu-$v/qemu-plugin.h" ] || curl -sfL "https://raw.githubusercontent.com/qemu/qemu/v$v/include/qemu/qemu-plugin.h" -o "$WORK/qemu-$v/qemu-plugin.h" ||
  curl -sfL "https://raw.githubusercontent.com/qemu/qemu/v$v/include/plugins/qemu-plugin.h" -o "$WORK/qemu-$v/qemu-plugin.h"
gcc -shared -fPIC -O2 $(pkg-config --cflags glib-2.0) -I"$WORK/qemu-$v" -o insn.so insn.c
echo "made insn.so for QEMU $v"
