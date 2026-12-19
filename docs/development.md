# Development

## Repository Layout

| Path | Contents |
| :--- | :--- |
| `psychonauts_launcher/` | Linux app (Python, GTK4, libadwaita). `core/` holds settings, controls, fixes, graphics, and updater logic. `ui/` holds the window. |
| `platforms/macos/` | Native Swift app (`Package.swift`, `build.sh`) |
| `platforms/windows/` | Native C# launcher, Setup installer, and `build.ps1` |
| `platforms/shared/product.json` | Shared product name, version, and IDs used by every platform build |
| `native/` | Graphics enhancer sources for Linux, macOS, and Windows |
| `packaging/` | Flatpak build script, desktop file, and AppStream metadata |
| `scripts/` | Helper scripts (Linux graphics library build, icon generation) |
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
```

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

### macOS `.dmg`

Requires macOS 14+ and Swift:

```bash
./platforms/macos/build.sh
```

Builds the app, a universal `libpsygraphics.dylib`, and an ad hoc signed `platforms/macos/out/Psychonauts_Launcher_<version>_macOS.dmg`.

### Windows Setup

Requires the .NET Framework 4 C# compiler (or Roslyn) and MSVC for the x86 graphics DLL:

```powershell
.\platforms\windows\build.ps1
```

Outputs `platforms/windows/out/Psychonauts_Launcher_<version>_Windows_Setup.exe` plus a `.sha256` file. The Setup installs per-user to `%LOCALAPPDATA%\Programs\Psychonauts Launcher` and supports `/install`, `/uninstall`, `/silent`, `/dir=`, `/open`, `/nodesktop`, and `/nostartmenu`.

## Continuous Integration

- **CI** (`.github/workflows/ci.yml`) runs on pushes and pull requests to `main`. It runs the tests on Linux and Windows, then builds the Windows Setup and runs a silent install and uninstall check.
- **Release** (`.github/workflows/release.yml`) runs on `v*` tags. It builds the Flatpak, `.dmg`, and Windows Setup and attaches them to the GitHub Release. Tags containing `-` are published as prereleases.

## Environment Variables

| Variable | Purpose |
| :--- | :--- |
| `PSYCHONAUTS_INI_PATH` | Override the `DisplaySettings.ini` location (Linux) |
| `PSYCHONAUTS_LAUNCHER_APP_BUNDLE` | Override the `.app` path used by the macOS self-updater |
| `PSYCHONAUTS_LAUNCHER_APP_DIR` | Override the install folder used by the Windows self-updater |
| `PSY_ALLOW_NO_SO` | Let `flatpak.sh` build without the Linux graphics library |
