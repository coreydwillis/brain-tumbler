#!/bin/sh
set -eu
files=${1:?installation prefix required}
id=io.github.coreydwillis.PsychonautsLauncher
lib=$files/share/psychonauts-launcher
mkdir -p "$lib" "$files/bin" "$files/etc" "$files/lib/i386-linux-gnu/GL" \
    "$files/share/applications" "$files/share/metainfo" \
    "$files/share/icons/hicolor/scalable/apps" \
    "$files/share/icons/hicolor/256x256/apps" \
    "$files/share/licenses/$id"
printf '/app/lib/i386-linux-gnu\n' > "$files/etc/ld.so.conf"

if [ ! -f "psychonauts_launcher/native/libpsygraphics.so" ]; then
    if [ -x "./scripts/build_linux_graphics.sh" ]; then
        ./scripts/build_linux_graphics.sh
    fi
fi
if [ ! -f "psychonauts_launcher/native/libpsygraphics.so" ] && [ "${PSY_ALLOW_NO_SO:-0}" != "1" ]; then
    echo "ERROR: psychonauts_launcher/native/libpsygraphics.so not found! Build the 32-bit graphics library first." >&2
    exit 1
fi
if [ -f "build-sdl12-compat/libSDL-1.2.so.0" ]; then
    mkdir -p "$lib/lib32"
    cp -L "build-sdl12-compat/libSDL-1.2.so.0" "$lib/lib32/libSDL-1.2.so.0"
fi

cp -R psychonauts_launcher psychonauts-launcher "$lib/"
chmod +x "$lib/psychonauts-launcher"
ln -s ../share/psychonauts-launcher/psychonauts-launcher "$files/bin/psychonauts-launcher"
cp LICENSE "$files/share/licenses/$id/"
if [ -f "THIRD_PARTY_NOTICES.md" ]; then
    cp THIRD_PARTY_NOTICES.md "$files/share/licenses/$id/"
fi
cp "packaging/$id.desktop" "packaging/$id.Multiplayer.desktop" "$files/share/applications/"
sh ../packaging/stage-multiplayer.sh "$files"
cp "packaging/$id.metainfo.xml" "$files/share/metainfo/"
cp "packaging/$id.svg" "$files/share/icons/hicolor/scalable/apps/"
if [ -f "packaging/psychonauts-launcher-256.png" ]; then
    cp "packaging/psychonauts-launcher-256.png" "$files/share/icons/hicolor/256x256/apps/$id.png"
fi
