#!/bin/sh
# Builds out/Psychonauts_Launcher_<version>_Linux.flatpak
set -eu
cd "$(dirname "$0")/.."

id=io.github.coreydwillis.PsychonautsLauncher
runtime=50
version=$(python3 -c "import psychonauts_launcher; print(psychonauts_launcher.VERSION)")

work=out/flatpak
app=$work/app
files=$app/files
rm -rf "$work"
mkdir -p "$files" "$app/var"

printf '[Application]\nname=%s\nruntime=org.gnome.Platform/x86_64/%s\nsdk=org.gnome.Sdk/x86_64/%s\n\n[Extension org.freedesktop.Platform.Compat.i386]\ndirectory=lib/i386-linux-gnu\nversion=25.08\n\n[Extension org.freedesktop.Platform.GL32]\ndirectory=lib/i386-linux-gnu/GL\nversion=1.4\nversions=25.08;25.08-extra;1.4\nsubdirectories=true\nno-autodownload=true\nadd-ld-path=lib\ndownload-if=active-gl-driver\nenable-if=active-gl-driver\nautoprune-unless=active-gl-driver\nmerge-dirs=vulkan/icd.d;glvnd/egl_vendor.d;egl/egl_external_platform.d;OpenCL/vendors;lib/dri;lib/d3d;lib/gbm;vulkan/explicit_layer.d;vulkan/implicit_layer.d;vdpau\n' \
    "$id" "$runtime" "$runtime" > "$app/metadata"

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
if command -v desktop-file-validate >/dev/null 2>&1; then
    desktop-file-validate "$files/share/applications/$id.desktop"
fi
if command -v appstreamcli >/dev/null 2>&1; then
    appstreamcli validate --no-net --explain "$files/share/metainfo/$id.metainfo.xml"
fi

# Always build a complete, valid AppStream catalog into files/share/app-info/xmls/$id.xml.gz
# (note: appstreamcli compose --prefix=/app produces a 20-byte empty gzip when $files has no /app/ subdir).
rm -rf "$files/share/app-info"
mkdir -p "$files/share/app-info/xmls" \
    "$files/share/app-info/icons/flatpak/256x256" \
    "$files/share/app-info/icons/flatpak/128x128"
if [ -f "packaging/psychonauts-launcher-256.png" ]; then
    cp "packaging/psychonauts-launcher-256.png" "$files/share/app-info/icons/flatpak/256x256/$id.png"
    cp "packaging/psychonauts-launcher-256.png" "$files/share/app-info/icons/flatpak/128x128/$id.png"
fi
python3 - "$files/share/metainfo/$id.metainfo.xml" "$files/share/app-info/xmls/$id.xml.gz" "$id" <<'PY'
import gzip, sys, xml.etree.ElementTree as ET
src, dst, app_id = sys.argv[1], sys.argv[2], sys.argv[3]
comp = ET.parse(src).getroot()
icon256 = ET.SubElement(comp, "icon", {"type": "cached", "width": "256", "height": "256"})
icon256.text = f"{app_id}.png"
icon128 = ET.SubElement(comp, "icon", {"type": "cached", "width": "128", "height": "128"})
icon128.text = f"{app_id}.png"
stock = ET.SubElement(comp, "icon", {"type": "stock"})
stock.text = app_id
root = ET.Element("components", {"version": "0.14", "origin": "flatpak"})
root.append(comp)
xml_bytes = b'<?xml version="1.0" encoding="UTF-8"?>\n' + ET.tostring(root, encoding="utf-8") + b"\n"
with gzip.open(dst, "wb") as fh:
    fh.write(xml_bytes)
# Sanity-check the generated catalog so an empty or malformed XML can never ship
check = gzip.open(dst, "rb").read().decode("utf-8")
assert f"<id>{app_id}</id>" in check and "<project_license>" in check and "<content_rating" in check, (
    "Generated AppStream catalog XML is incomplete"
)
PY

# Fully sandboxed least-privilege permissions (no host-spawn portal escape, no forced X11 socket):
#   - 32-bit Psychonauts runs directly inside the sandbox via Compat.i386 + GL32 + bundled sdl12-compat (native Wayland)
#   - --device=dri provides GPU OpenGL acceleration without exposing raw host devices
#   - --share=network is used strictly for GitHub Releases update checks and downloads, and for multiplayer
#   - Filesystem access is scoped strictly to Psychonauts config, game folders, and update staging,
#     plus the multiplayer files and Discord's socket, for invites
flatpak build-finish "$app" --command=psychonauts-launcher \
    --socket=wayland --socket=fallback-x11 --socket=pulseaudio \
    --share=ipc --share=network \
    --device=dri --allow=multiarch \
    --env=LD_LIBRARY_PATH=/app/lib:/app/lib/i386-linux-gnu \
    --filesystem=~/Games:create --filesystem="~/GOG Games:rw" --filesystem=/run/media:rw \
    --filesystem=~/.local/share/Psychonauts:create \
    --filesystem=~/.local/share/psychonauts-launcher:create \
    --filesystem=~/.local/share/psycoopdx:create \
    --filesystem=xdg-run/discord-ipc-0 \
    --filesystem=xdg-run/discord-ipc-1 \
    --filesystem=xdg-run/discord-ipc-2 \
    --filesystem=xdg-run/discord-ipc-3 \
    --filesystem=xdg-run/discord-ipc-4 \
    --filesystem=xdg-run/discord-ipc-5 \
    --filesystem=xdg-run/discord-ipc-6 \
    --filesystem=xdg-run/discord-ipc-7 \
    --filesystem=xdg-run/discord-ipc-8 \
    --filesystem=xdg-run/discord-ipc-9 \
    --filesystem=xdg-run/app/com.discordapp.Discord:create \
    --filesystem=~/.local/share/Steam/steamapps/common/Psychonauts:rw \
    --filesystem=~/.local/share/Steam/steamapps/libraryfolders.vdf:ro \
    --filesystem=~/.var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps/common/Psychonauts:rw \
    --filesystem=~/.var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps/libraryfolders.vdf:ro

flatpak build-export "$work/repo" "$app" stable
flatpak build-bundle "$work/repo" "out/Psychonauts_Launcher_${version}_Linux.flatpak" "$id" stable \
    --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo
rm -rf "$work"
ls -lh out/*.flatpak
