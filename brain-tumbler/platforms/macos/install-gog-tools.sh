#!/bin/bash
# Gets innoextract and unar for both kinds of Mac, for build.sh to put in the app. Run it on an Apple
# Silicon Mac with Homebrew.
#
# Homebrew no longer builds everything they need for Intel Macs, so the Intel ones are pinned: the last
# set that it built for macOS 13. Each file is checked against its SHA-256, which is also its address.
set -euo pipefail
cd "$(dirname "$0")"
brew install innoextract unar dylibbundler

out=.build/intel-tools
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
rm -rf "$out"
mkdir -p "$out/libs"

while read -r name version sum; do
    echo "Downloading $name $version for Intel Macs"
    # Homebrew's downloads are public, and "QQ==" is the token that it uses for them
    curl -fsSL --retry 3 -H "Authorization: Bearer QQ==" \
        "https://ghcr.io/v2/homebrew/core/$name/blobs/sha256:$sum" -o "$work/bottle.tar.gz"
    echo "$sum  $work/bottle.tar.gz" | shasum -a 256 -c - >/dev/null
    tar -xzf "$work/bottle.tar.gz" -C "$work"
done <<'BOTTLES'
innoextract 1.9_12 48c724ab7793c79e6fed6777c86cc0c971c1b4ac1613e0a39ef471196f7bcacc
unar 1.10.8_6 ff08a4c92f3b66fc3bbd8f8e6ddfab7c4f82a7cad165c116a773402054131a74
boost 1.89.0 60c15a0814630f5deb9142d94396dc52360d01b201457c4092873fc2c6d41ca8
icu4c/77 77.1 6f04d1757707495212ff68722bab629766329874ef7d0531e756903dff5022cb
xz 5.8.1 c0aedd30a078e08c7e67107506c61348d8259a2dce40697b77ff76f8c0dfc6d8
zstd 1.5.7 a109e4645ddd9a1f091f082b525b5ef5032d3568c016c3ec657f63068c068cc4
BOTTLES

# Copies the libraries that a program or library loads, and points it at the copies
bundle() {
    local ref name
    chmod u+w "$1"
    # The first line is the file's own name
    for ref in $(otool -L "$1" | tail -n +2 | awk '/@@HOMEBREW|@loader_path|@rpath/ { print $1 }'); do
        name=$(basename "$ref")
        install_name_tool -change "$ref" "@executable_path/libs/$name" "$1" 2>/dev/null
        if [ ! -f "$out/libs/$name" ]; then
            cp -L "$(find "$work" -path "*/lib/$name" | head -1)" "$out/libs/$name"
            chmod u+w "$out/libs/$name"
            install_name_tool -id "@executable_path/libs/$name" "$out/libs/$name" 2>/dev/null
            bundle "$out/libs/$name"
        fi
    done
}
for helper in innoextract unar; do
    cp "$(find "$work" -path "*/bin/$helper" | head -1)" "$out/$helper"
    bundle "$out/$helper"
done
