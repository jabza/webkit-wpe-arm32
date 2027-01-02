#!/bin/bash
# upstream.sh COMMIT VERSION: puts one official state of WPE WebKit onto the branch `upstream`, as one commit without our changes.
#   arm32/upstream.sh 5bc83b47b348071004f7a448ad3b07b684ffebe4 2.54.6+4
# COMMIT is a full commit id of https://github.com/WebKit/WebKit, VERSION what the commit message calls it. The files are
# WebKit's, unchanged: those an official WPE release has, by WPE's own list, and those also.txt names.
# Nothing is checked out. CONTRIBUTING.md says what comes before and afterwards.
set -euo pipefail
stop() { echo "$*" >&2; exit 1; }
commit=${1:?the full id of a WebKit commit}; version=${2:?what to call it}
here=$(cd "$(dirname "$0")" && pwd)
cd "$(git -C "$here" rev-parse --show-toplevel)"
[[ $commit =~ ^[0-9a-f]{40}$ ]] || stop "$commit isn't a full commit id of 40 letters and digits"
[ "$(git rev-parse --is-shallow-repository)" = false ] || stop "This clone has no history, so git would refuse the merge afterwards. Take one made with git clone --filter=blob:none"
git fetch -q origin +refs/heads/upstream:refs/remotes/origin/upstream
parent=$(git rev-parse refs/remotes/origin/upstream)
[ "$(git rev-parse -q --verify refs/heads/upstream || echo "$parent")" = "$parent" ] ||
  stop "Your branch upstream isn't the one on the server. If it's newer, push it first; else take theirs: git branch -f upstream origin/upstream"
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
w show "$commit:Tools/wpe/manifest.txt.in" > "$work/manifest"
python3 - "$work/manifest" "$here/also.txt" "$work/all" > "$work/kept" <<'P'
import re, sys
# The same rules as in Tools/Scripts/make-dist: the last one that fits decides, and a folder that is out takes all in it along.
general, parts = [], []
for p in (l.split() for l in open(sys.argv[1])):
    if not p or p[0].startswith('#'): continue
    if p[0] in ('directory', 'file'): parts.append((p[0], p[1], []))
    elif p[0] in ('include', 'exclude'): (parts[-1][2] if parts else general).append((p[0] == 'include', re.compile(p[1])))
    else: sys.exit('WPE\'s list has a new kind of line: ' + ' '.join(p))
def passes(rules, name):
    good = True
    for include, r in rules:
        if r.search(name): good = include
    return good
lines = {l.rstrip('\n').split('\t', 1)[1]: l for l in open(sys.argv[3])}
kept = set()
for kind, root, rules in parts:
    if kind == 'file':
        if root in lines: kept.add(root)
        continue
    seen, depth = {}, root.count('/') + 1
    for f in lines:
        if not f.startswith(root + '/'): continue
        steps = f.split('/')
        for i in range(depth + 1, len(steps) + 1):
            name = '/'.join(steps[:i])
            if name not in seen: seen[name] = passes(general, name) and passes(rules, name)
            if not seen[name]: break
        else: kept.add(f)
release = len(kept)
also = [re.compile(l.rstrip('\n')) for l in open(sys.argv[2]) if l.strip() and not l.startswith('#')]
kept |= {f for f in lines if any(r.match(f) for r in also)}
sys.stdout.writelines(l for f, l in lines.items() if f in kept)
print(f'{release} files of a WPE release, {len(kept) - release} more, {len(lines) - len(kept)} left out', file=sys.stderr)
P

# Then only the contents that are kept.
GIT_INDEX_FILE=$work/index w update-index --index-info < "$work/kept"
awk '{print $3}' "$work/kept" | sort -u | w pack-objects -q "$work/pack" > /dev/null
for p in "$work"/pack-*.pack; do git index-pack --stdin < "$p" > /dev/null; done
GIT_INDEX_FILE=$work/index git read-tree --empty
GIT_INDEX_FILE=$work/index git update-index --index-info < "$work/kept"
tree=$(GIT_INDEX_FILE=$work/index git write-tree)
when=$(w log -1 --format=%cI "$commit")
new=$(printf 'WPE WebKit %s, unchanged\n\nWebKit/WebKit@%s of %s.\nThe files of an official WPE release, and those arm32/also.txt on main names.\n' "$version" "$commit" "${when%T*}" |
  git commit-tree "$tree" -p "$parent")
git update-ref refs/heads/upstream "$new"
echo "$commit $version" > "$here/UPSTREAM"
echo "upstream is now $new: $(wc -l < "$work/kept") files"
