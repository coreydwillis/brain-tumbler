<p align="center">
  <img src="packaging/io.github.coreydwillis.PsyCoopDX.svg" alt="psycoopdx logo" width="128" height="128">
</p>

<h1 align="center">psycoopdx</h1>

<p align="center">
  An online cooperative and multiplayer mod for Psychonauts (2005) on Linux, Windows, and macOS - inspired by <a href="https://github.com/coop-deluxe/sm64coopdx">sm64coopdx</a>.
</p>

<p align="center">
  <a href="https://github.com/coreydwillis/psycoopdx/releases"><img src="https://img.shields.io/github/v/release/coreydwillis/psycoopdx?include_prereleases&label=release" alt="Latest release"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue" alt="License: MIT"></a>
  <img src="https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20(Native)%20%7C%20Windows-0078d4" alt="Platforms: Linux, macOS (Native), Windows">
  <a href="https://github.com/coreydwillis/psycoopdx/actions/workflows/build.yml"><img src="https://github.com/coreydwillis/psycoopdx/actions/workflows/build.yml/badge.svg" alt="CI Build"></a>
</p>

## What Is psycoopdx?

`psycoopdx` brings drop-in online multiplayer to the 2005 PC release of *Psychonauts*. Like `sm64coopdx` for *Super Mario 64*, everyone can roam Whispering Rock and jump into different Mental Worlds independently while sharing campaign progression, or meet up in the same mind across **15 built-in multiplayer modes** as **60 playable characters** from the game.

## Features

- **Independent Levels & Open World** - Players do not have to stay in the same level. Explore Whispering Rock together or split across different Mental Worlds simultaneously, with Story Co-op (keep all cutscenes) or Open-World (skip cutscenes & opening logos) modes.
- **Shared Co-op World, Progression & Inventory** - Synchronizes PSI powers, PSI rank, arrowheads, PSI cards/cores, cobwebs, collectibles, broken crates/props, doors/switches, quest objectives, and shared inventory items across the lobby.
- **Area-Host Entity & NPC Sync** - The first player in a level automatically acts as its Area Host for collectibles, breakables, and 10 Hz NPC/enemy movement & animations, migrating seamlessly if they leave.
- **All 60 Playable Characters in Every World** - Play as Raz, Lili, Dogen, Sasha Nein, Milla Vodello, Ford Cruller, Coach Oleander, Boyd Cooper, Straitjacket Raz, Bobby Zilch, Censor, Burly Censor, Sheegor, Dr. Loboto, G-Man, Gloria, Fred, Crispin, Becky, Jasper Rolls, The Phantom, Den Mother, Rainbow Squirt, Kochamara, Augustus Aquato, Knife Thrower, Meat Circus Bunny, Bulldog Painter, Hearty Knight, all the Camp Kids, Velvetopia Luchadores, Bosses, and rare cut models in any of the 48 playable levels (automatically cached from your own installed game packfiles at runtime; no copyrighted files bundled), with native/retargeted animations, authentic per-character action vocals & spawn voice lines, `B` 8-slice Radial Emote Wheel, and synced PSI/melee visual FX.
- **15 Built-In Game Modes, Auto PSI Power Loadouts, Psychic Merits & Chaos Mutators** - **Co-op Campaign** (with clean default UI + Advanced Co-op Settings toggle, Save Slots 1-3, Gated vs Free-Roam mode, Co-op Psychic Revive, Shared Healing, Discovery Feed, and `F4`/`⌥4` Psychic Rally), **Free-Roam Hangout** (chill open sandbox with all 8 PSI powers, items, 48 maps, and Collective Unconscious doors unlocked), **Psychic Battle Royale** (slow-fall Sky Drop with WASD steering into a shrinking golden Safe Zone until Last Mind Standing), **Hide & Seek**, **Psychic Tag**, **Figment Hunt**, **King of the Mind**, **Mental Race**, **Censor Infection**, **Boss Rush Gauntlet**, **Psychic Crown Keep-Away**, **Floor Is Lava**, **Psychic Freeze Tag**, **Psychic Hot Potato**, and **Psychic Bounty Hunt** (Most Wanted escalating PvP bounties), all switchable live in-game (`F11` / `⌥-` or `/randommode`) with automatic per-mode and per-role 3-slot PSI Power Loadouts (`/loadout`). Includes 10 unlockable **Psychic Merit Badges** & Roster Titles (`/merits`, `/title`), **Smart Lobby Ready-Checks** with auto-start (`/readycheck`), 5 one-click **Party Chaos Mutators** (`/chaos`), **Lobby Map & Mode Voting** (`/vote`, `/yes`, `/no`), **1v1 Psychic Duels** (`/duel`), Server Gravity (50% Moon), Player Speed (150% Turbo), Character Scale (50%-175% Tiny/Giant), One-Hit KO Hardcore Mode (`/onehit`), Synced 3-2-1-GO! Countdowns (`/countdown`), Session Leaderboard & MVP (`/mvp`), Teammate Spectate Mode (`/spectate`), Photo Mode (`/photo`), local runtime character portraits, and Diablo-style droppable 3D World Portals (`/townportal`, `/cu`).
- **Sandboxed Lua 5.4 Modding API** - Run `sm64coopdx`-style community `mods/*.lua` scripts (`gGlobalSyncTable`, `gPlayerSyncTable`, `gNetworkPlayers`, `hook_event`, `hook_chat_command`) with strict sandboxing, instruction-budget protection, automatic `TAB` command completion, and live `/mods` + `/reloadmods` hot-reloading. See [Lua 5.4 Modding API](docs/modding-api.md).
- **Interactive In-Game Chat, Slash Console & Quick Menu (`F2` / `F3` / `/`)** - Open the framed in-game **Quick-Action Menu** (`F2` / `⌥2`) or type live chat messages and slash commands (`F3` / `⌥3` / `/`) with `TAB` autocomplete, command history, and automatic movement-control locking across Linux, macOS, and Windows.
- **Psychic HUD, Teammate Radar, Pings & Psychic Rally** - OpenGL HUD overlay (Linux & macOS) and Win32 HUD overlay (Windows) with yaw-rotated teammate & objective radar, `F5`/`⌥5` 3D Thought Bubble waypoint pings, `F4`/`⌥4` quick-chat emotes (which heal nearby teammates +2 Mental Health in Co-op), real UDP RTT ping (`ms`) in the `TAB` roster, low-HP teammate alerts, and graceful host-quit handling.
- **Seamless Online Dedicated Servers, 1-Step Invites & Server Browser** - Run a dedicated `psycoop_relay` server via Docker Compose, hardened `systemd`, or Fly.io (no Tailscale or player port-forwarding needed) with NAT hole-punching + instant relay fallback, 1-step Online Invites (`CAMP-482@relay.example.com:27779`), public/unlisted server browsing, SHA-256 salted password protection (zero plaintext over UDP or in `.ini`), brute-force rate limiting, and runtime external community offensive-word filtering (LDNOOBW fetched & cached at runtime; zero words stored in repo). See [Online Relay & Dedicated Server Guide](docs/online-relay.md).
- **Native Crossplay (Linux ↔ macOS ↔ Windows)** - Native Linux (Flatpak with automatic update + auto-relaunch), native 64-bit macOS (`.dmg` with `⌥+2`..`⌥+⌫` Option shortcuts), and native Windows Fluent launcher (`PsyCoopDX_<version>_Windows_Setup.exe` + `dinput8.dll`) all join the exact same UDP lobby.
- **Nebula GOG & Psychonauts Launcher Companion** - Ships as a GTK4/libadwaita Flatpak (`io.github.coreydwillis.PsyCoopDX`) designed to launch from [nebula-gog](https://github.com/coreydwillis/nebula-gog), and automatically detects & inherits modernization fixes and settings from [psychonauts-launcher](https://github.com/coreydwillis/psychonauts-launcher) when installed on the same Linux, macOS, or Windows system.

See [Using the Launcher](docs/launcher.md) and [Multiplayer Guide](docs/multiplayer.md) for every setting and command.

## Requirements

- A legitimate PC copy of *Psychonauts* (2005) from **GOG** or **Steam** (App ID `3830`)
- **Linux:** Native GOG or **Steam** 32-bit Linux install (auto-detected across `~/.local/share/Steam`, Flatpak Steam, and secondary `libraryfolders.vdf` drives/SD cards; Proton installs are also supported via `WINEDLLOVERRIDES="dinput8=n,b" %command%`)
- **Windows:** Windows 10 or 11 with the **Steam** (auto-detected via Registry + `libraryfolders.vdf` with `SteamAppId=3830`) or **GOG** PC version
- **macOS:** Native 64-bit GOG macOS install (`Psychonauts.app`, runs natively on Intel Macs and via Rosetta 2 on Apple Silicon M1–M4), or Windows Steam via CrossOver/Whisky (`dinput8=n,b`)

## In-Game Multiplayer Controls

| Action | Linux / Windows | macOS (No Fn Needed!) |
| :--- | :--- | :--- |
| Interactive Quick-Action Menu | `F2` | `⌥2` (or `F2`) |
| In-Game Chat & Slash-Command Console | `F3` or `/` | `⌥3` or `/` (or `F3`) |
| 8-Slice Radial Emote Wheel (Anim & Voice) | `B` | `B` |
| Quick-Chat & Psychic Rally Emote | `F4` | `⌥4` (or `F4`) |
| Drop 3D Psychic Waypoint Ping | `F5` | `⌥5` (or `F5`) |
| Cycle Playable Character (all 60) | `F6` | `⌥6` (or `F6`) |
| Teleport / Warp to Teammate (cycles peers) | `F7` | `⌥7` (or `F7`) |
| Summon All Players to Your Level (Host) | `F8` | `⌥8` (or `F8`) |
| Player Roster, Ping (ms) & Scores | Hold `TAB` / Toggle `F9` | Hold `TAB` / Toggle `⌥9` |
| Start / Restart Match Round (Host) | `F10` | `⌥0` (or `F10`) |
| Switch Gamemode Live (Host) | `F11` | `⌥-` (or `F11`) |
| Leave Multiplayer -> Main Menu (2x press) | `F12` (2x) | `⌥⌫` (2x) (or `F12`) |

## Install on Linux (Recommended - Flatpak / Nebula GOG)

1. Download `PsyCoopDX_<version>_Linux.flatpak` from [Releases](https://github.com/coreydwillis/psycoopdx/releases).
2. Install it for your user:
   ```bash
   flatpak install --user -y PsyCoopDX_<version>_Linux.flatpak
   ```
3. Launch **psycoopdx** from your app menu (or directly from **Nebula GOG** once added as an optional add-on).

For non-Flatpak Linux setups, download `psycoopdx-linux-x86.tar.gz` and run `./launch_linux_gog.sh`. See [Getting Started](docs/getting-started.md).

## Install on Windows

1. Download `PsyCoopDX_<version>_Windows_Setup.exe` from [Releases](https://github.com/coreydwillis/psycoopdx/releases) and run it.
2. The single-file Fluent installer installs the native **PsyCoopDX** launcher, `dinput8.dll`, `psycoop_relay.exe`, and sample Lua mods with zero extra runtimes required, adds Start Menu / Desktop shortcuts, and registers a clean uninstaller in Windows Apps & Features.
3. Open **PsyCoopDX**, verify your Psychonauts folder (auto-detected for Steam and GOG), pick your character and mode, and click **Host & Launch** or **Join & Launch** - `dinput8.dll` is staged automatically.

## Install on macOS (Native App `.dmg` - No Wine Needed!)

GOG's updated macOS release (`psychonauts_enUS_gog_3_46977.pkg`) is a **native 64-bit `x86_64` app** that runs natively on Intel Macs and via Rosetta 2 on Apple Silicon (M1–M4):

1. Install *Psychonauts* to `/Applications/Psychonauts.app` from your GOG `.pkg` installer.
2. Download `PsyCoopDX_<version>_macOS.dmg` from [Releases](https://github.com/coreydwillis/psycoopdx/releases), open it, and drag **psycoopdx.app** to **Applications**.
3. Open **psycoopdx**. macOS stops unnotarized apps the first time - go to **System Settings > Privacy & Security** and click **Open Anyway**.
4. Use the **Host Game** tab (auto-generated Invite Code + 1-click Copy) or **Join Game** tab (Live LAN Browser or Invite Code) and click **Launch Psychonauts**!

See [macOS Crossplay Guide](docs/macos-guide.md) for CLI launcher and optional Whisky/CrossOver instructions.

## Documentation

- [Documentation Index](docs/README.md) - Full list of guides.
- [Getting Started](docs/getting-started.md) - Install, host, join, and play online with friends.
- [Online Relay & Dedicated Server Guide](docs/online-relay.md) - Seamless online multiplayer without Tailscale (Docker, systemd, Fly.io, 1-step Online Invites).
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
