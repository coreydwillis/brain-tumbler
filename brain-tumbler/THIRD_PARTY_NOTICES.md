# Third-Party Notices

## License
Brain Tumbler is licensed under the **MIT License** (see `LICENSE`). Versions 1.2.1 and older were released under GPL-3.0-or-later.

## Bundled Third-Party Libraries
- **sdl12-compat** (Copyright (C) 1997-2026 Sam Lantinga & SDL contributors), licensed under the **zlib License**. Built as a 32-bit `libSDL-1.2.so.0` compatibility shim inside the Linux Flatpak bundle so *Psychonauts* runs natively on modern **Wayland** via `org.freedesktop.Platform.Compat.i386` (SDL2/SDL3) without requiring legacy X11 or host sandbox escape permissions.
- **stb_easy_font 1.2** (Sean Barrett), in the **public domain** or under the **MIT License**, whichever you choose. Its unchanged source is `native/shared/stb_easy_font.h`, from [stb](https://github.com/nothings/stb). It has the letters for **Show Framerate**.

## Recomp Build Tools in the Linux Flatpak
These are separate programs in `/app/lib/recomp-tools`, used to build the Recomp engine on the player's computer. Their licenses don't apply to the launcher. `packaging/recomp-tools.sh` gathers them.

- **GCC, GNU Binutils, GNU Make, Git, CMake, glibc and Linux headers, shaderc headers**: copied from the GNOME 50 SDK, with debug information removed. GCC, Binutils and Make are under the **GPL-3.0-or-later**, GCC's libraries with the **GCC Runtime Library Exception**. Git and the Linux headers are under the **GPL-2.0**, glibc is under the **LGPL-2.1-or-later**, CMake is under the **BSD-3-Clause** and shaderc is under the **Apache-2.0**. Source: [Freedesktop SDK](https://gitlab.com/freedesktop-sdk/freedesktop-sdk) and [GNOME Build Metadata](https://gitlab.gnome.org/GNOME/gnome-build-meta).
- **SDL 3.4.8**: **zlib License**. [Source](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.8).
- **innoextract 1.9**: **zlib License**. [Source](https://github.com/dscharrer/innoextract/releases/tag/1.9).
- **7-Zip 25.01**: **LGPL-2.1-or-later**, with the unRAR restriction: its RAR code can't be used to make a RAR compressor. [Source](https://github.com/ip7z/7zip/releases/tag/25.01).
- **pefile 2024.8.26** (**MIT**) and **capstone 5.0.9** (**BSD-3-Clause**).

## GOG Unpacking Tools in the Mac App
These are separate programs in `Contents/Resources/tools`, copied unchanged from [Homebrew](https://brew.sh) with the libraries they load, apart from where they look for those libraries. Their licenses don't apply to the launcher. The full texts are in `Contents/Resources/licenses`. `platforms/macos/install-gog-tools.sh` gets the tools.

- **innoextract 1.9**: **zlib License**. [Source](https://github.com/dscharrer/innoextract/releases/tag/1.9).
- **unar 1.10.8** and the **Universal Detector 1.1** inside it: **LGPL-2.1-or-later**. Source: [unar](https://github.com/MacPaw/XADMaster/archive/refs/tags/v1.10.8.tar.gz), [Universal Detector](https://github.com/MacPaw/universal-detector/archive/refs/tags/1.1.tar.gz) and [how Homebrew builds them](https://github.com/Homebrew/homebrew-core/blob/HEAD/Formula/u/unar.rb).
- **Boost** (**BSL-1.0**), **ICU** (**Unicode-3.0**), **XZ Utils' liblzma** (**0BSD**) and **Zstandard** (**BSD-3-Clause**).
