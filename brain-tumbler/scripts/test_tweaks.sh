#!/usr/bin/env bash
# Runs the in-game tweak script in Lua 4.0, the version that Psychonauts uses, and checks the save protection.
# Usage: scripts/test_tweaks.sh <folder with the Lua 4.0 source files>
# psychonauts-decomp has them in src/lua.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LUA="${1:?Give the folder with the Lua 4.0 source files}"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT

python3 "$ROOT/scripts/embed_tweaks.py" --check
gcc -std=gnu89 -O1 -w -I"$LUA" -o "$OUT/test_tweaks" "$ROOT/tests/native/test_tweaks.c" "$LUA"/*.c -lm
"$OUT/test_tweaks"

gcc -O1 -Wall -Wextra -o "$OUT/test_psysaves" "$ROOT/tests/native/test_psysaves.c" -ldl
(cd "$OUT" && ./test_psysaves)

g++ -std=c++20 -O1 -Wall -Wextra -o "$OUT/test_autosave_files" "$ROOT/tests/native/test_autosave_files.cpp" -ldl
mkdir "$OUT/autosave"
(cd "$OUT/autosave" && ../test_autosave_files)

gcc -std=c99 -O1 -Wall -Wextra -Werror -o "$OUT/test_psyvideo" "$ROOT/tests/native/test_psyvideo.c" -lm
"$OUT/test_psyvideo"
