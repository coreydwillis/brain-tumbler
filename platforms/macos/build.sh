#!/bin/sh
# Builds "psycoopdx.app" (universal Apple Silicon + Intel launcher bundling x86_64 libpsycoopdx.dylib)
#   ./build.sh          the app, in out/
#   ./build.sh --dmg    the app and a drag-to-Applications .dmg disk image
# Modeled directly on coreydwillis/DCotE-Launcher/platforms/macos/build.sh.
# Signed ad hoc (not notarized).
set -eu
cd "$(dirname "$0")"
root=$(cd ../.. && pwd)

name="psycoopdx"
appid="io.github.coreydwillis.PsyCoopDX"
version=$(sed -n 's/^project(psycoopdx VERSION \([^ ]*\).*/\1/p' "$root/CMakeLists.txt")

echo "== Building x86_64 libpsycoopdx.dylib ($version)"
cmake -S "$root" -B "$root/build-macos" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=x86_64
cmake --build "$root/build-macos" --parallel
ctest --test-dir "$root/build-macos" --output-on-failure

echo "== Running SwiftPM LauncherCoreTests"
swift test

echo "== Building universal SwiftUI PsyCoopDX ($version)"
swift build -c release --arch arm64 --arch x86_64
bin=$(swift build -c release --arch arm64 --arch x86_64 --show-bin-path)

app="out/$name.app"
rm -rf out
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources" "$app/Contents/Resources/licenses"

cp "$bin/PsyCoopDX" "$app/Contents/MacOS/PsyCoopDX"
cp "$root/build-macos/libpsycoopdx.dylib" "$app/Contents/Resources/libpsycoopdx.dylib"
cp -R "$root/mods" "$app/Contents/Resources/mods"
cp "$root/LICENSE" "$root/CREDITS.md" "$root/THIRD_PARTY_NOTICES.md" "$app/Contents/Resources/licenses/"

sed -e "s/@NAME@/$name/g" -e "s/@VERSION@/$version/g" -e "s/@APPID@/$appid/g" Info.plist.in > "$app/Contents/Info.plist"

# Sign from the inside out, matching DCotE-Launcher
codesign --force --sign - "$app/Contents/Resources/libpsycoopdx.dylib"
codesign --force --sign - "$app/Contents/MacOS/PsyCoopDX"
codesign --force --sign - "$app"
codesign --verify --deep --strict "$app"
echo "== Built and verified $app"

if [ "${1:-}" = "--dmg" ]; then
    stage=out/dmg
    mkdir -p "$stage"
    cp -R "$app" "$stage/"
    ln -s /Applications "$stage/Applications"
    dmg="out/PsyCoopDX_${version}_macOS.dmg"
    size=$(( $(du -sm "$stage" | cut -f1) + 120 ))
    hdiutil create -volname "$name" -srcfolder "$stage" -size "${size}m" -ov -format UDZO "$dmg" > /dev/null
    rm -rf "$stage"
    echo "== Built $dmg"
fi
