# Brain Tumbler Architecture

To find the file for a change, see [Working on Brain Tumbler Without the Game](developer-guide.md).

Brain Tumbler has two phases. Phase 1 is what players use today: it loads into the retail game. Phase 2 will run inside the game built by the `recomp` branch of [our fork](https://github.com/coreydwillis/psychonauts-decomp/tree/recomp) of [`DrDecki/psychonauts-decomp`](https://github.com/DrDecki/psychonauts-decomp). That build runs in single player today, and [issue 192](https://github.com/coreydwillis/brain-tumbler/issues/192) tracks multiplayer in it. Everything outside `src/adapter/` is shared by both.

## 1. Core Layers

| Layer | Directory | Responsibility |
| :--- | :--- | :--- |
| **Engine Adapter** | `src/adapter/` | Abstracts `Psychonauts.exe` hooks + Lua 4.0 VM bridge (Phase 1) vs. native decomp calls (Phase 2). |
| **Sync Engine** | `src/sync/` | `PlayerState`, `NetworkPlayer`, `SavedProgression`, `SyncTable` (`gGlobalSyncTable` / `gPlayerSyncTable`). |
| **Networking** | `src/net/` | Brain Tumbler's own UDP protocol, LAN discovery, and PsyNet 2 online play (libjuice for direct connections, libhydrogen for encryption). |
| **Session & Area Host** | `src/core/` | Independent-level presence tracking and automatic per-level Area-Host authority migration. |
| **Mod Lua Runtime** | `src/mods/` | Lua 5.4 sandbox exposing a `sm64coopdx`-inspired Mod API bridged to the game's Lua 4.0 VM. |
| **UI Overlay** | `src/ui/` | Brain Tumbler's own overlay for chat, menus, the player roster, the emote wheel and mod HUDs. Drawn with OpenGL on Linux and macOS, and GDI on Windows. |

## 2. Independent Levels & Area-Host Authority

Just like `sm64coopdx`:
- Each connected player has a `level_code` (e.g., `CAMA` for the Whispering Rock campgrounds, `MMI1` for Milkman Conspiracy, `BVES` for Black Velvetopia).
- Players do **not** have to be in the same level. Remote player puppets are only spawned for peers sharing your current `level_code`.
- The lowest-indexed connected player currently in a given `level_code` is automatically elected **Area Host** for that level and simulates its doors, switches, collectibles, and enemies. When they leave, authority migrates automatically to the next player in that level.
- Campaign progression (`Saved` table flags: PSI powers, rank, brains, baggage, vaults, scavenger items, unlocked minds) is shared with everyone, so players can split up and finish different minds at the same time.
