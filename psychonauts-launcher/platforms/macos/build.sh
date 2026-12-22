#!/bin/sh
# Builds out/Psychonauts Launcher.app (with AppIcon.icns) and
# out/Psychonauts_Launcher_<version>_macOS.dmg with a drag-to-Applications symlink.
set -eu
cd "$(dirname "$0")"

version=$(python3 -c "import json; print(json.load(open('../shared/product.json'))['version'])")
swift build -c release

app="out/Psychonauts Launcher.app"
rm -rf out
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"

cp .build/release/PsychonautsLauncher "$app/Contents/MacOS/PsychonautsLauncher"
sed "s/@VERSION@/$version/g" Info.plist.in > "$app/Contents/Info.plist"

# Build universal (x86_64 + arm64) macOS runtime graphics enhancer dylib
if [ -f ../../native/macos/psygraphics.c ]; then
    clang -dynamiclib -arch x86_64 -arch arm64 -O2 -Wall -Wextra \
        ../../native/macos/psygraphics.c \
        -framework OpenGL -ldl -lm \
        -o "$app/Contents/Resources/libpsygraphics.dylib"
fi

# Generate AppIcon.icns from 1024x1024 AppIcon.png
if [ -f AppIcon.png ]; then
    iconset=out/AppIcon.iconset
    mkdir -p "$iconset"
    sips -z 16 16     AppIcon.png --out "$iconset/icon_16x16.png"      > /dev/null
    sips -z 32 32     AppIcon.png --out "$iconset/icon_16x16@2x.png"   > /dev/null
    sips -z 32 32     AppIcon.png --out "$iconset/icon_32x32.png"      > /dev/null
    sips -z 64 64     AppIcon.png --out "$iconset/icon_32x32@2x.png"   > /dev/null
    sips -z 128 128   AppIcon.png --out "$iconset/icon_128x128.png"    > /dev/null
    sips -z 256 256   AppIcon.png --out "$iconset/icon_128x128@2x.png" > /dev/null
    sips -z 256 256   AppIcon.png --out "$iconset/icon_256x256.png"    > /dev/null
    sips -z 512 512   AppIcon.png --out "$iconset/icon_256x256@2x.png" > /dev/null
    sips -z 512 512   AppIcon.png --out "$iconset/icon_512x512.png"    > /dev/null
    cp AppIcon.png                      "$iconset/icon_512x512@2x.png"
    iconutil -c icns "$iconset" -o "$app/Contents/Resources/AppIcon.icns"
    rm -rf "$iconset"
fi

# Ad-hoc sign embedded dylib first, then the app bundle (inside-out)
if [ -f "$app/Contents/Resources/libpsygraphics.dylib" ]; then
    codesign --force --sign - "$app/Contents/Resources/libpsygraphics.dylib"
fi
codesign --force --sign - "$app"
codesign --verify --deep --strict "$app"

# Stage DMG with Psychonauts Launcher.app and a drag-to-Applications symlink
stage=out/dmg
mkdir -p "$stage"
cp -R "$app" "$stage/"
ln -s /Applications "$stage/Applications"

dmg="out/Psychonauts_Launcher_${version}_macOS.dmg"
hdiutil create -volname "Psychonauts Launcher" -srcfolder "$stage" -ov -format UDZO "$dmg"
rm -rf "$stage"
ls -lh out/*.dmg
