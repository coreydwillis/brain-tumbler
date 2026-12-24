#!/bin/sh
# Gathers what a Recomp build needs into the Flatpak, which runs on the GNOME Platform and has no compiler.
# Run it inside the GNOME SDK, with SDL's source, innoextract, 7-Zip and the two Python modules already unpacked:
#   sh packaging/recomp-tools.sh <output> <SDL source> <innoextract folder> <7-Zip folder> <Python modules>
set -eu
out=$1 sdl=$2 innoextract=$3 sevenzip=$4 python=$5
here=$(dirname "$0")/recomp-tools
usr=$out/usr
# The Flatpak manifest sets these for the 32-bit game files. These tools are 64-bit
unset CC CXX PKG_CONFIG_LIBDIR
PATH=/usr/bin:$PATH
triple=x86_64-unknown-linux-gnu
libs=lib/x86_64-linux-gnu
gcc=$(gcc -dumpfullversion)
mkdir -p "$usr/bin" "$usr/$libs" "$usr/lib/gcc/$triple" "$usr/libexec/gcc/$triple/$gcc" "$usr/libexec/git-core" "$usr/include" "$usr/share"

for tool in gcc g++ as ld.bfd ar ranlib nm strip make cmake; do cp -L "/usr/bin/$tool" "$usr/bin/"; done
ln -sf ld.bfd "$usr/bin/ld"
cp -R "/usr/lib/gcc/$triple/$gcc" "$usr/lib/gcc/$triple/"
rm -rf "$usr/lib/gcc/$triple/$gcc"/plugin "$usr/lib/gcc/$triple/$gcc"/finclude "$usr/lib/gcc/$triple/$gcc"/lib*san* "$usr/lib/gcc/$triple/$gcc"/libgfortran*
for part in cc1 cc1plus collect2 liblto_plugin.so lto-wrapper; do cp "/usr/libexec/gcc/$triple/$gcc/$part" "$usr/libexec/gcc/$triple/$gcc/"; done
cp -R /usr/share/cmake-* "$usr/share/"
rm -rf "$usr"/share/cmake-*/Help

cp -L /usr/libexec/git-core/git "$usr/bin/"
cp -L /usr/libexec/git-core/git-remote-http "$usr/libexec/git-core/"
ln -sf git-remote-http "$usr/libexec/git-core/git-remote-https"

# Headers of glibc, the kernel, C++ and shaderc
cp /usr/include/*.h "$usr/include/"
for folder in asm-generic linux sys bits gnu asm net netinet arpa c++ shaderc x86_64-linux-gnu; do
    if [ -d "/usr/include/$folder" ]; then cp -RL "/usr/include/$folder" "$usr/include/"; fi
done
cp "/usr/$libs"/*crt[1in].o "$usr/$libs/"
for lib in libc.so libm.so libc_nonshared.a libpthread.a libdl.a librt.a libgcc_s.so; do cp "/usr/$libs/$lib" "$usr/$libs/"; done
# The Platform has these. Only the names the linker looks for are missing
for lib in libc.so.6 libm.so.6 libmvec.so.1 libgcc_s.so.1 libstdc++.so.6 libshaderc_shared.so.1; do ln -sf "/usr/$libs/$lib" "$usr/$libs/$lib"; done
ln -sf libstdc++.so.6 "$usr/$libs/libstdc++.so"
ln -sf libshaderc_shared.so.1 "$usr/$libs/libshaderc_shared.so"
mkdir -p "$usr/../lib64"; ln -sf /lib64/ld-linux-x86-64.so.2 "$usr/../lib64/"
# The Platform doesn't have these. They're apart from the linker's folder so they can go on LD_LIBRARY_PATH
mkdir -p "$out/lib"
cp -L "/usr/$libs"/libbfd-*.so "/usr/$libs"/libctf.so.0 "/usr/$libs"/libsframe.so.3 "$out/lib/"

work=$(mktemp -d)
cmake -S "$sdl" -B "$work" -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF \
    -DCMAKE_INSTALL_PREFIX="$usr" -DCMAKE_INSTALL_LIBDIR="$libs"
cmake --build "$work" --parallel
cmake --install "$work"
rm -rf "$work"

strip "$usr"/bin/* "$usr/libexec/git-core/git-remote-http" "$usr/libexec/gcc/$triple/$gcc"/*
cp "$innoextract/bin/amd64/innoextract" "$sevenzip/7zz" "$here/unrar" "$usr/bin/"
chmod +x "$usr/bin/innoextract" "$usr/bin/7zz" "$usr/bin/unrar"
cp -R "$python" "$out/python"
cp "$here/toolchain.cmake" "$out/"

mkdir -p "$out/licenses"
cp -R "$innoextract/license" "$out/licenses/innoextract"
cp "$sevenzip/License.txt" "$out/licenses/7-Zip.txt"
