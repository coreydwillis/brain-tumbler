#!/usr/bin/env bash
set -euo pipefail

# Launches the native 64-bit GOG macOS Psychonauts.app with libbraintumbler.dylib injected.
# Works natively on Intel Macs and via Rosetta 2 on Apple Silicon (M1-M4) - no Wine needed!
#
# Examples:
#   ./launch_macos_gog.sh --host --name Raz
#   ./launch_macos_gog.sh --join PSY-C0A8-012A-6C81 --name Lili --char lili
#   ./launch_macos_gog.sh --join 192.168.1.42:27777 --name Sasha --char sasha

APP_PATH="/Applications/Psychonauts.app"
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
DYLIB_PATH="$SCRIPT_DIR/libbraintumbler.dylib"

MODE=""
JOIN_TARGET=""
PORT="27777"
NAME=""
CHAR=""
GAMEMODE=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        --host) MODE="host"; shift ;;
        --join) MODE="client"; JOIN_TARGET="${2:-}"; shift 2 ;;
        --port) PORT="${2:-27777}"; shift 2 ;;
        --name) NAME="${2:-}"; shift 2 ;;
        --char) CHAR="${2:-}"; shift 2 ;;
        --mode) GAMEMODE="${2:-}"; shift 2 ;;
        --app)  APP_PATH="${2:-}"; shift 2 ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
done

BIN="$APP_PATH/Contents/MacOS/Psychonauts"
if [[ ! -x "$BIN" ]]; then
    echo "Error: Could not find native Psychonauts binary at $BIN" >&2
    echo "Pass --app /path/to/Psychonauts.app if installed elsewhere." >&2
    exit 1
fi

if [[ ! -f "$DYLIB_PATH" ]]; then
    echo "Error: Could not find $DYLIB_PATH next to this script." >&2
    exit 1
fi

# Decode PSY-XXXX-XXXX-XXXX invite code or IP:Port using python3 if --join was passed
HOST_IP="127.0.0.1"
if [[ -n "$JOIN_TARGET" ]]; then
    PARSED=$(python3 - "$JOIN_TARGET" <<'PY'
import sys
s = sys.argv[1].strip()
u = s.upper()
if u.startswith("PSY-"):
    hx = u[4:].replace("-", "").replace(" ", "")
    b = bytes.fromhex(hx[:8])
    p = int(hx[8:12], 16)
    print(f"{b[0]}.{b[1]}.{b[2]}.{b[3]} {p}")
elif ":" in s:
    ip, p = s.rsplit(":", 1)
    print(f"{ip} {p}")
else:
    print(f"{s} 27777")
PY
)
    HOST_IP="${PARSED%% *}"
    PORT="${PARSED##* }"
fi

[[ -n "$MODE" ]] && export BRAIN_TUMBLER_MODE="$MODE"
[[ -n "$HOST_IP" ]] && export BRAIN_TUMBLER_HOST="$HOST_IP"
[[ -n "$PORT" ]] && export BRAIN_TUMBLER_PORT="$PORT"
[[ -n "$NAME" ]] && export BRAIN_TUMBLER_NAME="$NAME"
[[ -n "$CHAR" ]] && export BRAIN_TUMBLER_CHAR="$CHAR"
[[ -n "$GAMEMODE" ]] && export BRAIN_TUMBLER_GAMEMODE="$GAMEMODE"

# The game loads its package and WorkResource relative to Contents.
cd -- "$APP_PATH/Contents"
BIN="$PWD/MacOS/Psychonauts"
echo "[multiplayer] Launching native macOS Psychonauts ($BIN) with libbraintumbler.dylib..."
export DYLD_INSERT_LIBRARIES="$DYLIB_PATH"
exec "$BIN"
