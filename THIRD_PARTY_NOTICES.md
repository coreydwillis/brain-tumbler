# Third-Party Notices & Licensing Policy

## 1. Repository License (MIT)
All original code authored in Brain Tumbler is released under the **MIT License** (see `LICENSE`), which is permissive and one-way compatible with GPLv3.

## 2. Clean-Room Policy for Upstream Decomp (`DrDecki/psychonauts-decomp`)
`DrDecki/psychonauts-decomp` switched from MIT to **GPLv3** in November 2026. To keep Brain Tumbler cleanly licensed under MIT:
- **Do NOT copy-paste GPLv3 C++ source files** from `psychonauts-decomp` directly into Brain Tumbler.
- **Allowed under MIT:** Recording factual compatibility data (memory addresses, struct field offsets, calling conventions, Lua function names, and engine behavior notes) and writing clean, original MIT-licensed adapter code in `src/adapter/`.
- **Phase 2 Native Decomp Builds:** If a future build compiles or links Brain Tumbler directly into the GPLv3 `psychonauts-decomp` executable, that combined binary distribution must comply with **GPLv3** (which MIT code is fully compatible with), while the standalone Brain Tumbler codebase remains MIT-licensed.

## 3. Strict No-Game-Assets Policy
No proprietary *Psychonauts* files may ever be committed to this repository. This includes (but is not limited to):
- `Psychonauts.exe` or original game DLLs
- `.pkg`, `.ppf`, `.lpf`, `.lub`, `.plb`, `.jan`, `.isb`, `.dds`, `.bik` files
- Raw decompiled copies of Double Fine's original Lua gameplay scripts

`.gitignore` explicitly blocks common *Psychonauts* asset extensions to prevent accidental commits.

## 4. Embedded & Bundled Third-Party Libraries (MIT / zlib)
- **Lua 5.4.7** (Copyright (C) 1994-2024 Lua.org, PUC-Rio), licensed under the **MIT License**. Compiled statically with hidden symbol visibility inside `brain_tumbler_core` (omitting `io`, `os`, `package`, and `debug` libraries) to power the sandboxed community modding API.
- **sdl12-compat** (Copyright (C) 1997-2026 Sam Lantinga & SDL contributors), licensed under the **zlib License**. Built as a 32-bit `libSDL-1.2.so.0` compatibility shim inside the Linux Flatpak bundle so *Psychonauts* runs natively on modern **Wayland** (via `org.freedesktop.Platform.Compat.i386` SDL2/SDL3) without requiring legacy X11 permissions.
- **stb_easy_font 1.2** (Sean Barrett), in the **public domain** or under the **MIT License**, whichever you choose. Its unchanged source is `brain-tumbler/native/shared/stb_easy_font.h`. It has the letters for **Show Framerate** in single player.

## PsyNet 2

The game library and the relay program include unmodified [Monocypher 4.0.2](https://monocypher.org)
(Copyright (c) 2017-2023, Loup Vaillant, Michael Savage and Fabio Scotoni), which signs and checks rooms. It's under
the 2-clause BSD license or CC0 1.0, whichever you prefer. We use it under CC0.

The clients include unmodified [libjuice 1.7.6 source](https://github.com/paullouisageneau/libjuice/tree/v1.7.6)
under the [Mozilla Public License 2.0](https://www.mozilla.org/MPL/2.0/).
[libhydrogen source](https://github.com/jedisct1/libhydrogen/tree/05d569efd91bde52f722f29b5937df99c75d22bc)
is included under the following terms.

/*
 * ISC License
 *
 * Copyright (c) 2017-2026
 * Frank Denis <j at pureftpd dot org>
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */
