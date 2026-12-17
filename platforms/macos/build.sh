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

echo "== Generating macOS AppIcon.icns"
iconset="out/AppIcon.iconset"
mkdir -p "$iconset"
# Render a crisp 1024x1024 PNG icon via native CoreGraphics/AppKit Swift snippet (zero extra deps)
swift - "$iconset/icon_512x512@2x.png" <<'SWIFT'
import AppKit
let outPath = CommandLine.arguments[1]
let size = NSSize(width: 1024, height: 1024)
let img = NSImage(size: size)
img.lockFocus()
let rect = NSRect(origin: .zero, size: size)
let bgPath = NSBezierPath(roundedRect: rect.insetBy(dx: 48, dy: 48), xRadius: 210, yRadius: 210)
let grad = NSGradient(starting: NSColor(calibratedRed: 0.17, green: 0.08, blue: 0.30, alpha: 1),
                      ending: NSColor(calibratedRed: 0.06, green: 0.42, blue: 0.36, alpha: 1))!
grad.draw(in: bgPath, angle: -45)
let leftGoggle = NSBezierPath(ovalIn: NSRect(x: 208, y: 400, width: 280, height: 280))
leftGoggle.lineWidth = 52
NSColor(calibratedRed: 0.65, green: 1.0, blue: 0.30, alpha: 1).setStroke()
leftGoggle.stroke()
let rightGoggle = NSBezierPath(ovalIn: NSRect(x: 536, y: 400, width: 280, height: 280))
rightGoggle.lineWidth = 52
NSColor(calibratedRed: 1.0, green: 0.62, blue: 0.11, alpha: 1).setStroke()
rightGoggle.stroke()
let bridge = NSBezierPath()
bridge.move(to: NSPoint(x: 488, y: 540))
bridge.line(to: NSPoint(x: 536, y: 540))
bridge.lineWidth = 44
bridge.lineCapStyle = .round
NSColor.white.setStroke()
bridge.stroke()
let smile = NSBezierPath()
smile.move(to: NSPoint(x: 290, y: 290))
smile.curve(to: NSPoint(x: 734, y: 290), controlPoint1: NSPoint(x: 420, y: 190), controlPoint2: NSPoint(x: 604, y: 190))
smile.lineWidth = 44
smile.lineCapStyle = .round
NSColor(calibratedRed: 0.65, green: 1.0, blue: 0.30, alpha: 1).setStroke()
smile.stroke()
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
