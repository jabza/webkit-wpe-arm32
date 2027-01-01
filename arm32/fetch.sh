#!/bin/bash
# fetch.sh PATH ...: brings folders of WebKit's own tree that this repository leaves out, in the same state as
# `upstream`, into $WORK/more (default: arm32/work/more). Only what is asked for is downloaded.
#   arm32/fetch.sh PerformanceTests/JetStream2 PerformanceTests/SunSpider                # for test/speed.py
#   arm32/fetch.sh LayoutTests/fast/regex LayoutTests/js/script-tests 'LayoutTests/js/*-expected.txt' LayoutTests/resources    # test/tests.py
set -euo pipefail
. "$(dirname "$0")/test/env.sh"
[ $# -gt 0 ] || { sed -n '2,5s/^# //p' "$0"; exit 2; }
read -r commit _ < "$(dirname "$0")/UPSTREAM"
m=$WORK/more
[ -d "$m/.git" ] || { git init -q "$m"; git -C "$m" remote add origin "${WEBKIT_URL:-https://github.com/WebKit/WebKit}"
  git -C "$m" config remote.origin.promisor true; git -C "$m" config remote.origin.partialclonefilter blob:none; }
# (asked of a file, because git would fetch the missing commit by itself, with all of its history)
grep -qsx "$commit" "$m/.git/shallow" || git -C "$m" fetch -q --depth 1 --no-tags --filter=blob:none origin "$commit"
how=set; [ ! -s "$m/.git/info/sparse-checkout" ] || how=add
git -C "$m" sparse-checkout $how --no-cone "${@/#//}"
git -C "$m" -c advice.detachedHead=false checkout -q "$commit"
bad=0; for p in "$@"; do compgen -G "$m/$p" > /dev/null || { echo "WebKit has no $p"; bad=1; }; done
[ $bad = 1 ] || echo "in $m: $*"
exit $bad
