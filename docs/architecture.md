# psycoopdx Architecture

To find the file for a change, see [Working on psycoopdx Without the Game](developer-guide.md).

`psycoopdx` is designed around a decoupled **Two-Phase Architecture** so we can ship playable multiplayer on the retail PC version of *Psychonauts* (2005) today while remaining ready to port onto [`DrDecki/psychonauts-decomp`](https://github.com/DrDecki/psychonauts-decomp) as its native C++ engine build matures.

## 1. Core Layers

| Layer | Directory | Responsibility |
| :--- | :--- | :--- |
| **Engine Adapter** | `src/adapter/` | Abstracts `Psychonauts.exe` hooks + Lua 4.0 VM bridge (Phase 1) vs. native decomp calls (Phase 2). |
| **Sync Engine** | `src/sync/` | `PlayerState`, `NetworkPlayer`, `SavedProgression`, `SyncTable` (`gGlobalSyncTable` / `gPlayerSyncTable`). |
| **Networking** | `src/net/` | psycoopdx's own UDP protocol, LAN discovery, and PsyNet 2 online play (libjuice for direct connections, libhydrogen for encryption). |
| **Session & Area Host** | `src/core/` | Independent-level presence tracking and automatic per-level Area-Host authority migration. |
| **Mod Lua Runtime** | `src/mods/` | Lua 5.4 sandbox exposing a `sm64coopdx`-inspired Mod API bridged to the game's Lua 4.0 VM. |
| **UI Overlay** | `src/ui/` | psycoopdx's own overlay for chat, menus, the player roster, the emote wheel and mod HUDs. Drawn with OpenGL on Linux and macOS, and GDI on Windows. |

## 2. Independent Levels & Area-Host Authority

Just like `sm64coopdx`:
- Each connected player has a `level_code` (e.g., `CASA` for Whispering Rock, `MMI1` for Milkman Conspiracy, `BVES` for Black Velvetopia).
- Players do **not** have to be in the same level. Remote player puppets are only spawned for peers sharing your current `level_code`.
- The lowest-indexed connected player currently in a given `level_code` is automatically elected **Area Host** for that level and simulates its doors, switches, collectibles, and enemies. When they leave, authority migrates automatically to the next player in that level.
- Campaign progression (`Saved` table flags: PSI powers, rank, brains, baggage, vaults, scavenger items, unlocked minds) is synchronized globally so players can split up and complete different minds concurrently.
