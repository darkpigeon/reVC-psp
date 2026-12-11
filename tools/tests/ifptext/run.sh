#!/bin/sh
# ifptext.py: synthetic IFPs (tools/tests/anim/mkifp.py) to text and back, byte for byte
set -e
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for seed in 1 2 3 4 5 6; do
	python3 "$repo/tools/tests/anim/mkifp.py" "$tmp/a.ifp" "$tmp/a.exp" $seed >/dev/null
	python3 "$repo/tools/ifptext.py" totext "$tmp/a.ifp" "$tmp/a.txt"
	python3 "$repo/tools/ifptext.py" toifp "$tmp/a.txt" "$tmp/b.ifp"
	cmp "$tmp/a.ifp" "$tmp/b.ifp"
done
echo "ifptext: 6 files, same bytes after text and back"
