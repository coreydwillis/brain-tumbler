#!/bin/sh
# Builds the 64-bit library that Recomp loads for multiplayer, in build-recomp/, and checks it. Works on Linux and macOS.
# Options are passed on to CMake.
set -eu
cd "$(dirname "$0")/.."

if [ "$(uname)" = Darwin ]; then
    library=build-recomp/libbraintumbler_recomp.dylib
    set -- "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 "$@"
    exported="nm -gU"
else
    library=build-recomp/libbraintumbler_recomp.so
    exported="nm -D --defined-only"
fi
cmake -S . -B build-recomp -DCMAKE_BUILD_TYPE=Release -DBRAIN_TUMBLER_BUILD_RECOMP=ON -DBRAIN_TUMBLER_BUILD_TESTS=OFF "$@"
cmake --build build-recomp --parallel --target braintumbler_recomp

# Recomp looks for this one name, and the game has its own Lua
if ! $exported "$library" | grep -Eq ' T _?recomp_plugin$'; then
    echo "ERROR: $library doesn't export recomp_plugin" >&2
    exit 1
fi
if $exported "$library" | grep -E ' [TW] _?lua'; then
    echo "ERROR: $library exports Lua" >&2
    exit 1
fi
# The Flatpak has glibc 2.42
if [ "$(uname)" = Linux ] && objdump -T "$library" | grep -E 'GLIBC_2\.(4[3-9]|[5-9][0-9]|[1-9][0-9]{2,})([^0-9]|$)'; then
    echo "ERROR: $library needs a newer glibc than the Flatpak has" >&2
    exit 1
fi

# Load it the way Recomp does
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
libs=
[ "$(uname)" = Darwin ] || libs=-ldl
${CC:-cc} -std=gnu11 -Wall -Wextra -Isrc tests/test_recomp_library.c -o "$scratch/test" $libs
for mode in menu client; do
    mkdir -p "$scratch/$mode/home" "$scratch/$mode/saves"
    BRAIN_TUMBLER_MULTIPLAYER=1 BRAIN_TUMBLER_MODE=$mode HOME="$scratch/$mode/home" "$scratch/test" "$library" "$scratch/$mode/saves"
done
# Single player, without multiplayer and with it asleep
for multiplayer in "" asleep; do for tweaks in fix_known_bugs cut_level_cmbt,fix_known_bugs; do
    HOME="$scratch" BRAIN_TUMBLER_MULTIPLAYER=$multiplayer PSY_GFX_LOD=ultra PSY_GFX_DRAW_DIST=2.00 PSY_GFX_FOG=far PSY_GFX_FOV=95 PSY_GFX_SHADOW_DIST=5.0 PSY_GFX_HUD_SCALE=0.50 \
        PSY_GFX_HUD_ASPECT=1 PSY_GFX_NO_BLOOM=1 PSY_GFX_NO_MOTION_BLUR=1 PSY_GFX_NO_DISTORTION=1 PSY_GFX_SHOW_FPS=1 PSY_CAM_NO_AUTO_LEVEL=1 \
        PSY_TWEAKS=$tweaks "$scratch/test" "$library" "$scratch"
done; done
echo "Built $library"
