#!/bin/sh
# Builds a native Debian/Ubuntu/Linux Mint .deb package:
#   out/PsyCoopDX_<version>_Linux_amd64.deb
set -eu
cd "$(dirname "$0")/.."

pkg=psycoopdx
id=io.github.coreydwillis.PsyCoopDX
version=$(python3 -c "import sys; sys.path.insert(0, 'launcher'); import psycoopdx_launcher; print(psycoopdx_launcher.VERSION)")

if [ ! -f "build-linux32/libpsycoopdx.so" ] && [ "${PSYCOOP_ALLOW_NO_SO:-0}" != "1" ]; then
    echo "ERROR: build-linux32/libpsycoopdx.so not found! Build the 32-bit adapter before packaging." >&2
    exit 1
fi

work=out/deb
root=$work/${pkg}_${version}_amd64
rm -rf "$work"
mkdir -p \
    "$root/DEBIAN" \
    "$root/usr/bin" \
    "$root/usr/share/psycoopdx" \
    "$root/usr/share/applications" \
    "$root/usr/share/metainfo" \
    "$root/usr/share/icons/hicolor/scalable/apps" \
    "$root/usr/share/icons/hicolor/256x256/apps" \
    "$root/usr/share/doc/$pkg"

cp -R launcher/psycoopdx_launcher launcher/psycoopdx-launcher launcher/psycoopdx-server "$root/usr/share/psycoopdx/"
find "$root/usr/share/psycoopdx" -type d -name "__pycache__" -exec rm -rf {} +
find "$root/usr/share/psycoopdx" -type f -name "*.py[co]" -delete
chmod 0755 "$root/usr/share/psycoopdx/psycoopdx-launcher" "$root/usr/share/psycoopdx/psycoopdx-server"
ln -s ../share/psycoopdx/psycoopdx-launcher "$root/usr/bin/psycoopdx-launcher"
ln -s ../share/psycoopdx/psycoopdx-server "$root/usr/bin/psycoopdx-server"

if [ -f "build-linux32/libpsycoopdx.so" ]; then
    cp "build-linux32/libpsycoopdx.so" "$root/usr/share/psycoopdx/"
fi
if [ -f "build-linux32/psycoop_relay" ]; then
    cp "build-linux32/psycoop_relay" "$root/usr/bin/psycoop_relay"
    chmod 0755 "$root/usr/bin/psycoop_relay"
fi
if [ -f "build-sdl12-compat/libSDL-1.2.so.0" ]; then
    mkdir -p "$root/usr/share/psycoopdx/lib32"
    cp -L "build-sdl12-compat/libSDL-1.2.so.0" "$root/usr/share/psycoopdx/lib32/libSDL-1.2.so.0"
fi
cp -R mods "$root/usr/share/psycoopdx/"

cp "packaging/$id.desktop" "$root/usr/share/applications/"
cp "packaging/$id.metainfo.xml" "$root/usr/share/metainfo/"
cp "packaging/$id.svg" "$root/usr/share/icons/hicolor/scalable/apps/"
if [ -f "packaging/psycoopdx-256.png" ]; then
    cp "packaging/psycoopdx-256.png" "$root/usr/share/icons/hicolor/256x256/apps/$id.png"
fi
cp LICENSE "$root/usr/share/doc/$pkg/copyright"
cp CREDITS.md THIRD_PARTY_NOTICES.md "$root/usr/share/doc/$pkg/"

installed_size=$(du -sk "$root/usr" | awk '{print $1}')

cat > "$root/DEBIAN/control" <<EOF
Package: $pkg
Version: $version
Section: games
Priority: optional
Architecture: amd64
Maintainer: Corey Willis <coreydwillis@users.noreply.github.com>
Homepage: https://github.com/coreydwillis/brain-tumbler
Installed-Size: $installed_size
Depends: python3 (>= 3.10), python3-gi, gir1.2-gtk-4.0, gir1.2-adw-1
Recommends: desktop-file-utils
Suggests: gamescope, libc6-i386
Description: Online cooperative and multiplayer mod for Psychonauts (2005)
 Play Psychonauts (2005) online with friends with shared campaign progression,
 100 playable characters, 15 game modes, and LAN or PsyNet Relay lobbies.
EOF

cat > "$root/DEBIAN/postinst" <<'EOF'
#!/bin/sh
set -e
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database -q /usr/share/applications || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t -f /usr/share/icons/hicolor || true
fi
EOF
chmod 0755 "$root/DEBIAN/postinst"

cat > "$root/DEBIAN/postrm" <<'EOF'
#!/bin/sh
set -e
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database -q /usr/share/applications || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t -f /usr/share/icons/hicolor || true
fi
EOF
chmod 0755 "$root/DEBIAN/postrm"

mkdir -p out
out_deb="out/PsyCoopDX_${version}_Linux_amd64.deb"
dpkg-deb --build --root-owner-group "$root" "$out_deb"
rm -rf "$work"
dpkg-deb --info "$out_deb"
ls -lh "$out_deb"
