#!/bin/bash
# make-sysroot.sh: fetches ICU for armhf and unpacks it into ARMHF_SYSROOT, without installing it. For Ubuntu and Debian;
# armhf has to be a known architecture first, and the script says how if it isn't.
set -e
. "$(dirname "$0")/env.sh"
if ! apt-cache show libicu-dev:armhf > /dev/null 2>&1; then
    . /etc/os-release # only Ubuntu and what comes from it has UBUNTU_CODENAME
    echo "apt doesn't know the packages for armhf. Do this once, then start again:"
    echo "  sudo dpkg --add-architecture armhf"
    [ -z "$UBUNTU_CODENAME" ] || echo "  echo 'deb [arch=armhf] http://ports.ubuntu.com/ubuntu-ports $UBUNTU_CODENAME main universe' | sudo tee /etc/apt/sources.list.d/armhf.list"
    echo "  sudo apt update"
    [ -z "$UBUNTU_CODENAME" ] || echo "Ubuntu keeps them on that server of its own. That the usual ones have nothing for armhf is an error that does no harm."
    exit 1
fi
mkdir -p "$ARMHF_SYSROOT" "$WORK/deb"; cd "$WORK/deb"
apt-get download libicu-dev:armhf "$(apt-cache depends libicu-dev:armhf | awk '/Depends: libicu[0-9]/ {print $2; exit}')"
for d in *.deb; do dpkg-deb -x "$d" "$ARMHF_SYSROOT"; done
