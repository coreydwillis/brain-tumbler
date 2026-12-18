# Roadmap & Cross-Platform Multiplayer Plan

## Current Baseline (`v0.8.7`)
- **Cross-Platform Core Netcode:** Fixed-width little-endian UDP binary protocol (POSIX + Winsock2), host/client handshakes, 30 Hz puppet interpolation, 1 Hz heartbeats, 20s level-load timeout, and late-join `SyncTable` snapshots.
- **LAN Auto-Discovery & Invite Codes:** `PSYCOOP1` UDP `27778` broadcasts across all active IPv4 subnets + `255.255.255.255`, plus `PSY-XXXX-XXXX-XXXX` invite codes.
- **Verified Linux Host & Client Loop:** Native 32-bit `libpsycoopdx.so` (`LD_PRELOAD`), `gamescope` resolution-matched launch, Lua 4.0 type-constant fixes (`LUA_TNUMBER=2`, `LUA_TSTRING=3`), `saved.ST.lastSubLevel` detection, and verified `STMU` → `CASA` direct world entry + two-copy Linux Host/Client handshake.
- **Native macOS Launcher & Dylib:** Universal SwiftUI `psycoopdx.app` + `.dmg`, APFS-cloned & ad-hoc-signed `Psychonauts.app` injection, `CGLFlushDrawable` main-thread interposition, and one-click **Open Logs** diagnostics.
- **Windows `dinput8.dll` Proxy:** Drop-in proxy with `Win32PatternScanner` (`src/adapter/win32_scanner.h`) and Lua 4.0 bridge.

---

## Phased Plan for Full Cross-Platform *Psychonauts* Multiplayer

### Milestone 1: Cross-Platform World Entry & Diagnostics Parity
1. **[#10](https://github.com/coreydwillis/psycoopdx/issues/10) — macOS Host/Client `STMU` → `CASA` Warp:** Inspect `v0.8.7` logs (`psycoopdx-launcher.log`, `psycoopdx.log`, `psycoopdx-game.log`), confirm `EScriptVM` / Lua 4.0 resolution and main-thread ticking on macOS, and achieve full Linux ↔ macOS warp parity.
2. **[#1](https://github.com/coreydwillis/psycoopdx/issues/1) — Windows `Psychonauts.exe` Main-Thread Hook & Signatures:** Verify Steam/GOG `Psychonauts.exe` byte signatures and hook D3D9 `Present` / game main thread for safe Lua 4.0 execution.
3. **[#7](https://github.com/coreydwillis/psycoopdx/issues/7) & [#2](https://github.com/coreydwillis/psycoopdx/issues/2) — 2D Screen-Space HUD & In-Game Overlay:** Render join/leave/connection status on both `STMU` and gameplay levels (`EFont::DisplayText2` or Dear ImGui OpenGL/D3D9 overlay with player roster and chat).

### Milestone 2: Live In-World Players (Puppets, Animations, & Nametags)
4. **[#11](https://github.com/coreydwillis/psycoopdx/issues/11) — Live Puppet Physics & Rendering in `CASA`:** Verify `GenericMover` / custom puppet entity spawning across two live clients, disable gravity/AI collision so puppets track `SetPosition`/`SetOrientation` smoothly, and validate all 8 character meshes.
5. **[#8](https://github.com/coreydwillis/psycoopdx/issues/8) & [#4](https://github.com/coreydwillis/psycoopdx/issues/4) — Remote Animations, Nametags & Rig Retargeting:** Apply `PlayerState::anim_name` and floating `DrawText` nametags to each puppet, with fallback animation tables for non-Raz characters.

### Milestone 3: Shared Co-op Progression & World State
6. **[#12](https://github.com/coreydwillis/psycoopdx/issues/12) — Live Lua `saved` Table Sync:** Poll `saved` and `Global.player.stats` deltas (PSI rank, unlocked PSI powers, arrowheads, brains, cobwebs, doors) and apply incoming `SavedDelta` / `EntitySnapshot` updates idempotently.
7. **[#3](https://github.com/coreydwillis/psycoopdx/issues/3) — Embedded Lua 5.4 Mod API:** Run `mods/*.lua` (`hide-and-seek`, `tag`, `character-select`) dynamically inside `psycoopdx_core` with cross-platform event hooks.

### Milestone 4: Internet Matchmaking & `nebula-gog` Integration
8. **[#5](https://github.com/coreydwillis/psycoopdx/issues/5) — `psycoop-relay` & `nebula-gog` Friend Invites:** Implement the MIT UDP rendezvous/NAT hole-punching server and `psycoopdx://join/<room_code>` URI bridge described in [online-matchmaking-design.md](online-matchmaking-design.md).

### Milestone 5: Native 64-Bit Decomp & Sandbox Cleanups
9. **[#6](https://github.com/coreydwillis/psycoopdx/issues/6) & [#9](https://github.com/coreydwillis/psycoopdx/issues/9) — Phase 2 `DecompEngineAdapter`:** Port `EngineAdapter` onto `DrDecki/psychonauts-decomp` for native 64-bit Linux & Apple Silicon macOS without injection, and remove `org.freedesktop.Flatpak` (`Arbitrary Permissions`) from the Flatpak manifest.
