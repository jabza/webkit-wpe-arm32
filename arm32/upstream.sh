#!/bin/bash
# upstream.sh COMMIT VERSION: puts one official state of WebKit onto the branch `upstream`, as one commit without our changes.
#   arm32/upstream.sh 5bc83b47b348071004f7a448ad3b07b684ffebe4 2.54.6+4
# COMMIT is a full commit id of https://github.com/WebKit/WebKit, VERSION what the commit message calls it.
# The files are WebKit's, unchanged: every folder that is complete has the same git tree id as there. What is left out is in
# left-out.txt. Nothing is checked out. CONTRIBUTING.md says what comes afterwards.
set -euo pipefail
commit=${1:?the full id of a WebKit commit}; version=${2:?what to call it}
here=$(cd "$(dirname "$0")" && pwd)
cd "$(git -C "$here" rev-parse --show-toplevel)"
url=${WEBKIT_URL:-https://github.com/WebKit/WebKit}
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT

# Names and folders first, without the files' contents, in a repository of its own, so that this one stays complete.
git init -q --bare "$work/webkit"
w() { git -C "$work/webkit" "$@"; }
w remote add origin "$url"
w config remote.origin.promisor true
w config remote.origin.partialclonefilter blob:none
w fetch -q --depth 1 --no-tags --filter=blob:none origin "$commit"
w ls-tree -r "$commit" > "$work/all"
python3 - "$here/left-out.txt" "$work/all" > "$work/kept" <<'P'
import re, sys
out = [re.compile(l) for l in (l.rstrip('\n') for l in open(sys.argv[1])) if l and not l.startswith('#')]
n = 0
for line in open(sys.argv[2]):
    if any(r.match(line.rstrip('\n').split('\t', 1)[1]) for r in out): n += 1
    else: sys.stdout.write(line)
print(n, 'files left out', file=sys.stderr)
P

# Then only the contents that are kept.
GIT_INDEX_FILE=$work/index w update-index --index-info < "$work/kept"
awk '{print $3}' "$work/kept" | sort -u | w pack-objects -q "$work/pack" > /dev/null
for p in "$work"/pack-*.pack; do git index-pack --stdin < "$p" > /dev/null; done
GIT_INDEX_FILE=$work/index git read-tree --empty
GIT_INDEX_FILE=$work/index git update-index --index-info < "$work/kept"
tree=$(GIT_INDEX_FILE=$work/index git write-tree)
when=$(w log -1 --format=%cI "$commit")
parent=$(git rev-parse -q --verify refs/heads/upstream || git rev-parse -q --verify refs/remotes/origin/upstream || true)
new=$(printf 'WPE WebKit %s, unchanged\n\nWebKit/WebKit@%s of %s.\nWhat is left out is listed in arm32/left-out.txt on main.\n' "$version" "$commit" "${when%T*}" |
  git commit-tree "$tree" ${parent:+-p "$parent"})
git update-ref refs/heads/upstream "$new"
echo "$commit $version" > "$here/UPSTREAM"
echo "upstream is now $new: $(wc -l < "$work/kept") files"
