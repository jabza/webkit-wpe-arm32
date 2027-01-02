# Read by the scripts here. Set these first, or accept the defaults:
#   WEBKIT_SRC    the source to build and test                 (default: this repository)
#   ARMHF_SYSROOT folder that holds usr/ with ICU for armhf     (default: work/sysroot, see make-sysroot.sh)
#   WORK          where builds and logs go                      (default: arm32/work)
#   CPU           what to build for and to emulate              (default: cortex-a7)
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
export WORK=${WORK:-$(cd "$H/.." && pwd)/work} WEBKIT_SRC=${WEBKIT_SRC:-$(cd "$H/../.." && pwd)} CPU=${CPU:-cortex-a7}
export ARMHF_SYSROOT=${ARMHF_SYSROOT:-$WORK/sysroot}
mkdir -p "$WORK/log" "$WORK/tmp" "$WORK/b"
export TMPDIR=$WORK/tmp WK_USE_CCACHE=NO
# QEMU knows the 64-bit chips' 32-bit side only as "max", and no Cortex-A5, A12 or A17: here are the nearest it has.
# An A7 can divide and an A5 can't, so a wrong option for the A5 doesn't show here.
[ -n "${EMULATE:-}" ] || case $CPU in cortex-a[3-7][0-9]) EMULATE=max;; cortex-a5) EMULATE=cortex-a7;; cortex-a1[27]) EMULATE=cortex-a15;;
  *) EMULATE=$CPU;; esac; export EMULATE
