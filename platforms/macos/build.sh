#!/bin/sh
# Builds out/Psychonauts Launcher.app and out/Psychonauts_Launcher_<version>_macOS.dmg
set -eu
cd "$(dirname "$0")"

version=$(python3 -c "import json; print(json.load(open('../shared/product.json'))['version'])")
swift build -c release

app="out/Psychonauts Launcher.app"
rm -rf out
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources/core"

cp .build/release/PsychonautsLauncher "$app/Contents/MacOS/PsychonautsLauncher"
sed "s/@VERSION@/$version/g" Info.plist.in > "$app/Contents/Info.plist"
cp -R ../../psychonauts_launcher "$app/Contents/Resources/core/"

hdiutil create -volname "Psychonauts Launcher" -srcfolder "$app" -ov -format UDZO \
    "out/Psychonauts_Launcher_${version}_macOS.dmg"
ls -lh out/*.dmg
