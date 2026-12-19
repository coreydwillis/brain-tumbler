#!/usr/bin/env bash
set -euo pipefail

# Launches the native GOG Linux build of Psychonauts (32-bit x86) with libpsycoopdx.so preloaded.
# Usage: ./scripts/launch_linux_gog.sh [path/to/Psychonauts/game] [path/to/libpsycoopdx.so]

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
GAME_DIR="${1:-$HOME/Games/GOG/Psychonauts/game}"
if [[ -n "${2:-}" ]]; then
    MOD_SO="$2"
elif [[ -f "$SCRIPT_DIR/libpsycoopdx.so" ]]; then
    MOD_SO="$SCRIPT_DIR/libpsycoopdx.so"
else
    MOD_SO="$(cd "$SCRIPT_DIR/.." && pwd)/build-linux32/libpsycoopdx.so"
fi

if [[ ! -x "$GAME_DIR/Psychonauts" ]]; then
    echo "Error: Could not find native Psychonauts binary at $GAME_DIR/Psychonauts" >&2
    exit 1
fi

if [[ ! -f "$MOD_SO" ]]; then
    echo "Error: Could not find $MOD_SO. Build it first with:" >&2
    echo "  cmake -B build-linux32 -DPSYCOOPDX_BUILD_LINUX_PRELOAD=ON" >&2
    echo "  cmake --build build-linux32" >&2
    exit 1
fi

cd "$GAME_DIR"
export LD_LIBRARY_PATH=".:${LD_LIBRARY_PATH:-}"
export LD_PRELOAD="$MOD_SO:${LD_PRELOAD:-}"
exec ./Psychonauts
