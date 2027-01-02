#!/usr/bin/env bash
# The canonical remote is required to resolve Git's relative submodule URLs.
# Never replace a different remote or silently advance a pinned checkout.
fetch_git() {
    local directory="$1" url="$2" revision="$3" actual
    if [[ ! -d "$directory/.git" ]]; then
        git init -q "$directory"
        git -C "$directory" remote add origin "$url"
        git -C "$directory" fetch --depth 1 origin "$revision"
        git -C "$directory" checkout --detach FETCH_HEAD
    else
        if ! actual="$(git -C "$directory" remote get-url origin 2>/dev/null)"; then
            git -C "$directory" remote add origin "$url"
        elif [[ "$actual" != "$url" ]]; then
            echo "Unexpected origin in $directory" >&2
            return 1
        fi
    fi
    test "$(git -C "$directory" rev-parse HEAD)" = "$revision"
}
