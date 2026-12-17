# Credits & Acknowledgements

`psycoopdx` stands on the shoulders of incredible open-source game preservation and multiplayer modding communities.

## Primary Inspirations & Upstream References

### 1. [`coop-deluxe/sm64coopdx`](https://github.com/coop-deluxe/sm64coopdx)
- **Role:** Primary architectural and UX inspiration.
- **Borrowed Concepts:**
  - Independent-level multiplayer with shared progression and area-host entity authority.
  - `gGlobalSyncTable`, `gPlayerSyncTable`, `gNetworkPlayers`, and event-hook Lua Mod API ergonomics.
  - Built-in gamemode structure (such as Hide & Seek) and Character Select framework concepts.
  - Lobby / matchmaking relay UX inspired by CoopNet.

### 2. [`DrDecki/psychonauts-decomp`](https://github.com/DrDecki/psychonauts-decomp)
- **Role:** Upstream reverse-engineering and decompilation reference for *Psychonauts* (2005, PC).
- **Contributions to `psycoopdx`:**
  - Deep insight into *Psychonauts*' modified Lua 4.0 runtime, script structure, and `Saved` / `Global` state conventions.
  - Ongoing C++ engine reverse-engineering findings tracked via `scripts/sync_decomp.py`.
  - Long-term target for Phase 2 native engine integration.
- **License Note:** `DrDecki/psychonauts-decomp` is licensed under **GPLv3** (commits prior to November 2026 were MIT). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for how we maintain clean MIT licensing in `psycoopdx`.

### 3. [`scrunguscrungus/astralathe`](https://gitlab.com/scrunguscrungus/astralathe) & The Psychonauts Modding Community (PN Hub)
- **Role:** Pioneering PC modding, debugging, DLL injection, and Lua hooking work for *Psychonauts* (2005), alongside projects like **Crochet** and **PsychoRando (Archipelago)**.

### 4. Double Fine Productions
- Original creators of *Psychonauts* (2005). All original game intellectual property, assets, characters, and scripts belong to Double Fine Productions / Xbox Game Studios.
