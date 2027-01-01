#!/bin/bash
# fetch.sh PATH ...: brings folders of WebKit's own tree that this repository leaves out (left-out.txt), in the same state as
# `upstream`, into $WORK/more (default: arm32/work/more). Only what is asked for is downloaded.
#   arm32/fetch.sh PerformanceTests/JetStream2 PerformanceTests/SunSpider                # for test/speed.py
#   arm32/fetch.sh LayoutTests/fast/regex LayoutTests/js/script-tests LayoutTests/resources    # for test/tests.py
set -euo pipefail
. "$(dirname "$0")/test/env.sh"
[ $# -gt 0 ] || { sed -n '2,5s/^# //p' "$0"; exit 2; }
read -r commit _ < "$(dirname "$0")/UPSTREAM"
m=$WORK/more
[ -d "$m/.git" ] || { git init -q "$m"; git -C "$m" remote add origin "${WEBKIT_URL:-https://github.com/WebKit/WebKit}"
  git -C "$m" config remote.origin.promisor true; git -C "$m" config remote.origin.partialclonefilter blob:none; }
git -C "$m" cat-file -e "$commit^{commit}" 2>/dev/null || git -C "$m" fetch -q --depth 1 --no-tags --filter=blob:none origin "$commit"
git -C "$m" sparse-checkout add --no-cone "${@/#//}" 2>/dev/null || git -C "$m" sparse-checkout set --no-cone "${@/#//}"
git -C "$m" -c advice.detachedHead=false checkout -q "$commit"
echo "in $m: $*"
