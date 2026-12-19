#!/bin/sh
# Builds out/PsyCoopDX_<version>_Linux.flatpak
# Compatible with nebula-gog CompanionSpec (asset_suffix=".flatpak", passes_game_dir_flag=True)
set -eu
cd "$(dirname "$0")/.."

id=io.github.coreydwillis.PsyCoopDX
runtime=50
version=$(python3 -c "import sys; sys.path.insert(0, 'launcher'); import psycoopdx_launcher; print(psycoopdx_launcher.VERSION)")

work=out/flatpak
app=$work/app
files=$app/files
rm -rf "$work"
mkdir -p "$files" "$app/var"

printf '[Application]\nname=%s\nruntime=org.gnome.Platform/x86_64/%s\nsdk=org.gnome.Sdk/x86_64/%s\n\n[Extension org.freedesktop.Platform.Compat.i386]\ndirectory=lib/i386-linux-gnu\nversion=25.08\n\n[Extension org.freedesktop.Platform.GL32]\ndirectory=lib/i386-linux-gnu/GL\nversion=1.4\nversions=25.08;25.08-extra;1.4\nsubdirectories=true\nno-autodownload=true\nadd-ld-path=lib\ndownload-if=active-gl-driver\nenable-if=active-gl-driver\nautoprune-unless=active-gl-driver\nmerge-dirs=vulkan/icd.d;glvnd/egl_vendor.d;egl/egl_external_platform.d;OpenCL/vendors;lib/dri;lib/d3d;lib/gbm;vulkan/explicit_layer.d;vulkan/implicit_layer.d;vdpau\n' \
    "$id" "$runtime" "$runtime" > "$app/metadata"

lib=$files/share/psycoopdx
mkdir -p "$lib" "$files/bin" "$files/etc" "$files/lib/i386-linux-gnu/GL" \
    "$files/share/applications" "$files/share/metainfo" \
    "$files/share/icons/hicolor/scalable/apps" \
    "$files/share/icons/hicolor/256x256/apps" \
    "$files/share/licenses/$id"
printf '/app/lib/i386-linux-gnu\n' > "$files/etc/ld.so.conf"

cp -R launcher/psycoopdx_launcher launcher/psycoopdx-launcher "$lib/"
chmod +x "$lib/psycoopdx-launcher"
ln -s ../share/psycoopdx/psycoopdx-launcher "$files/bin/psycoopdx-launcher"

if [ -f "build-linux32/libpsycoopdx.so" ]; then
    cp "build-linux32/libpsycoopdx.so" "$lib/"
fi
cp -R mods "$lib/"
cp LICENSE CREDITS.md THIRD_PARTY_NOTICES.md "$files/share/licenses/$id/"
cp "packaging/$id.desktop" "$files/share/applications/"
cp "packaging/$id.metainfo.xml" "$files/share/metainfo/"
cp "packaging/$id.svg" "$files/share/icons/hicolor/scalable/apps/"
if [ -f "packaging/psycoopdx-256.png" ]; then
    cp "packaging/psycoopdx-256.png" "$files/share/icons/hicolor/256x256/apps/$id.png"
fi
if command -v desktop-file-validate >/dev/null 2>&1; then
    desktop-file-validate "$files/share/applications/$id.desktop"
fi
if command -v appstreamcli >/dev/null 2>&1; then
    appstreamcli validate --no-net --explain "$files/share/metainfo/$id.metainfo.xml"
    # Compose AppStream catalog into files/share/app-info so offline .flatpak bundles
    # carry full license (MIT), description, and OARS age rating for Bazaar / GNOME Software.
    appstreamcli compose --components="$id" --prefix=/app --origin=flatpak \
        --result-root="$files" --data-dir="$files/share/app-info/xmls" \
        --icons-dir="$files/share/app-info/icons/flatpak" "$files" || true
fi
# Fallback AppStream catalog XML when appstreamcli-compose plugin isn't installed on CI
if [ ! -f "$files/share/app-info/xmls/$id.xml.gz" ] && [ ! -f "$files/share/app-info/xmls/flatpak.xml.gz" ]; then
    mkdir -p "$files/share/app-info/xmls"
    python3 - "$files/share/metainfo/$id.metainfo.xml" "$files/share/app-info/xmls/$id.xml.gz" <<'PYEOF'
import gzip, sys, xml.etree.ElementTree as ET
src, dst = sys.argv[1], sys.argv[2]
comp = ET.parse(src).getroot()
root = ET.Element("components", {"version": "0.14", "origin": "flatpak"})
root.append(comp)
with gzip.open(dst, "wb") as f:
    f.write(b'<?xml version="1.0" encoding="UTF-8"?>\n')
    f.write(ET.tostring(root, encoding="utf-8"))
PYEOF
fi

flatpak build-finish "$app" --command=psycoopdx-launcher \
    --socket=wayland --socket=x11 --socket=pulseaudio \
    --share=ipc --share=network \
    --device=all --allow=multiarch \
    --env=LD_LIBRARY_PATH=/app/lib:/app/lib/i386-linux-gnu \
    --filesystem=~/Games:create --filesystem="~/GOG Games:rw" --filesystem=/run/media:rw \
    --filesystem=~/.local/share/Psychonauts:create \
    --filesystem=~/.local/share/psycoopdx:create \
    --filesystem=~/.config/psychonauts-launcher:ro \
    --filesystem=~/.var/app/io.github.coreydwillis.PsychonautsLauncher/config/psychonauts-launcher:ro \
    --filesystem=~/.local/share/psychonauts-launcher:ro \
    --filesystem=~/.local/share/Steam/steamapps/common/Psychonauts:rw \
    --filesystem=~/.local/share/Steam/steamapps/libraryfolders.vdf:ro \
    --filesystem=~/.var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps/common/Psychonauts:rw \
    --filesystem=~/.var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps/libraryfolders.vdf:ro

flatpak build-export "$work/repo" "$app" stable
flatpak build-bundle "$work/repo" "out/PsyCoopDX_${version}_Linux.flatpak" "$id" stable \
    --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo
rm -rf "$work"
ls -lh out/*.flatpak
