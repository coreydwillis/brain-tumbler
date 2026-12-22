# Development

## Repository Layout

| Path | Contents |
| :--- | :--- |
| `psychonauts_launcher/` | Linux app (Python, GTK4, libadwaita). `core/` holds settings, controls, button prompt packs, fixes, graphics, and updater logic. `ui/` holds the window. |
| `platforms/macos/` | Native SwiftUI app (`Package.swift`, `build.sh`) |
| `platforms/windows/` | Native C# Fluent WinForms launcher, Setup installer, and `build.ps1` |
| `platforms/shared/product.json` | Shared product name, version, and IDs used by every platform build |
| `native/` | Graphics enhancer sources for Linux, macOS, and Windows (`d3d9_proxy.cpp`), plus the Windows 32-bit XInput controller proxy (`xinput1_3_proxy.cpp`). `shared/psytweaks.h` runs the gameplay options and game fixes on all three. |
| `shared/tweaks/` | The gameplay options, cheats, and game fixes, which PsyCoopDX has a copy of. Read its [README](https://github.com/coreydwillis/psychonauts-launcher/blob/main/shared/tweaks/README.md) before changing one. |
| `packaging/` | Flatpak (`flatpak.sh`), Debian/Ubuntu/Mint (`deb.sh`), and Arch Linux (`arch.sh`, `arch/PKGBUILD`) build scripts, desktop file, and AppStream metadata |
| `parity/` | Cross-platform feature parity contract (`features.json`) and parity checker tests |
| `scripts/` | Helper scripts (`build_linux_graphics.sh`, `check_parity.py`, `check_snapshots.py`, `embed_tweaks.py`, `generate_icons.py`, UI test scripts) |
| `tests/` | Python unit tests |

See [How It Works](how-it-works.md) for what each part does.

## Running from Source (Linux)

Requires Python 3, PyGObject, GTK4, and libadwaita:

```bash
./psychonauts-launcher
# or point it at a specific install:
./psychonauts-launcher --game-dir ~/Games/GOG/Psychonauts
```

## Running Tests

```bash
python3 -m unittest discover -s tests -v
python3 scripts/check_parity.py
```

### Gameplay options and game fixes

After changing `shared/tweaks/tweaks.lua`, run `python3 scripts/embed_tweaks.py` to update the copy that's compiled into the libraries. Then run it in Lua 4.0 with stand-ins for the game's objects. This needs a C compiler and the Lua 4.0 source, which [psychonauts-decomp](https://github.com/coreydwillis/psychonauts-decomp) has:

```bash
./scripts/test_tweaks.sh ../psychonauts-decomp/src/lua
```

This doesn't replace trying a change in the real game. A new option needs the same name in `core/gameplay.py`, `LauncherCore.cs`, `PsychonautsLauncherApp.swift`, `tweaks.lua`, and `options.json`, and it has to go into PsyCoopDX too. See [The Rule](https://github.com/coreydwillis/psychonauts-launcher/blob/main/shared/tweaks/README.md#the-rule).

## Building

### Linux graphics library

Builds the 32-bit `libpsygraphics.so` into `psychonauts_launcher/native/`. Uses `gcc -m32`, or falls back to a Podman `ubuntu:22.04` container:

```bash
./scripts/build_linux_graphics.sh
```

### Linux Flatpak

```bash
./packaging/flatpak.sh
```

- Builds `libpsygraphics.so` automatically if it's missing. Set `PSY_ALLOW_NO_SO=1` to skip it.
- Bundles a 32-bit `sdl12-compat` from `build-sdl12-compat/` if present. The release workflow builds this from pinned SDL2 and sdl12-compat sources.
- Validates the desktop and AppStream files.
- Outputs `out/Psychonauts_Launcher_<version>_Linux.flatpak`.

### Linux `.deb` (Ubuntu, Debian, Linux Mint)

```bash
./packaging/deb.sh
```

- Builds `libpsygraphics.so` automatically if it's missing. Set `PSY_ALLOW_NO_SO=1` to skip it.
- Bundles `build-sdl12-compat/libSDL-1.2.so.0` into `/usr/share/psychonauts-launcher/lib32/` if present.
- Outputs `out/Psychonauts_Launcher_<version>_Linux_amd64.deb`.

### Arch Linux `.pkg.tar.zst`

```bash
./packaging/arch.sh
```

- Uses `makepkg` natively on Arch Linux, or builds inside the official `archlinux:base-devel` Docker image on other distros.
- Outputs `out/psychonauts-launcher-<version>-1-x86_64.pkg.tar.zst`.

### macOS `.dmg`

Requires macOS 14+ and Swift:

```bash
./platforms/macos/build.sh
```

Builds the SwiftUI app, a universal `libpsygraphics.dylib`, and an ad hoc signed `platforms/macos/out/Psychonauts_Launcher_<version>_macOS.dmg`.

### Windows Setup

Requires the .NET Framework 4 C# compiler (or Roslyn) and MSVC x86 tools for the 32-bit `psygraphics_d3d9.dll` graphics proxy and `xinput1_3.dll` controller proxy:

```powershell
.\platforms\windows\build.ps1
```

Outputs `platforms/windows/out/Psychonauts_Launcher_<version>_Windows_Setup.exe` plus a `.sha256` file. The Setup installs per-user to `%LOCALAPPDATA%\Programs\Psychonauts Launcher` and supports `/install`, `/uninstall`, `/silent`, `/dir=`, `/open`, `/nodesktop`, and `/nostartmenu`.

To check the controller proxy on its own:

```powershell
.\scripts\test_xinput_proxy.ps1
```

Add `-Game "C:\path\to\Psychonauts.exe"` to also check that the proxy finds the right place in your copy of the game. The game isn't started or changed.

## Continuous Integration

- **CI** (`.github/workflows/ci.yml`) runs on pushes and pull requests to `main`. It runs the unit tests on Windows, builds the Windows Setup, checks the controller proxy, verifies silent install and uninstall, runs `--navigation-test`, and captures light/dark UI snapshots.
- **Platform Parity** (`.github/workflows/parity.yml`) runs `scripts/check_parity.py`, runs the unit tests and the gameplay script on Linux, builds the macOS app, takes a picture of each tab on macOS and Linux, validates the Flatpak manifest, and runs Windows UI checks.
- **Release** (`.github/workflows/release.yml`) runs on `v*` tags. It builds the Linux Flatpak, `.deb`, and Arch `.pkg.tar.zst`, the macOS `.dmg`, and the Windows Setup `.exe` (with `.sha256`), and attaches them to the GitHub Release. Every release is published as a pre-release. After testing it, edit the release on GitHub and untick **Set as a pre-release** to offer it to players. To test a build without publishing it, run the workflow by hand from the **Actions** tab. That makes a draft release, which only people who can edit the repository see. Delete the draft when you're done.

## Environment Variables

| Variable | Purpose |
| :--- | :--- |
| `PSYCHONAUTS_INI_PATH` | Override the `DisplaySettings.ini` location (Linux) |
| `PSYCHONAUTS_LAUNCHER_APP_BUNDLE` | Override the `.app` path used by the macOS self-updater |
| `PSYCHONAUTS_LAUNCHER_APP_DIR` | Override the install folder used by the Windows self-updater |
| `PSY_ALLOW_NO_SO` | Let `flatpak.sh` build without the Linux graphics library |
