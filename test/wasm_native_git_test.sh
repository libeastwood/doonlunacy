#!/usr/bin/env bash
set -euo pipefail
src="$(cd "$(dirname "$0")/.." && pwd)"
source "$src/scripts/wasm-native-git.sh"
root="$(mktemp -d)"
trap 'rm -rf "$root"' EXIT
export GIT_AUTHOR_NAME="Doon fixture" GIT_AUTHOR_EMAIL="fixture@example.invalid"
export GIT_COMMITTER_NAME="$GIT_AUTHOR_NAME" GIT_COMMITTER_EMAIL="$GIT_AUTHOR_EMAIL"
mkdir "$root/upstream"
git init -q "$root/upstream/dep.git"
echo pinned > "$root/upstream/dep.git/check.txt"
git -C "$root/upstream/dep.git" add .
git -C "$root/upstream/dep.git" commit -qm initial
dep="$(git -C "$root/upstream/dep.git" rev-parse HEAD)"
git init -q "$root/upstream/boost.git"
git -C "$root/upstream/boost.git" remote add origin "file://$root/upstream/boost.git"
git -C "$root/upstream/boost.git" -c protocol.file.allow=always submodule add -q ../dep.git libs/dep
git -C "$root/upstream/boost.git" commit -qam submodule
rev="$(git -C "$root/upstream/boost.git" rev-parse HEAD)"
url="file://$root/upstream/boost.git"
fetch_git "$root/build/boost" "$url" "$rev"
test "$(git -C "$root/build/boost" remote get-url origin)" = "$url"
git -C "$root/build/boost" -c protocol.file.allow=always submodule update --init --depth 1 --recursive
test "$(git -C "$root/build/boost/libs/dep" rev-parse HEAD)" = "$dep"
test "$(cat "$root/build/boost/libs/dep/check.txt")" = pinned
fetch_git "$root/build/boost" "$url" "$rev"
git -C "$root/build/boost" remote remove origin
fetch_git "$root/build/boost" "$url" "$rev"
if fetch_git "$root/build/boost" "file://$root/other" "$rev"; then
    echo "wrong-origin checkout accepted" >&2; exit 1
fi
if fetch_git "$root/build/boost" "$url" "$dep"; then
    echo "wrong-revision checkout accepted" >&2; exit 1
fi
echo "WASM dependency checkout: pinned submodule, relative origin, retry, origin mismatch and revision mismatch passed"
