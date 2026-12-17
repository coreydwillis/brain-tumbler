# Roadmap

## What Works Today (`v0.3.0-alpha.1`)
- **Cross-Platform Core Netcode:** Fixed-width UDP binary protocol (POSIX + Winsock2), host/client handshakes, 30 Hz puppet interpolation, 1 Hz heartbeats, 5s timeout eviction, and late-join `SyncTable` snapshots.
- **Independent Levels & Area-Host Authority:** Per-level Area-Host election, seamless migration on disconnect/level change, and same-level `EntitySnapshot` routing.
- **Shared Progression:** `SavedProgression` bitmask/rank merging for PSI powers, rank, arrowheads, unlocked minds, camper brains, and scavenger hunt items.
- **Game Modes & Characters:** Host-authoritative **Co-op**, **Hide & Seek**, **Tag**, `/char`, `/hidestart`, `/warp`, `/mode`, and 8 built-in characters.
- **Easy Hosting & Joining:** Shareable `PSY-XXXX-XXXX-XXXX` Invite Codes, UDP LAN Auto-Discovery (`27778`), and a 3-tab GTK4/libadwaita Flatpak launcher (`io.github.coreydwillis.PsyCoopDX`) compatible with `nebula-gog`.
- **Crossplay Packaging:** Automated CI + Releases for Linux 32-bit (`libpsycoopdx.so` + `.flatpak`) and Windows/macOS-Wine 32-bit (`dinput8.dll`).
- **Upstream Decomp Watcher:** Automated weekly GitHub Action tracking [`DrDecki/psychonauts-decomp`](https://github.com/DrDecki/psychonauts-decomp).

## In Progress / Next Milestones
- **Win32 `Psychonauts.exe` Lua 4.0 VM Hook:** Wire Steam/GOG Windows `EScriptVM` & `lua_dostring` addresses into `Win32Adapter` (bringing Windows and macOS Wine to full in-game parity with Linux).
- **In-Game Overlay (Dear ImGui):** Live player roster (showing who is in which mind), chat box, and lobby controls rendered inside OpenGL / Direct3D 9.
- **Embedded Lua 5.4 Mod VM:** Execute third-party `mods/*.lua` scripts (like `mods/hide-and-seek/main.lua`) dynamically inside the C++ core.
- **Playable Character Rig Retargeting:** Safe animation fallback tables so non-Raz characters (Lili, Dogen, Sasha, Milla, Ford, Oleander, Boyd) animate cleanly across all movement and PSI states.
- **PsyNet Relay Server (CoopNet-style):** Optional lightweight relay for online lobby codes without Tailscale or port forwarding.
- **Phase 2 Native Decomp Adapter:** Port `EngineAdapter` directly onto `DrDecki/psychonauts-decomp` once a runnable 64-bit native build is ready (enabling native Apple Silicon macOS & 64-bit Linux).
