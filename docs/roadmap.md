# Roadmap

## What Works Today (`v0.5.0-alpha.1`)
- **Cross-Platform Core Netcode:** Fixed-width UDP binary protocol (POSIX + Winsock2), host/client handshakes, 30 Hz puppet interpolation, 1 Hz heartbeats, 5s timeout eviction, and late-join `SyncTable` snapshots.
- **Independent Levels & Area-Host Authority:** Per-level Area-Host election, seamless migration on disconnect/level change, and same-level `EntitySnapshot` routing.
- **Shared Progression:** `SavedProgression` bitmask/rank merging for PSI powers, rank, arrowheads, unlocked minds, camper brains, and scavenger hunt items.
- **Game Modes & Characters:** Host-authoritative **Co-op**, **Hide & Seek**, **Tag**, `/char`, `/hidestart`, `/warp`, `/mode`, and 8 built-in characters (`LoadNewPlayerMesh` / `LoadMesh`).
- **Native macOS Support (No Wine Required):** Universal SwiftUI `psycoopdx.app` + drag-to-Applications `PsyCoopDX_<version>_macOS.dmg` with `AppIcon.icns`, native `.app`/`.pkg` picker, inside-out `codesign --verify --deep --strict`, and `x86_64` `libpsycoopdx.dylib` (`DYLD_INSERT_LIBRARIES` + `CGLFlushDrawable` interposition) targeting GOG's 2021+ 64-bit `Psychonauts.app`.
- **Native Linux & Nebula GOG Integration:** 32-bit `libpsycoopdx.so` wired to unstripped GOG Linux `EScriptVM` / Lua 4.0 symbols, plus a 3-tab GTK4/libadwaita Flatpak (`io.github.coreydwillis.PsyCoopDX`) registered in [`coreydwillis/nebula-gog`](https://github.com/coreydwillis/nebula-gog) with per-OS release asset resolution (`.flatpak`, `.dmg`, `.zip`).
- **Windows `dinput8.dll` Proxy & Lua 4.0 Bridge:** Drop-in `dinput8.dll` proxy with masked byte-pattern scanner (`src/adapter/win32_scanner.h`), `[win32_offsets]` config support, and full Lua 4.0 VM parity.
- **Easy Hosting & Joining:** Shareable `PSY-XXXX-XXXX-XXXX` Invite Codes, UDP LAN Auto-Discovery (`27778`), and automated 3-OS CI running 6 CTest suites + Swift `LauncherCoreTests`.
- **Upstream Decomp Watcher:** Automated weekly GitHub Action tracking [`DrDecki/psychonauts-decomp`](https://github.com/DrDecki/psychonauts-decomp).

## In Progress / Next Milestones
- **[#1](https://github.com/coreydwillis/psycoopdx/issues/1) — Automatic Windows `Psychonauts.exe` Signatures:** Populate verified default Steam & GOG Windows `Psychonauts.exe` byte signatures in `Win32Adapter` so Windows players don't need to configure `[win32_offsets]` manually.
- **[#2](https://github.com/coreydwillis/psycoopdx/issues/2) — In-Game Overlay (Dear ImGui):** Live player roster (showing who is in which mind), chat box, and lobby controls rendered inside OpenGL / Direct3D 9.
- **[#3](https://github.com/coreydwillis/psycoopdx/issues/3) — Embedded Lua 5.4 Mod VM:** Execute third-party `mods/*.lua` scripts (such as `mods/hide-and-seek/main.lua`) dynamically inside `psycoopdx_core`.
- **[#4](https://github.com/coreydwillis/psycoopdx/issues/4) — Playable Character Rig Retargeting:** Safe animation fallback tables so non-Raz characters (Lili, Dogen, Sasha, Milla, Ford, Oleander, Boyd) animate cleanly across all movement and PSI states.
- **[#5](https://github.com/coreydwillis/psycoopdx/issues/5) — PsyNet Relay Server (CoopNet-style):** Optional lightweight relay for online lobby codes without Tailscale or port forwarding.
- **[#6](https://github.com/coreydwillis/psycoopdx/issues/6) — Phase 2 Native Decomp Adapter:** Port `EngineAdapter` directly onto `DrDecki/psychonauts-decomp` once a runnable 64-bit native build is ready (enabling native Apple Silicon `arm64` macOS & 64-bit Linux without injection).
