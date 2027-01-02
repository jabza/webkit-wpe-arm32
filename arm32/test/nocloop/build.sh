#!/bin/bash
# build.sh: makes insn.so, which counts instructions in QEMU, for no-c-loop.sh and speed.py. Needs gcc, pkg-config, libglib2.0-dev
# QEMU's own qemu-plugin.h of the same version as qemu-arm, which is fetched into $WORK, and a QEMU 9 or later that takes plugins.
# Ubuntu's and Debian's qemu-user doesn't. In QEMU's source: ./configure --target-list=arm-linux-user --enable-plugins && make,
# then QEMU=.../build/qemu-arm for all scripts here.
set -e
. "$(dirname "$0")/../env.sh"; cd "$(dirname "$0")"
"${QEMU:-qemu-arm}" -h | grep -q -- '^-plugin' || { echo "${QEMU:-qemu-arm} takes no plugins, so it can't count. The top of $(basename "$0") says which QEMU can"; exit 1; }
v=$("${QEMU:-qemu-arm}" --version | sed -n '1s/.*version \([0-9.]*\).*/\1/p')
mkdir -p "$WORK/qemu-$v"
[ -s "$WORK/qemu-$v/qemu-plugin.h" ] || curl -sfL "https://raw.githubusercontent.com/qemu/qemu/v$v/include/qemu/qemu-plugin.h" -o "$WORK/qemu-$v/qemu-plugin.h" ||
  curl -sfL "https://raw.githubusercontent.com/qemu/qemu/v$v/include/plugins/qemu-plugin.h" -o "$WORK/qemu-$v/qemu-plugin.h"
gcc -shared -fPIC -O2 $(pkg-config --cflags glib-2.0) -I"$WORK/qemu-$v" -o insn.so insn.c
echo "made insn.so for QEMU $v"
