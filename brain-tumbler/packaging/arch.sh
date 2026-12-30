#!/bin/sh
# Builds a native Arch Linux .pkg.tar.zst package:
#   out/brain-tumbler-<version>-1-x86_64.pkg.tar.zst
# Runs makepkg natively on Arch, or inside the official archlinux:base-devel Docker image.
set -eu
cd "$(dirname "$0")/.."

version=$(python3 -c "import brain_tumbler; print(brain_tumbler.VERSION)")
# A pkgver can't have a dash. 2.0.0beta.1 still counts as older than 2.0.0.
pkgver=$(echo "$version" | tr -d -)
mkdir -p out

build_native() {
    work=$(mktemp -d)
    trap 'rm -rf "$work"' EXIT
    sed -e "s/^pkgver=.*/pkgver=${pkgver}/" \
        -e "s/^source=.*/source=()/" \
        -e "s/^sha256sums=.*/sha256sums=()/" \
        packaging/arch/PKGBUILD > "$work/PKGBUILD"
    src_dir="$PWD"
    (cd "$work" && PSY_LOCAL_SRC="$src_dir" makepkg -d -f --noconfirm)
    cp "$work"/brain-tumbler-*.pkg.tar.zst out/
}

if command -v makepkg >/dev/null 2>&1; then
    build_native
elif command -v docker >/dev/null 2>&1; then
    docker run --rm \
        -e "PKGVER=${pkgver}" \
        -v "$(cd .. && pwd):/repo:ro" \
        -v "$PWD/out:/out" \
        archlinux:base-devel \
        bash -euo pipefail -c '
            useradd -m builder
            mkdir -p /build
            sed -e "s/^pkgver=.*/pkgver=${PKGVER}/" \
                -e "s/^source=.*/source=()/" \
                -e "s/^sha256sums=.*/sha256sums=()/" \
                /repo/brain-tumbler/packaging/arch/PKGBUILD > /build/PKGBUILD
            chown -R builder:builder /build
            su - builder -c "cd /build && PSY_LOCAL_SRC=/repo/brain-tumbler makepkg -d -f --noconfirm"
            pkg=(/build/brain-tumbler-*.pkg.tar.zst)
            pacman -Qip "${pkg[0]}"
            pacman -Qlp "${pkg[0]}" | sed -n "1,40p"
            cp "${pkg[0]}" /out/
        '
else
    echo "ERROR: Neither makepkg nor docker is available to build the Arch Linux package." >&2
    exit 1
fi

ls -lh out/brain-tumbler-*.pkg.tar.zst
