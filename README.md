<p align="center">
  <img src="packaging/io.github.coreydwillis.PsychonautsLauncher.svg" alt="Psychonauts Launcher logo" width="128" height="128">
</p>

<h1 align="center">Psychonauts Launcher</h1>

<p align="center">
  A pre-launch display, graphics, and compatibility configurator for Psychonauts (2005).
</p>

<p align="center">
  <a href="https://github.com/coreydwillis/psychonauts-launcher/releases"><img src="https://img.shields.io/github/v/release/coreydwillis/psychonauts-launcher?include_prereleases&label=release" alt="Latest release"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0--or--later-blue" alt="License: GPL-3.0-or-later"></a>
  <img src="https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20%7C%20Windows-0078d4" alt="Platforms: Linux, macOS, and Windows">
</p>

## What Is Psychonauts Launcher?

Psychonauts Launcher lets you configure resolution, fullscreen, graphics quality, and Wayland/HiDPI compatibility before starting **Psychonauts (2005)**. It writes directly to `DisplaySettings.ini` and uses **Gamescope** automatically on Bazzite and SteamOS to prevent the zoomed and cropped fullscreen issue common with the legacy Linux port.

## Features

- **Display Settings** - Choose resolution presets (720p, 1280x800, 1080p, 1440p, 4K) or custom dimensions, toggle **Fullscreen** and **Vertical Sync (VSync, off by default to eliminate mouse lag)**, and adjust **Gamma Correction**.
- **Graphics Quality** - Toggle **Shadows**, **Anti-Aliasing (FSAA)**, **Full-Screen Effects (FSFX)**, and **Advanced Shading**.
- **Camera & Controls Tab (Linux, macOS, Windows)** - Dedicated tab for camera behavior and full button remapping across all saved Psychonauts player profiles:
  - Configure **Horizontal (X)**, **Vertical (Y)**, and **First-Person Vertical** look directions independently, toggle **Auto-Center Camera Behind Raz** (`SmartCamera`) and **Auto-Level Camera Pitch** (`CameraAltitudeDampening`), tune **Mouse Sensitivity** and **Controller Deadzone**, toggle **Controller Rumble**, and fix the **Modern Controller Infinite Camera Spin** bug (`JoyRotX` / `JoyRotY`).
  - Switch between one-click layouts (**Modern PC** with `E` Interact, **Classic Psychonauts**, **ESDF**, and **Modern Controller** for Xbox, PlayStation, and Steam Deck with Jump on A/Cross, Attack on X/Square, Cancel on B/Circle, and PSI Powers on RB + D-Pad) or rebind every individual keyboard, mouse, and gamepad action with automatic duplicate-key swapping.
- **Linux Compatibility Fixes** - Automatically detects `gamescope` on Bazzite and SteamOS for clean Wayland/HiDPI fullscreen and cursor grab, supports SDL 1.2 audio driver overrides (`auto` / `pulse` / `alsa`), and includes an opt-in System OpenAL workaround (with reversible `.bak` backup and raised `sources = 1024` config) for crackling or silent audio.
- **Windows Compatibility Fixes** - Applies `HIGHDPIAWARE` scaling override to prevent zoomed/cropped windows and cursor offset on 125%–200% displays, plus optional Windows XP SP3 compatibility mode and 2-core CPU affinity limit for cutscene/startup stability.
- **macOS Compatibility Fixes** - Disables Retina HiDPI backing-scale mismatches (`SDL_VIDEO_HIGHDPI_DISABLED=1`) and strips Steam Overlay injection (`DYLD_INSERT_LIBRARIES`) to prevent startup and fullscreen crashes.
- **Automatic Updates** - Checks official GitHub Releases in the background (with strict GitHub host & redirect verification) and supports one-click self-updates for Linux Flatpak, macOS `.dmg`, and Windows Setup `.exe` installs.
- **Auto-Detection and Privacy** - Automatically finds GOG and Steam installs, uses network access only for GitHub Releases update checks, and writes directly to Psychonauts's native settings and profile files.
- **Nebula Integration** - Recommended and updated automatically inside [Nebula](https://github.com/coreydwillis/nebula-gog).

## Install on Linux (Bazzite, SteamOS, and Flatpak)

Download the latest `.flatpak` bundle from [Releases](https://github.com/coreydwillis/psychonauts-launcher/releases), or install it automatically from **Nebula**:

```bash
flatpak install --user Psychonauts_Launcher_<version>_Linux.flatpak
flatpak run io.github.coreydwillis.PsychonautsLauncher
```

## Install on macOS

Download `Psychonauts_Launcher_<version>_macOS.dmg` from [Releases](https://github.com/coreydwillis/psychonauts-launcher/releases), open it, and drag **Psychonauts Launcher** to **Applications**. Requires macOS 14+ (fully native Swift app; no Python required).

## Install on Windows

Download `Psychonauts_Launcher_<version>_Windows_Setup.exe` from [Releases](https://github.com/coreydwillis/psychonauts-launcher/releases) and run it. The single-file Fluent installer bundles the native Windows launcher and Direct3D 9 graphics enhancer with zero extra runtimes required, adds Start Menu / Desktop shortcuts, and registers a clean uninstaller in Windows Apps & Features.

## Running Tests and Building

```bash
python3 -m unittest discover -s tests -v
./packaging/flatpak.sh
```

## Contributing

Bug reports, suggestions, and pull requests are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md).

## About AI

Psychonauts Launcher was written with the help of AI coding assistants under the maintainer's direction, testing, and review.

## License

Licensed under **GPL-3.0-or-later**. See [LICENSE](LICENSE).

Psychonauts is a trademark of its owners. This is an independent fan project and contains no game files.
