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

printf '[Application]\nname=%s\nruntime=org.gnome.Platform/x86_64/%s\nsdk=org.gnome.Sdk/x86_64/%s\n' \
    "$id" "$runtime" "$runtime" > "$app/metadata"

lib=$files/share/psychonauts-launcher
mkdir -p "$lib" "$files/bin" "$files/share/applications" "$files/share/metainfo" \
    "$files/share/icons/hicolor/scalable/apps" \
    "$files/share/icons/hicolor/256x256/apps" \
    "$files/share/licenses/$id"

if [ ! -f "psychonauts_launcher/native/libpsygraphics.so" ]; then
    ./scripts/build_linux_graphics.sh
fi

cp -R psychonauts_launcher psychonauts-launcher "$lib/"
chmod +x "$lib/psychonauts-launcher"
ln -s ../share/psychonauts-launcher/psychonauts-launcher "$files/bin/psychonauts-launcher"
cp LICENSE "$files/share/licenses/$id/"
cp "packaging/$id.desktop" "$files/share/applications/"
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
    # Compose AppStream catalog into files/share/app-info/xmls/$id.xml.gz so offline .flatpak bundles
    # carry full license (GPL-3.0-or-later), description, icon, and OARS age rating for Bazaar / GNOME Software.
    appstreamcli compose --components="$id" --prefix=/app --origin="$id" \
        --result-root="$files" --data-dir="$files/share/app-info/xmls" \
        --icons-dir="$files/share/app-info/icons/flatpak" "$files" 2>/dev/null || true
fi
if [ ! -f "$files/share/app-info/xmls/$id.xml.gz" ]; then
    mkdir -p "$files/share/app-info/xmls" "$files/share/app-info/icons/flatpak/256x256"
    if [ -f "packaging/psychonauts-launcher-256.png" ]; then
        cp "packaging/psychonauts-launcher-256.png" "$files/share/app-info/icons/flatpak/256x256/$id.png"
    fi
    python3 - "$files/share/metainfo/$id.metainfo.xml" "$files/share/app-info/xmls/$id.xml.gz" "$id" <<'PY'
import gzip, sys, xml.etree.ElementTree as ET
src, dst, app_id = sys.argv[1], sys.argv[2], sys.argv[3]
comp = ET.parse(src).getroot()
icon = ET.SubElement(comp, "icon", {"type": "cached", "width": "256", "height": "256"})
icon.text = f"{app_id}.png"
root = ET.Element("components", {"version": "0.14", "origin": "flatpak"})
root.append(comp)
xml_bytes = b'<?xml version="1.0" encoding="UTF-8"?>\n' + ET.tostring(root, encoding="utf-8") + b"\n"
with gzip.open(dst, "wb") as fh:
    fh.write(xml_bytes)
PY
fi

# Scoped permissions:
#   - No pulseaudio/microphone or direct DRI device access (the launcher UI does not use audio or 3D)
#   - --share=network is used strictly for GitHub Releases update checks and downloads
#   - --talk-name=org.freedesktop.Flatpak is required to spawn host Psychonauts, gamescope, and flatpak self-updates
#   - Filesystem access is scoped strictly to Psychonauts config, game folders, and update staging
flatpak build-finish "$app" --command=psychonauts-launcher \
    --socket=wayland --socket=fallback-x11 --share=ipc --share=network \
    --talk-name=org.freedesktop.Flatpak \
    --filesystem=~/Games:create --filesystem=~/.local/share/Psychonauts:create \
    --filesystem=~/.local/share/psychonauts-launcher:create \
    --filesystem=~/.local/share/Steam/steamapps/common/Psychonauts:rw \
    --filesystem=~/.var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps/common/Psychonauts:rw

flatpak build-export "$work/repo" "$app" stable
flatpak build-bundle "$work/repo" "out/Psychonauts_Launcher_${version}_Linux.flatpak" "$id" stable \
    --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo
rm -rf "$work"
ls -lh out/*.flatpak
