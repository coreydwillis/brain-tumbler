#!/bin/sh
# Builds out/Brain Tumbler.app (with AppIcon.icns) and
# out/Brain_Tumbler_<version>_macOS.dmg with a drag-to-Applications symlink.
set -eu
cd "$(dirname "$0")"

version=$(python3 -c "import json; print(json.load(open('../shared/product.json'))['version'])")
# macOS only takes numbers here: 2.1.0 for 2.1.0-alpha.0+128.7120afe
bundle_version=${version%%[-+]*}
# Both processor types, because the game runs on Intel Macs too
swift build -c release --arch arm64 --arch x86_64
bin=$(swift build -c release --arch arm64 --arch x86_64 --show-bin-path)

app="out/Brain Tumbler.app"
rm -rf out
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"

cp "$bin/BrainTumbler" "$app/Contents/MacOS/BrainTumbler"
lipo "$app/Contents/MacOS/BrainTumbler" -verify_arch arm64 x86_64
cp ../../brain_tumbler/core/hosting-options.json ../../brain_tumbler/core/problem-report.json "$app/Contents/Resources/"
mkdir -p "$app/Contents/Resources/licenses"
cp ../../LICENSE ../../THIRD_PARTY_NOTICES.md tool-licenses/*.txt "$app/Contents/Resources/licenses/"
sed -e "s/@VERSION@/$version/g" -e "s/@BUNDLE_VERSION@/$bundle_version/g" Info.plist.in > "$app/Contents/Info.plist"

# Build universal (x86_64 + arm64) macOS runtime graphics enhancer dylib
if [ -f ../../native/macos/psygraphics.c ]; then
    clang -dynamiclib -arch x86_64 -arch arm64 -O2 -Wall -Wextra \
        ../../native/macos/psygraphics.c \
        -framework OpenGL -lobjc -ldl -lm \
        -o "$app/Contents/Resources/libpsygraphics.dylib"
fi

# Multiplayer goes inside the app. Its build signs it.
../../../platforms/macos/build.sh
mkdir -p "$app/Contents/Helpers"
clang++ -std=c++17 -arch x86_64 -arch arm64 -mmacosx-version-min=14.0 -O2 -Wall -Wextra \
    ../../native/levels/cut-levels.cpp -o "$app/Contents/Helpers/cut-levels"
cp -R ../../../platforms/macos/out/BrainTumblerMultiplayer.app "$app/Contents/Helpers/BrainTumblerMultiplayer.app"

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

# Put innoextract and unar in the app, so it can unpack GOG's installers without Homebrew. There's a
# folder for each processor. install-gog-tools.sh gets them.
# Pass both helpers to a single dylibbundler invocation so -od does not wipe previously bundled dylibs.
tools_root="$app/Contents/Resources/tools"

# No Homebrew paths, and no missing libraries
verify_macho_deps() {
    target="$1"
    if otool -L "$target" | tail -n +2 | grep -E "^[[:space:]]*(/opt/homebrew|/usr/local|@@HOMEBREW)"; then
        echo "ERROR: $target still references non-system dylibs" >&2
        exit 1
    fi
    otool -L "$target" | awk '/@executable_path\/libs\// { print $1 }' | while read -r ref; do
        libname="${ref#@executable_path/libs/}"
        if [ ! -f "$tools_dir/libs/$libname" ]; then
            echo "ERROR: $target references missing bundled dylib: $libname" >&2
            exit 1
        fi
    done
}

for tools_arch in arm64 x86_64; do
    case "$tools_arch" in
        arm64) source=/opt/homebrew/bin ;;
        x86_64) source=.build/intel-tools ;;
    esac
    if [ ! -x "$source/innoextract" ] || [ ! -x "$source/unar" ]; then
        [ -z "${CI:-}" ] || { echo "ERROR: Run install-gog-tools.sh first" >&2; exit 1; }
        echo "Leaving out the GOG unpacking tools for $tools_arch. install-gog-tools.sh gets them."
        continue
    fi
    tools_dir="$tools_root/$tools_arch"
    mkdir -p "$tools_dir/libs"
    cp "$source/innoextract" "$source/unar" "$tools_dir/"
    chmod u+wx "$tools_dir/innoextract" "$tools_dir/unar"
    if [ "$tools_arch" = arm64 ]; then
        dylibbundler -od -b -x "$tools_dir/innoextract" -x "$tools_dir/unar" -d "$tools_dir/libs" -p "@executable_path/libs/"
    else
        # install-gog-tools.sh already points these at @executable_path/libs, and the checks below make sure
        cp "$source/libs/"*.dylib "$tools_dir/libs/"
    fi

    # Sign the libraries first, then what loads them, then the app
    find "$tools_dir/libs" -type f -name '*.dylib' -exec codesign --force --sign - {} \;
    for helper in innoextract unar; do
        lipo "$tools_dir/$helper" -verify_arch "$tools_arch"
        codesign --force --sign - "$tools_dir/$helper"
        verify_macho_deps "$tools_dir/$helper"
    done
    for lib in "$tools_dir/libs"/*.dylib; do
        [ ! -f "$lib" ] || verify_macho_deps "$lib"
    done
    # Rosetta runs the Intel ones
    "$tools_dir/innoextract" --version >/dev/null
    "$tools_dir/unar" -v >/dev/null
done
if [ -f "$app/Contents/Resources/libpsygraphics.dylib" ]; then
    codesign --force --sign - "$app/Contents/Resources/libpsygraphics.dylib"
fi
codesign --force --sign - "$app/Contents/Helpers/cut-levels"
codesign --force --sign - "$app"
codesign --verify --deep --strict "$app"

# Stage DMG with Brain Tumbler.app and a drag-to-Applications symlink
stage=out/dmg
mkdir -p "$stage"
cp -R "$app" "$stage/"
ln -s /Applications "$stage/Applications"

dmg="out/Brain_Tumbler_${version}_macOS.dmg"
# macOS runners sometimes leave the disk image service busy after another build.
attempt=1
while ! hdiutil create -volname "Brain Tumbler" -srcfolder "$stage" -ov -format UDZO "$dmg"; do
    if [ "$attempt" -ge 5 ]; then
        echo "Could not create the macOS disk image after $attempt attempts." >&2
        exit 1
    fi
    echo "Disk image creation failed, retrying ($attempt/5)." >&2
    sleep $((attempt * 10))
    attempt=$((attempt + 1))
done
rm -rf "$stage"
ls -lh out/*.dmg
