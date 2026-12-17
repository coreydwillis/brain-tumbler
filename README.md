<p align="center">
  <img src="packaging/io.github.coreydwillis.PsyCoopDX.svg" alt="psycoopdx logo" width="128" height="128">
</p>

<h1 align="center">psycoopdx</h1>

<p align="center">
  An online cooperative and multiplayer mod for Psychonauts (2005) on Linux, Windows, and macOS — inspired by <a href="https://github.com/coop-deluxe/sm64coopdx">sm64coopdx</a>.
</p>

<p align="center">
  <a href="https://github.com/coreydwillis/psycoopdx/releases"><img src="https://img.shields.io/github/v/release/coreydwillis/psycoopdx?include_prereleases&label=release" alt="Latest release"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue" alt="License: MIT"></a>
  <img src="https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20(Native)%20%7C%20Windows-0078d4" alt="Platforms: Linux, macOS (Native), Windows">
  <a href="https://github.com/coreydwillis/psycoopdx/actions/workflows/build.yml"><img src="https://github.com/coreydwillis/psycoopdx/actions/workflows/build.yml/badge.svg" alt="CI Build"></a>
</p>

## What Is psycoopdx?

`psycoopdx` brings drop-in online multiplayer to the 2005 PC release of *Psychonauts*. Like `sm64coopdx` for *Super Mario 64*, everyone can roam Whispering Rock and jump into different Mental Worlds independently while sharing campaign progression, or meet up in the same mind for co-op, **Hide & Seek**, and **Tag** as different characters from the game.

## Features

- **Independent Levels & Open World** - Players do not have to stay in the same level. One player can explore Whispering Rock while others complete different Mental Worlds simultaneously.
- **Shared Progression** - Synchronizes PSI powers, PSI rank, arrowheads, unlocked minds, camper brains, and scavenger hunt items across the lobby.
- **Area-Host Entity Sync** - The first player to enter a level automatically becomes its authoritative Area Host for collectibles, doors, and world entities, migrating seamlessly if they leave.
- **Zero-Config LAN & Invite Codes** - Lobbies on the same Wi-Fi/LAN appear automatically in the launcher's Live LAN Browser. Share a short `PSY-XXXX-XXXX-XXXX` Invite Code to play online over Tailscale or port-forwarded UDP.
- **Game Modes** - Built-in **Co-op Campaign**, **Hide & Seek** (with arena warp, hiding countdown, and proximity tagging), and **Tag**, plus a `sm64coopdx`-style `gGlobalSyncTable` / `gPlayerSyncTable` Lua modding architecture.
- **Playable Characters** - Switch between Raz, Lili, Dogen, Sasha Nein, Milla Vodello, Ford Cruller, Coach Oleander, and Boyd Cooper in the launcher or via `/char`.
- **Crossplay** - Native Linux, Windows, and macOS (via Whisky/CrossOver/Wine) all speak the same platform-independent UDP protocol and play together in the same lobby.
- **Nebula GOG Companion** - Ships as a GTK4/libadwaita Flatpak (`io.github.coreydwillis.PsyCoopDX`) designed to install and launch as an optional add-on from [nebula-gog](https://github.com/coreydwillis/nebula-gog).

See [Using the Launcher](docs/launcher.md) and [Multiplayer Guide](docs/multiplayer.md) for every setting and command.

## Requirements

- A legitimate PC copy of *Psychonauts* (2005) from **GOG** or **Steam**
- **Linux:** Native GOG/Steam 32-bit Linux install (or Windows version via Proton/Wine)
- **Windows:** Windows 10 or 11 with the GOG or Steam PC version
- **macOS:** Intel or Apple Silicon Mac running the Windows PC version inside **Whisky**, **CrossOver**, or **Wine** *(Apple dropped 32-bit support in macOS 10.15, so the legacy 32-bit macOS binary cannot run natively)*

## Install on Linux (Recommended — Flatpak / Nebula GOG)

1. Download `PsyCoopDX_<version>_Linux.flatpak` from [Releases](https://github.com/coreydwillis/psycoopdx/releases).
2. Install it for your user:
   ```bash
   flatpak install --user -y PsyCoopDX_<version>_Linux.flatpak
   ```
3. Launch **psycoopdx** from your app menu (or directly from **Nebula GOG** once added as an optional add-on).

For non-Flatpak Linux setups, download `psycoopdx-linux-x86.tar.gz` and run `./launch_linux_gog.sh`. See [Getting Started](docs/getting-started.md).

## Install on Windows

1. Download `psycoopdx-win32-x86.zip` from [Releases](https://github.com/coreydwillis/psycoopdx/releases).
2. Extract `dinput8.dll` and `psycoopdx.ini.example` (renamed to `psycoopdx.ini`) into the same folder as `Psychonauts.exe`.
3. Edit `psycoopdx.ini` to set `mode = host` or `mode = client` and launch *Psychonauts*.

## Install on macOS (Native App `.dmg` — No Wine Needed!)

GOG's updated macOS release (`psychonauts_enUS_gog_3_46977.pkg`) is a **native 64-bit `x86_64` app** that runs natively on Intel Macs and via Rosetta 2 on Apple Silicon (M1–M4):

1. Install *Psychonauts* to `/Applications/Psychonauts.app` from your GOG `.pkg` installer.
2. Download `PsyCoopDX_<version>_macOS.dmg` from [Releases](https://github.com/coreydwillis/psycoopdx/releases), open it, and drag **psycoopdx.app** to **Applications**.
3. Open **psycoopdx**. macOS stops unnotarized apps the first time — go to **System Settings > Privacy & Security** and click **Open Anyway**.
4. Use the **Host Game** tab (auto-generated Invite Code + 1-click Copy) or **Join Game** tab (Live LAN Browser or Invite Code) and click **Launch Psychonauts**!

See [macOS Crossplay Guide](docs/macos-guide.md) for CLI launcher and optional Whisky/CrossOver instructions.

## Documentation

- [Documentation Index](docs/README.md) - Full list of guides.
- [Getting Started](docs/getting-started.md) - Install, host, join, and play online with friends.
- [Using the Launcher](docs/launcher.md) - Host tab, Join tab, LAN Browser, Invite Codes, and `psycoopdx.ini`.
- [Multiplayer Architecture](docs/multiplayer.md) - Independent levels, Area-Host authority, and shared progression.
- [Game Modes & Characters](docs/multiplayer-modes.md) - Co-op, Hide & Seek, Tag, and Character Select.
- [macOS Crossplay Guide](docs/macos-guide.md) - Playing Linux ↔ macOS and Windows ↔ macOS.
- [Nebula GOG Integration](docs/nebula-integration.md) - Adding `psycoopdx` as an optional add-on in `nebula-gog`.
- [Troubleshooting](docs/troubleshooting.md) - Firewalls, Wine overrides, and how to report a bug.
- [Roadmap](docs/roadmap.md) - What works today and what is planned next.
- [Development Guide](docs/development.md) - Building locally, running tests, and tracking `psychonauts-decomp`.

## Contributing

Bug reports, ideas, and pull requests are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md).

## About AI

`psycoopdx` was built with the help of AI coding assistants under the maintainer's direction, testing, and review. All code is MIT-licensed and contains no copyrighted game assets.

## Credits

Maintained by [Corey Willis](https://github.com/coreydwillis). Inspired by and informed by:

- [`coop-deluxe/sm64coopdx`](https://github.com/coop-deluxe/sm64coopdx) - Multiplayer architecture, `gGlobalSyncTable` / `gPlayerSyncTable`, Area-Host sync, and gamemode design.
- [`DrDecki/psychonauts-decomp`](https://github.com/DrDecki/psychonauts-decomp) - Ongoing PC decompilation tracked automatically via `scripts/sync_decomp.py`.
- [`scrunguscrungus/astralathe`](https://gitlab.com/scrunguscrungus/astralathe) & PN Hub - Pioneering *Psychonauts* PC modding and Lua research.
- **Double Fine Productions** - Original creators of *Psychonauts* (2005).

See [CREDITS.md](CREDITS.md) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for details.

## License

`psycoopdx` is released under the **MIT License** (see [LICENSE](LICENSE)).

*Psychonauts* and all related characters, names, and assets are the property of Double Fine Productions / Xbox Game Studios. This is an unofficial fan project, is not affiliated with them, and **contains no copyrighted game files**.
