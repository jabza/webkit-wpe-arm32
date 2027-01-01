#!/bin/bash
# make-sysroot.sh: fetches ICU for armhf and unpacks it into ARMHF_SYSROOT, without installing it. For Ubuntu and Debian;
# armhf has to be a known architecture first (dpkg --add-architecture armhf, and a source that has it).
set -e
. "$(dirname "$0")/env.sh"
mkdir -p "$ARMHF_SYSROOT" "$WORK/deb"; cd "$WORK/deb"
apt-get download libicu-dev:armhf "$(apt-cache depends libicu-dev:armhf | awk '/Depends: libicu[0-9]/ {print $2; exit}')"
for d in *.deb; do dpkg-deb -x "$d" "$ARMHF_SYSROOT"; done
