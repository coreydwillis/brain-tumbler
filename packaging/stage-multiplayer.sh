#!/bin/sh
# Copies the Linux multiplayer files under an installation prefix, for Brain Tumbler's packages:
#   packaging/stage-multiplayer.sh <prefix>
# Build build-linux32/libbraintumbler.so first, and build-recomp with scripts/build_recomp_library.sh. The icon and app menu entry are Brain Tumbler's own.
set -eu
prefix=$(cd "${1:?installation prefix required}" && pwd)
cd "$(dirname "$0")/.."
lib=$prefix/share/brain-tumbler-multiplayer

if [ ! -f build-linux32/libbraintumbler.so ]; then
    echo "ERROR: build-linux32/libbraintumbler.so not found. Build it before packaging Brain Tumbler." >&2
    exit 1
fi
if [ ! -f build-recomp/libbraintumbler_recomp.so ]; then
    echo "ERROR: build-recomp/libbraintumbler_recomp.so not found. Run scripts/build_recomp_library.sh first." >&2
    exit 1
fi
mkdir -p "$lib" "$prefix/bin"
cp -R launcher/brain_tumbler_multiplayer launcher/brain-tumbler-multiplayer launcher/brain-tumbler-server mods "$lib/"
find "$lib" -type d -name __pycache__ -prune -exec rm -rf {} +
cp build-linux32/libbraintumbler.so build-recomp/libbraintumbler_recomp.so LICENSE CREDITS.md THIRD_PARTY_NOTICES.md "$lib/"
if [ -f build-sdl12-compat/libSDL-1.2.so.0 ]; then
    mkdir -p "$lib/lib32"
    cp -L build-sdl12-compat/libSDL-1.2.so.0 "$lib/lib32/"
fi
if [ -f build-linux32/brain_tumbler_relay ]; then
    cp build-linux32/brain_tumbler_relay "$prefix/bin/"
fi
chmod 0755 "$lib/brain-tumbler-multiplayer" "$lib/brain-tumbler-server"
ln -sf ../share/brain-tumbler-multiplayer/brain-tumbler-multiplayer "$prefix/bin/brain-tumbler-multiplayer"
ln -sf ../share/brain-tumbler-multiplayer/brain-tumbler-server "$prefix/bin/brain-tumbler-server"
