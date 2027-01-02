#!/usr/bin/env bash
set -euo pipefail
directory=${1:?absolute SDK directory}
git init -q "$directory"
git -C "$directory" fetch --depth 1 https://github.com/emscripten-core/emsdk.git 62a853cd3b3134398ce85cde8bb5cbb2ef0194cb
git -C "$directory" checkout --detach FETCH_HEAD
test "$(git -C "$directory" rev-parse HEAD)" = 62a853cd3b3134398ce85cde8bb5cbb2ef0194cb
(cd "$directory"; ./emsdk install 4.0.10; ./emsdk activate 4.0.10)
