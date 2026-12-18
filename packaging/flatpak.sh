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
    "$files/share/icons/hicolor/scalable/apps" "$files/share/licenses/$id"

cp -R psychonauts_launcher psychonauts-launcher "$lib/"
chmod +x "$lib/psychonauts-launcher"
ln -s ../share/psychonauts-launcher/psychonauts-launcher "$files/bin/psychonauts-launcher"
cp LICENSE "$files/share/licenses/$id/"
cp "packaging/$id.desktop" "$files/share/applications/"
cp "packaging/$id.metainfo.xml" "$files/share/metainfo/"
cp "packaging/$id.svg" "$files/share/icons/hicolor/scalable/apps/"
if command -v desktop-file-validate >/dev/null 2>&1; then
    desktop-file-validate "$files/share/applications/$id.desktop"
fi
if command -v appstreamcli >/dev/null 2>&1; then
    appstreamcli validate --no-net --explain "$files/share/metainfo/$id.metainfo.xml"
fi

# Network access is used strictly for GitHub Releases update checks and downloads;
# filesystem access is scoped to Psychonauts config, game folders, and update staging.
flatpak build-finish "$app" --command=psychonauts-launcher \
    --socket=wayland --socket=fallback-x11 --share=ipc --share=network --socket=pulseaudio \
    --device=dri --talk-name=org.freedesktop.Flatpak \
    --filesystem=~/Games:rw --filesystem=~/.local/share/Psychonauts:create \
    --filesystem=~/.local/share/psychonauts-launcher:create \
    --filesystem=~/.local/share/Steam/steamapps/common/Psychonauts:rw

flatpak build-export "$work/repo" "$app" stable
flatpak build-bundle "$work/repo" "out/Psychonauts_Launcher_${version}_Linux.flatpak" "$id" stable \
    --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo
rm -rf "$work"
ls -lh out/*.flatpak
