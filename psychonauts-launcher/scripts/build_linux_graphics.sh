#!/usr/bin/env bash
# Build the 32-bit Linux libpsygraphics.so enhancer for Psychonauts (x86 ELF32).
# Uses host gcc -m32 when multilib headers are present, or falls back to podman (ubuntu:22.04).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SRC="$ROOT/native/linux/psygraphics.c"
OUT_DIR="$ROOT/psychonauts_launcher/native"
OUT="$OUT_DIR/libpsygraphics.so"

mkdir -p "$OUT_DIR"

if gcc -m32 -x c - -o /tmp/.psy32_probe <<< 'int main(void){return 0;}' 2>/dev/null; then
    rm -f /tmp/.psy32_probe
    gcc -m32 -shared -fPIC -O2 -Wall -Wextra -o "$OUT" "$SRC" -ldl -lm
    echo "Built $OUT using host gcc -m32"
elif command -v podman >/dev/null 2>&1; then
    echo "Host 32-bit multilib not installed; building $OUT via podman (ubuntu:22.04)..."
    podman run --rm -v "$ROOT:/src:Z" docker.io/library/ubuntu:22.04 bash -c '
        set -euo pipefail
        export DEBIAN_FRONTEND=noninteractive
        apt-get update -qq >/dev/null
        apt-get install -y -qq gcc-multilib >/dev/null
        gcc -m32 -shared -fPIC -O2 -Wall -Wextra -o /src/psychonauts_launcher/native/libpsygraphics.so /src/native/linux/psygraphics.c -ldl -lm
    '
    echo "Built $OUT using podman"
else
    echo "Error: need gcc-multilib (32-bit) or podman to build libpsygraphics.so" >&2
    exit 1
fi

file "$OUT"
