# Roadmap & Cross-Platform Multiplayer Status

## Shipped (`v0.9.25`)
- **Cross-Platform Core Netcode & Security:** Fixed-width little-endian UDP binary protocol (POSIX + Winsock2), 30 Hz puppet interpolation, real UDP RTT ping (`ms`), SHA-256 salted lobby passwords with brute-force rate limiting, clean Host-quit handling (`PeerDisconnect(0)` + 8s crash reconnect fallback), and automated adversarial security tests (`test_security`, `test_launcher_security.py`).
- **All 11 Playable Characters in Every Level:** Clean-room runtime extraction from the user's own local packfiles (`WorkResource/PCLevelPackFiles` + `PsychonautsData2.pkg` / `Psychonautsdata2.pkg`) + `GameApp::GetPrefs()::bRequirePreload` clearing across Linux, macOS, and Windows, with exact skeleton-matched animations and synced melee/PSI visual FX.
- **Shared Co-op World & 4 Gamemodes:** Collectibles, breakable objects, doors/switches, objectives, shared inventory, 10 Hz Area-Host NPC/enemy movement sync, plus Co-op Campaign (Open-World & Story Co-op), Hide & Seek, Psychic Tag, and Figment Hunt with native Psychonauts sound cues and live `F11`/`⌥-` mode switching.
- **In-Game HUD, Teammate Radar, Pings & Emotes:** OpenGL HUD + yaw-rotated bottom-right Psychic Teammate Radar (Linux & macOS), Win32 layered HUD + radar compass (Windows), `F5`/`⌥5` 3D waypoint pings, `F4`/`⌥4` quick emotes, `TAB`/`F9`/`⌥9` player roster with live RTT latency, low-HP alerts, and macOS `⌥+4`..`⌥+⌫` Option hotkeys.
- **Online Public Server Browser & External Word Filter:** MIT UDP `psycoop_relay` server (`#5` completed) supporting public/unlisted rooms, password lock indicators, and runtime external community offensive-word filtering (LDNOOBW fetched & cached locally, plus `--blocklist` on `psycoop_relay`; zero words stored in repo).
- **Native Launchers & Auto-Updaters:** Linux GTK4/libadwaita Flatpak (with automatic update + close & relaunch), native macOS SwiftUI `.dmg` (with auto-relaunch updater), and Windows PowerShell GUI launcher.

---

## Remaining Open Milestones
1. **[#1](https://github.com/coreydwillis/psycoopdx/issues/1) - Windows Real-Hardware Verification:** Live two-machine verification of `dinput8.dll` + D3D9 Present hook + `bRequirePreload` scanner on Windows Steam & GOG `Psychonauts.exe`.
2. **[#2](https://github.com/coreydwillis/psycoopdx/issues/2) - Interactive In-Game Chat Box & Dear ImGui Menu:** Add free-text typing for `/char`, `/warp`, and chat messages directly inside the game overlay plus an interactive Dear ImGui settings menu.
3. **[#3](https://github.com/coreydwillis/psycoopdx/issues/3) - Embedded Lua 5.4 Mod API:** Run `sm64coopdx`-style community `mods/*.lua` scripts dynamically inside `psycoopdx_core`.
4. **[#6](https://github.com/coreydwillis/psycoopdx/issues/6) - Phase 2 Native `DecompEngineAdapter`:** Port `EngineAdapter` onto `DrDecki/psychonauts-decomp` for native 64-bit Linux & Apple Silicon macOS without runtime injection.
5. **[#9](https://github.com/coreydwillis/psycoopdx/issues/9) - Flatpak Sandbox Hardening:** Investigate replacing `org.freedesktop.Flatpak` (`flatpak-spawn --host`) once host-launched game/update portals allow it cleanly.
