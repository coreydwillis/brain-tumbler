# psycoopdx

**Online Cooperative & Multiplayer Mod for *Psychonauts* (2005, PC)** — inspired by [`sm64coopdx`](https://github.com/coop-deluxe/sm64coopdx) and informed by [`DrDecki/psychonauts-decomp`](https://github.com/DrDecki/psychonauts-decomp).

> [!WARNING]
> **Disclaimer — No Game Files Included**
>
> This repository contains **no copyrighted game assets, binaries, scripts, audio, meshes, or package files** from *Psychonauts*. You **must** own a legitimate PC copy of *Psychonauts* (e.g., Steam or GOG) to use this mod.
>
> *Psychonauts* and all related characters, names, and assets are the property of **Double Fine Productions / Xbox Game Studios**. This is an unofficial, fan-made, non-commercial open-source project and is not affiliated with or endorsed by Double Fine Productions or Microsoft.

---

## Vision & Planned Features

Modeled after the experience of **sm64coopdx**:

- **Open, Independent Level Exploration:** Players do not have to stay in the same level—one player can explore Whispering Rock while others dive into different Mental Worlds simultaneously.
- **Shared or Independent Progression:** Synchronize PSI powers, ranks, brains, baggage, vaults, cobwebs, figments, scavenger hunt items, and unlocked minds across the lobby.
- **Real-Time Co-op Presence:** See and interact with other players in real time whenever you share a level or mental world, with area-host entity and enemy synchronization.
- **Moddable Gamemodes (Lua API):** Built-in `sm64coopdx`-style Lua modding API (`gGlobalSyncTable`, `gPlayerSyncTable`, `gNetworkPlayers`, `hook_event`, `hook_chat_command`) enabling gamemodes like **Hide & Seek**, **Tag**, and **PSI Arena**.
- **Playable Characters:** Play as Raz and other iconic *Psychonauts* characters (Lili, Dogen, Sasha, Milla, Ford, Coach Oleander, and custom community packs) via a built-in Character Select system.

---

## Cross-Platform Support & Crossplay

Because `psycoopdx_core` uses a platform-independent wire protocol, **Windows, Linux, and macOS players can all play together in the same lobby**:

| Platform / Edition | Phase 1 Support (Today) | Phase 2 Support (Native Decomp) |
| :--- | :--- | :--- |
| **Linux Native (GOG / Steam 32-bit ELF)** | **Native `LD_PRELOAD` (`libpsycoopdx.so`)** — the official Linux binary is unstripped, exposing full C++/Lua symbols and SDL 1.2 / OpenGL hooks. | Native 64-bit Linux binary |
| **Windows (Steam / GOG 32-bit `Psychonauts.exe`)** | **Native DLL (`psycoopdx.dll`)** — standalone proxy DLL or Astralathe plugin. | Native 64-bit Windows binary |
| **Linux / Steam Deck via Proton / Wine** | Works with Windows `psycoopdx.dll`. | Native 64-bit Linux binary |
| **macOS (GOG / Steam)** | The original GOG macOS port is 32-bit Intel (cannot run natively on macOS 10.15+ / Apple Silicon). Play via **CrossOver / Whisky / Wine** using the Windows version + `psycoopdx.dll`. | Native 64-bit Apple Silicon & Intel macOS binary |

---

## Architecture: Two-Phase Strategy

1. **Phase 1 (Playable Now — Runtime DLL + Lua Bridge):**
   A C++20 networking, synchronization, and Lua modding core that attaches to the PC release of `Psychonauts.exe` (32-bit x86) behind a clean `EngineAdapter` interface.
2. **Phase 2 (Future — Native Decomp Target):**
   As [`DrDecki/psychonauts-decomp`](https://github.com/DrDecki/psychonauts-decomp) approaches a runnable native build, the same `psycoopdx` core ports onto the native decompiled engine by implementing a new `EngineAdapter`.

See [docs/architecture.md](docs/architecture.md) for the full technical design and roadmap.

---

## Upstream Decomp Tracking

`psycoopdx` includes an automated workflow (`.github/workflows/watch-decomp.yml` + `scripts/sync_decomp.py`) that periodically checks [`DrDecki/psychonauts-decomp`](https://github.com/DrDecki/psychonauts-decomp) for newly matched engine structs, functions, and Lua VM findings, opening a reviewable pull request with a categorized summary.

Run it locally anytime:
```bash
python3 scripts/sync_decomp.py --check
```

---

## Building (Early Development)

### Prerequisites
- CMake 3.20+
- C++20 compiler (MSVC 2022 Win32/x86 recommended for Phase 1 `Psychonauts.exe` DLL target; GCC/Clang supported for core library & tests)
- Python 3.10+ (for upstream sync & tooling scripts)

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

---

## Licensing & Credits

- `psycoopdx` original source code is licensed under the **MIT License** (see [LICENSE](LICENSE)).
- See [CREDITS.md](CREDITS.md) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for full attribution and license compatibility notes regarding `sm64coopdx`, `psychonauts-decomp`, and `Astralathe`.
