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
cmake -S "$root" -B "$root/build-macos" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=x86_64 -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
cmake --build "$root/build-macos" --parallel
if nm -gU "$root/build-macos/libpsycoopdx.dylib" | grep -E ' _lua'; then
    echo "ERROR: libpsycoopdx.dylib exported lua_* symbols!"
    exit 1
fi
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
if [ -f "$root/build-macos/psycoop_relay" ]; then
    cp "$root/build-macos/psycoop_relay" "$app/Contents/Resources/psycoop_relay"
    chmod +x "$app/Contents/Resources/psycoop_relay"
fi
cp -R "$root/mods" "$app/Contents/Resources/mods"
cp "$root/LICENSE" "$root/CREDITS.md" "$root/THIRD_PARTY_NOTICES.md" "$app/Contents/Resources/licenses/"

sed -e "s/@NAME@/$name/g" -e "s/@VERSION@/$version/g" -e "s/@APPID@/$appid/g" Info.plist.in > "$app/Contents/Info.plist"

echo "== Generating macOS AppIcon.icns from canonical Raz welding goggles icon"
iconset="out/AppIcon.iconset"
mkdir -p "$iconset"
# Copy full-bleed 256px PNG into app resources so SwiftUI uses the exact same icon everywhere
cp "$root/packaging/psycoopdx-256.png" "$app/Contents/Resources/AppIcon.png"
# Pad the canonical 1024x1024 squircle to Apple's macOS HIG Dock optical margin (832x832 centered in 1024x1024)
swift - "$root/packaging/io.github.coreydwillis.PsyCoopDX.png" "$iconset/icon_512x512@2x.png" <<'SWIFT'
import AppKit
let srcPath = CommandLine.arguments[1]
let outPath = CommandLine.arguments[2]
guard let src = NSImage(contentsOfFile: srcPath) else {
    fputs("Failed to load canonical icon: \(srcPath)\n", stderr)
    exit(1)
}
let size = NSSize(width: 1024, height: 1024)
let img = NSImage(size: size)
img.lockFocus()
NSGraphicsContext.current?.imageInterpolation = .high
let inset: CGFloat = 96
let destRect = NSRect(x: inset, y: inset, width: size.width - inset * 2, height: size.height - inset * 2)
src.draw(in: destRect, from: .zero, operation: .sourceOver, fraction: 1.0)
img.unlockFocus()
if let tiff = img.tiffRepresentation, let rep = NSBitmapImageRep(data: tiff),
   let png = rep.representation(using: .png, properties: [:]) {
    try! png.write(to: URL(fileURLWithPath: outPath))
}
SWIFT
sips -z 16 16     "$iconset/icon_512x512@2x.png" --out "$iconset/icon_16x16.png" >/dev/null
sips -z 32 32     "$iconset/icon_512x512@2x.png" --out "$iconset/icon_16x16@2x.png" >/dev/null
sips -z 32 32     "$iconset/icon_512x512@2x.png" --out "$iconset/icon_32x32.png" >/dev/null
sips -z 64 64     "$iconset/icon_512x512@2x.png" --out "$iconset/icon_32x32@2x.png" >/dev/null
sips -z 128 128   "$iconset/icon_512x512@2x.png" --out "$iconset/icon_128x128.png" >/dev/null
sips -z 256 256   "$iconset/icon_512x512@2x.png" --out "$iconset/icon_128x128@2x.png" >/dev/null
sips -z 256 256   "$iconset/icon_512x512@2x.png" --out "$iconset/icon_256x256.png" >/dev/null
sips -z 512 512   "$iconset/icon_512x512@2x.png" --out "$iconset/icon_256x256@2x.png" >/dev/null
sips -z 512 512   "$iconset/icon_512x512@2x.png" --out "$iconset/icon_512x512.png" >/dev/null
iconutil -c icns "$iconset" -o "$app/Contents/Resources/AppIcon.icns"
rm -rf "$iconset"

# Sign from the inside out, matching DCotE-Launcher
codesign --force --sign - "$app/Contents/Resources/libpsycoopdx.dylib"
if [ -f "$app/Contents/Resources/psycoop_relay" ]; then
    codesign --force --sign - "$app/Contents/Resources/psycoop_relay"
fi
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
