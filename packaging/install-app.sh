#!/bin/sh
set -eu
files=${1:?installation prefix required}
id=io.github.coreydwillis.PsyCoopDX
lib=$files/share/psycoopdx
mkdir -p "$lib" "$files/bin" "$files/etc" "$files/lib/i386-linux-gnu/GL" \
    "$files/share/applications" "$files/share/metainfo" \
    "$files/share/icons/hicolor/scalable/apps" \
    "$files/share/icons/hicolor/256x256/apps" \
    "$files/share/licenses/$id"
printf '/app/lib/i386-linux-gnu\n' > "$files/etc/ld.so.conf"

cp -R launcher/psycoopdx_launcher launcher/psycoopdx-launcher launcher/psycoopdx-server "$lib/"
chmod +x "$lib/psycoopdx-launcher" "$lib/psycoopdx-server"
ln -s ../share/psycoopdx/psycoopdx-launcher "$files/bin/psycoopdx-launcher"
ln -s ../share/psycoopdx/psycoopdx-server "$files/bin/psycoopdx-server"

if [ -f "build-linux32/libpsycoopdx.so" ]; then
    cp "build-linux32/libpsycoopdx.so" "$lib/"
elif [ "${PSYCOOP_ALLOW_NO_SO:-0}" != "1" ]; then
    echo "ERROR: build-linux32/libpsycoopdx.so not found! Build the 32-bit adapter before packaging the Flatpak." >&2
    exit 1
fi
if [ -f "build-linux32/psycoop_relay" ]; then
    cp "build-linux32/psycoop_relay" "$files/bin/psycoop_relay"
    chmod +x "$files/bin/psycoop_relay"
fi
if [ -f "build-sdl12-compat/libSDL-1.2.so.0" ]; then
    mkdir -p "$lib/lib32"
    cp -L "build-sdl12-compat/libSDL-1.2.so.0" "$lib/lib32/libSDL-1.2.so.0"
fi
cp -R mods "$lib/"
cp LICENSE CREDITS.md THIRD_PARTY_NOTICES.md "$files/share/licenses/$id/"
cp "packaging/$id.desktop" "$files/share/applications/"
cp "packaging/$id.metainfo.xml" "$files/share/metainfo/"
cp "packaging/$id.svg" "$files/share/icons/hicolor/scalable/apps/"
if [ -f "packaging/psycoopdx-256.png" ]; then
    cp "packaging/psycoopdx-256.png" "$files/share/icons/hicolor/256x256/apps/$id.png"
fi
