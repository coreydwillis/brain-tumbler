# How Brain Tumbler Works

This page explains how Brain Tumbler turns a single-player game from 2005 into an online multiplayer game. If you just want to play, the [main README](../README.md) and [Getting Started](getting-started.md) are all you need.

Each section links to a more detailed reference if you want to go deeper still.

## Contents

- [The Big Picture](#the-big-picture)
- [Getting Inside the Game](#getting-inside-the-game)
- [Talking to the Game's Lua Scripts](#talking-to-the-games-lua-scripts)
- [Keeping Everyone in Sync](#keeping-everyone-in-sync)
- [Networking](#networking)
- [Playable Characters](#playable-characters)
- [Game Modes and the Mod API](#game-modes-and-the-mod-api)
- [The In-Game Overlay](#the-in-game-overlay)
- [Starters and Packaging](#starters-and-packaging)
- [Working with the Launcher and Nebula](#working-with-the-launcher-and-nebula)
- [The Long-Term Plan: Native Decomp Support](#the-long-term-plan-native-decomp-support)
- [Source Code Map](#source-code-map)

---

## The Big Picture

*Psychonauts* was never built for multiplayer, and its source code is not public. Brain Tumbler works by **loading a small library into the retail game process** at startup. Once inside, it:

1. Hooks the game's once-per-frame render call so it gets a chance to run every frame.
2. Finds the game's built-in **Lua 4.0** scripting engine and uses it to read Raz's position, spawn "puppet" entities for other players, play animations, and read or write save progress.
3. Sends and receives that state over **UDP** to the other players.
4. Draws its own HUD (chat, radar, roster) on top of the game.

The multiplayer design is modeled directly on [sm64coopdx](https://github.com/coop-deluxe/sm64coopdx): independent levels, a per-level "Area Host", shared sync tables, and Lua mods.

```mermaid
flowchart LR
    L["Starter"] -->|"starts game with mod loaded"| G["Psychonauts process"]
    subgraph G["Psychonauts process"]
        H["Frame hook"] --> A["Engine adapter"]
        A <--> VM["Game's Lua 4.0 VM"]
        A <--> S["Sync engine"]
        S <--> N["UDP networking"]
        S <--> M["Lua 5.4 mods"]
        S --> UI["HUD overlay"]
    end
    N <-->|"LAN, direct, or relay"| P["Other players"]
```

## Getting Inside the Game

Each platform needs a different trick to load Brain Tumbler into the game. No game files are modified on disk.

| Platform | Game binary | How Brain Tumbler loads | Per-frame hook |
| :--- | :--- | :--- | :--- |
| **Linux** | GOG or Steam 32-bit x86 ELF | `LD_PRELOAD` of the Brain Tumbler shared library | Intercepts `SDL_GL_SwapBuffers`, plus a thread that keeps the network going when the game stops drawing |
| **macOS** | GOG native 64-bit `Psychonauts.app` (runs under Rosetta 2 on Apple Silicon) | `DYLD_INSERT_LIBRARIES` with `libbraintumbler.dylib` | Swizzles `-[NSOpenGLContext flushBuffer]` plus a `CFRunLoopTimer` |
| **Windows** | Steam or GOG 32-bit `Psychonauts.exe` | Drop-in `dinput8.dll` proxy placed next to the game | Hooks Direct3D 9 `Present` |
| **Wine / Proton / CrossOver** | Windows build | Same `dinput8.dll`, with the `dinput8=n,b` DLL override | Same as Windows |

On Windows, game builds differ between Steam and GOG and Windows randomizes memory addresses (ASLR). Brain Tumbler uses a multi-strategy PE auto-detector (`detect_win32_offsets_in_image()`) that combines known Steam offsets with signature and string-reference scanning to find the functions it needs. Advanced users can override offsets in the `[win32_offsets]` section of `brain-tumbler.ini`.

Full details, including verified addresses: [Game Internals: Cross-Platform Binary Hook Map](game-internals.md#4-cross-platform-binary-hook-map).

## Talking to the Game's Lua Scripts

*Psychonauts* runs most of its gameplay logic in a customized **Lua 4.0** interpreter. Brain Tumbler locates that interpreter (`EScriptVM::m_spScriptVM`) and calls the game's own script functions, such as:

- `SpawnScript` / `KillScript` to create and remove other players' puppets.
- `LoadMesh` / `LoadAnim` to give those puppets the right model and animation.
- `SetPhysics` and `SetEntityCollideIgnoreEntity` so puppets float where the network says, without bumping into you.
- The game's `Saved` tables to read and write campaign progress.

A few quirks matter here. The game's Lua is version 4.0 with `float` numbers and different type constants from modern Lua, and a model can only be loaded if it is packed into the current level's `.ppf` packfile. See [Game Internals](game-internals.md) for the verified function signatures, packfile rules, and the crash-avoidance tricks Brain Tumbler uses.

## Keeping Everyone in Sync

### Independent levels

Every player has a current **level code** (for example `CAMA` for the Whispering Rock campgrounds, `MMI1` for the Milkman Conspiracy, `BVES` for Black Velvetopia). You only see puppets for players in the same level as you. Puppets are created when someone enters your level and removed when they leave.

- Player positions and animations are sent at **30 Hz** and smoothly interpolated.
- NPC and enemy movement in a shared level is sent at **10 Hz**.

### Area Host

For each occupied level, the lowest-numbered connected player in that level becomes its **Area Host**. The Area Host is the "source of truth" for collectibles, breakable props, doors, switches, and NPCs and enemies in that level. Their `EntitySnapshot` updates go only to players in the same level to save bandwidth. If the Area Host leaves, authority moves to the next player automatically.

The Area Host's game also shares out the attention of enemies and bosses, so they go for every player and not only for Raz. Campers and other story characters are left out of that: they keep their own paths and targets.

### Places after a scene

Each player's own game plays the scenes, and at the end it puts Raz on the same spot for everyone. So does a level when it loads. Players then find their own places without sending anything: every game goes through the same list of places beside that spot, in the same order, and keeps those that are safe. The first guest takes the first, the second guest the second, and so on. The host stays on the spot.

A place is safe when the floor leads there without a gap or a step, it isn't at an edge, no wall or object is between, and it isn't on something that can move. Scripts can't ask the game what is water, so a level floor that's lower than the spot is left out too. Scripts can't list the places that start something in the story either. The nearest places are to the sides, and none are behind the spot, where the exit of a level often is.

### Shared progression

Even when players are in different minds, progression is merged across the whole lobby through `SavedProgression` deltas. This includes:

- PSI powers and PSI rank, which only go up
- Arrowheads, PSI cards, PSI cores and cobwebs, as [one purse](networking.md#the-shared-purse) that anyone can spend from
- Figments and other collectibles
- Unlocked minds, Camper Brains, Scavenger Hunt items, baggage, and vaults
- Quest objectives and shared inventory items

### Sync tables and late joiners

Like sm64coopdx, Brain Tumbler provides `gGlobalSyncTable` (lobby-wide state) and `gPlayerSyncTable[i]` (per-player state). Changes replicate automatically with revision-based conflict resolution. Players who join late receive a full snapshot of both tables during the handshake. A 1 Hz keep-alive heartbeat detects dropped players, who are removed after 5 seconds.

More: [Multiplayer Architecture](multiplayer.md) and [Technical Architecture](architecture.md).

## Networking

Brain Tumbler uses a custom fixed-width, little-endian **UDP** protocol that works the same on Linux, macOS, and Windows, which is what makes crossplay possible.

| Port | Purpose |
| :--- | :--- |
| UDP `27777` | Game traffic between players |
| UDP `27778` | LAN discovery broadcasts (how lobbies show up on the same Wi-Fi) |
| UDP `27779` | PsyNet server: room list and relay |
| UDP `3478` | STUN, which tells a player their public address for direct online play |

### Ways to connect

- **LAN:** the host broadcasts its lobby on `27778`, and the Join tab lists it automatically.
- **Invite codes:** a `PSY-XXXX-XXXX-XXXX` code encodes the host's address and port. This works over LAN, Tailscale, ZeroTier, or a forwarded port.
- **PsyNet:** a small server that anyone can [host](https://github.com/coreydwillis/psynet-server). Brain Tumbler uses a community one by default. It provides room codes (like `CAMP-482`), one-string invites (`CAMP-482@relay.example.com:27779` or `braintumbler://` links), and a public server browser.

### Direct or relayed

An online game starts on the encrypted relay, so it works at once. It stays there while **Keep My IP Private** is on, which is the default. With it off, the players' games look for a direct path using ICE (libjuice). If they find one, traffic moves to it. If it stops working, traffic returns to the relay.

### Security

- All game traffic is encrypted between players: online, on a LAN and by IP address. The relay can't read it, and neither can others on the network.
- In LAN and direct IP games, `/invite` shows the host's code (`ABCD-EFGH-JKMN-PQRS`), and players see it when they join. If the two are the same, nobody is in between. Someone who joins with `address#CODE` or the right password has that checked for them.
- Lobby passwords are **SHA-256 hashed with a salt**. No plaintext password is sent over UDP or stored in `brain-tumbler.ini`, and what is sent is different for each join.
- The server limits requests and repeated password attempts.
- The [name filter](../moderation/blocked-names.txt) checks player and server names locally.

More: [Game Networking](networking.md), [Host a PsyNet 2 Server](psynet-2.md) and [Online Matchmaking Design](online-matchmaking-design.md).

## Playable Characters

All 100 characters are built from **your own installed copy of the game**. The first time you play, Brain Tumbler reads the character models, animations, and voice lines out of your game's packfiles and caches what it needs locally ([where portraits go](game-files.md#character-portraits)). Nothing copyrighted is stored in this repository or in the release downloads.

Because Raz's player entity crashes if you give it another character's skeleton, Brain Tumbler uses a different approach. It spawns a physics-disabled visual avatar with the chosen character's model, hides Raz's mesh, and drives the avatar's animations from Raz's movement. Animations are native where available and retargeted otherwise. If a character's model isn't available in the current level, it falls back to a tinted Raz model.

More: [Game Modes & Characters](multiplayer-modes.md#all-100-playable-characters-available-in-every-level) and [Game Internals: Packfile Mesh & Skeleton Rules](game-internals.md#2-packfile-mesh--skeleton-rules-playable-characters).

## Game Modes and the Mod API

### Built-in modes

There are 15 modes: Co-op Campaign, Free-Roam Hangout, Psychic Battle Royale, Hide & Seek, Figment Hunt, King of the Mind, Mental Race, Boss Rush Gauntlet, Psychic Crown, Floor Is Lava, Psychic Freeze Tag, Psychic Hot Potato, Capture the Brain, Scavenger Hunt, and Web Busters. In Hot Potato, a red aura and `[BOMB]` nameplate identify the holder. The host can switch modes live (`F11`, `/randommode`, or `/playlist`). Each mode and role gets an automatic 3-slot PSI power loadout (`/loadout`).

Extras include Psychic Merit Badges (`/merits`, `/title`), ready-checks (`/readycheck`), Chaos Mutators (`/chaos`), map and mode voting (`/vote`), 1v1 duels (`/duel`), gravity, speed, and size modifiers, a one-hit KO mode (`/onehit`), countdowns, an MVP leaderboard, spectating, photo mode, and droppable world portals (`/townportal`, `/cu`).

Full reference: [Game Modes & Characters](multiplayer-modes.md), including the complete chat command list.

### Lua 5.4 mods

Brain Tumbler embeds its own **Lua 5.4** runtime, kept separate from the game's Lua 4.0 so the two never collide. Community scripts in `mods/*.lua` get an sm64coopdx-style API (`gGlobalSyncTable`, `gPlayerSyncTable`, `gNetworkPlayers`, `hook_event`, `hook_chat_command`). Mods run in a strict sandbox with an instruction budget, so a runaway script can't freeze the game. `/mods` lists loaded mods and `/reloadmods` hot-reloads them.

Full reference: [Lua 5.4 Modding API](modding-api.md).

## The In-Game Overlay

The HUD (chat, quick menu, radar, roster, pings, and alerts) is drawn by Brain Tumbler itself:

- **Linux and macOS:** an OpenGL 2.1 overlay drawn inside the frame hook.
- **Windows:** a double-buffered, layered Win32 GDI overlay window.

With **Show Framerate** on in the launcher, the framerate is in the top left corner, in front of the status. Photo mode hides it.

The radar rotates with your camera and shows teammates and objectives. Other players are icons without names, and the line under it gives the distance to the nearest one. Ping in the `F9` roster (`Tab` stays bound to the native Stats screen) is real UDP round-trip time. The starting values of settings such as `show_radar` and `compact_hud` come from `brain-tumbler.ini`, and changes made in the menu are kept in [`in-game-menu.ini`](in-game-menu.md#saved-choices). Both overlays lay the HUD out for a 1280x720 screen and draw it scaled to the real one (the OpenGL one through its projection, the Windows one through a GDI world transform), times the **UI Scale** setting ([In-Game Menu](in-game-menu.md#ui-size)). The size comes from `src/ui/ui_scale.h`. While chat, a menu or the emote wheel is open, your character stays still.

## Starters and Packaging

[Brain Tumbler](../brain-tumbler/README.md) includes a small starter for multiplayer on each system. It finds your game, writes `brain-tumbler.ini`, and starts the game on its [multiplayer menu](in-game-menu.md) with the mod loaded.

| Platform | Starter | Package |
| :--- | :--- | :--- |
| Linux | Python, with GTK 4 for messages and the folder picker | In `share/brain-tumbler-multiplayer` in Brain Tumbler's Flatpak, using `org.freedesktop.Platform.Compat.i386` and `GL32` for the 32-bit game, and in its `.deb` and Arch packages. Also a plain `.tar.gz` with `launch_linux_gog.sh`. |
| macOS | Swift | `Contents/Helpers/BrainTumblerMultiplayer.app` in the Brain Tumbler app (ad hoc signed, not notarized). Also a CLI `.tar.gz` with `launch_macos_gog.sh`. |
| Windows | C# | The `multiplayer` folder in the Brain Tumbler install: the starter, `dinput8.dll`, `brain_tumbler_relay.exe`, and sample mods. |

**Game detection on Linux** checks native GOG installs, `~/.local/share/Steam`, Flatpak Steam, and extra Steam library folders listed in `libraryfolders.vdf` (including SD cards). Proton installs work with the launch option `WINEDLLOVERRIDES="dinput8=n,b" %command%`. **On Windows**, Steam is found through the registry and `libraryfolders.vdf`.

The Linux Flatpak runs sandboxed without `org.freedesktop.Flatpak` access. Brain Tumbler's own updates include multiplayer.

The [In-Game Menu](in-game-menu.md) guide covers the settings, and [`brain-tumbler.ini.example`](../brain-tumbler.ini.example) shows the settings file. Platform-specific notes are in the [macOS Guide](macos-guide.md).

## Working with the Launcher and Nebula

- **[The launcher](../brain-tumbler/README.md):** multiplayer reads the launcher's display, compatibility, and control fixes, so you only configure them once. The launcher also starts multiplayer: it passes the game folder with `--game-dir`, or opens `braintumbler://menu` from its Flatpak, which can open links but not start other apps.
- **[Nebula](https://github.com/coreydwillis/nebula-gog):** Nebula can install Brain Tumbler as a companion app for *Psychonauts*. See [Nebula GOG Integration](nebula-integration.md).

## The Long-Term Plan: Native Decomp Support

Brain Tumbler uses a **two-phase architecture**:

- **Phase 1 (today):** inject into the retail game, as described above.
- **Recomp (today, as a preview):** the recompiled game loads multiplayer itself, with no injection. It's the Windows game translated for 64-bit Linux and Macs, so the Windows addresses and scripts still fit.
- **Phase 2 (future):** run inside a game built from decompiled source. Both come from [our fork](https://github.com/coreydwillis/psychonauts-decomp) of [psychonauts-decomp](https://github.com/DrDecki/psychonauts-decomp).

All game-specific calls go through an **engine adapter** layer (`src/adapter/`), so the sync, networking, and mod code don't care which phase they're running on. A header-only `DecompEngineAdapter` with its own tests is already in place for Phase 2. See [Technical Architecture](architecture.md) and the [Roadmap](roadmap.md).

## Source Code Map

| Directory | What's in it |
| :--- | :--- |
| `src/adapter/` | Engine adapter: retail game hooks and the Lua 4.0 bridge (Phase 1), the Recomp library, and the decomp adapter (Phase 2) |
| `src/sync/` | Player state, network players, shared progression, and sync tables |
| `src/net/` | UDP transport and packet serialization |
| `src/core/` | Session management, level presence, and Area Host election |
| `src/mods/` | Sandboxed Lua 5.4 mod runtime |
| `src/ui/` | HUD overlay, chat, and quick menu |
| `launcher/` | Linux starter and `brain-tumbler-server` |
| `platforms/` | macOS and Windows starters |
| `deploy/` | Default PsyNet 2 server address. The server is in [psynet-server](https://github.com/coreydwillis/psynet-server) |
| `scripts/` | Launch scripts, repository checks, and [`game_files.py`](game-files.md) for reading an installed game |
| `mods/` | Bundled sample Lua mods |
| `tests/` | Unit and regression tests (run with CTest) |

Ready to change something? See [Working on Brain Tumbler Without the Game](developer-guide.md). To build it, see the [Development Guide](development.md).
