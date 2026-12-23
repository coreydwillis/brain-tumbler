#!/bin/sh
# Copies the Linux multiplayer files under an installation prefix, for Brain Tumbler's packages:
#   packaging/stage-multiplayer.sh <prefix>
# Build build-linux32/libpsycoopdx.so first. The icon and app menu entry are Brain Tumbler's own.
set -eu
prefix=$(cd "${1:?installation prefix required}" && pwd)
cd "$(dirname "$0")/.."
lib=$prefix/share/psycoopdx

if [ ! -f build-linux32/libpsycoopdx.so ]; then
    echo "ERROR: build-linux32/libpsycoopdx.so not found. Build it before packaging Brain Tumbler." >&2
    exit 1
fi
mkdir -p "$lib" "$prefix/bin"
cp -R launcher/psycoopdx_launcher launcher/psycoopdx-launcher launcher/psycoopdx-server mods "$lib/"
find "$lib" -type d -name __pycache__ -prune -exec rm -rf {} +
cp build-linux32/libpsycoopdx.so LICENSE CREDITS.md THIRD_PARTY_NOTICES.md "$lib/"
if [ -f build-sdl12-compat/libSDL-1.2.so.0 ]; then
    mkdir -p "$lib/lib32"
    cp -L build-sdl12-compat/libSDL-1.2.so.0 "$lib/lib32/"
fi
if [ -f build-linux32/psycoop_relay ]; then
    cp build-linux32/psycoop_relay "$prefix/bin/"
fi
chmod 0755 "$lib/psycoopdx-launcher" "$lib/psycoopdx-server"
ln -sf ../share/psycoopdx/psycoopdx-launcher "$prefix/bin/psycoopdx-launcher"
ln -sf ../share/psycoopdx/psycoopdx-server "$prefix/bin/psycoopdx-server"
