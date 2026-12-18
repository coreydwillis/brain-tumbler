# Game Modes & Playable Characters

## Built-In Game Modes

Switch modes before launch or live in-game as Host with **`F11`** (Linux/Windows) / **`⌥-`** (macOS), and start/restart competitive rounds with **`F10`** / **`⌥0`**:

### 1. Co-op Campaign (`coop`)
Explore Whispering Rock and Mental Worlds together or independently while sharing PSI powers, PSI rank, arrowheads, collectibles, broken objects, quest goals, doors/switches, shared inventory items, and 10 Hz Area-Host NPC/enemy sync. Choose **Open-World** (cutscenes skipped) or **Story Co-op** (keep all cutscenes).

### 2. Hide & Seek (`hide_and_seek`)
- Host starts a round (`F10` / `⌥0` or `/hidestart [LEVEL]`) and warps everyone to the arena.
- The initial **Seeker** is frozen during the hiding countdown while **Hiders** scatter.
- The bottom-right **Psychic Radar** automatically hides opposing teams during active Hide & Seek so Seekers cannot cheat!
- Seekers earn **+100 pts** per tag (plus **+150** win bonus); surviving Hiders earn **+250 pts**.

### 3. Psychic Tag (`tag`)
- Hot-potato tag match with a 3-second tag-back shield and glowing red seeker aura.
- Safe players earn **+10 pts every 2s**; tagging another player awards **+25 pts** and transfers "It".

### 4. Figment Hunt (`figment_hunt`)
- Collectible point race (first to 200 pts or highest score when timer ends): **Figments +10**, **First Find +15**, **PSI Cards / Vaults / Baggage +25**.

---

## All 11 Playable Characters (Available in Every Level)

On first launch, `psycoopdx` extracts the 10 non-Raz character `.plb` meshes, `.dds` textures, and native skeleton-matched `.jan` animations directly from your own installed *Psychonauts* packfiles into `WorkResource/` (no copyrighted assets are distributed with `psycoopdx`). Every character works with full models, textures, native animations, and synced melee/PSI visual FX across all 50 levels on Linux, macOS, and Windows.

Cycle characters live in-game with **`F6`** (Linux/Windows) / **`⌥6`** (macOS), or via `/char <name>`:

| Command | Character | Mesh Path |
| :--- | :--- | :--- |
| `/char raz` | Razputin Aquato | `characters/dartnew.plb` |
| `/char lili` | Lili Zanotto | `characters/lili.plb` |
| `/char dogen` | Dogen Boole | `characters/dogen.plb` |
| `/char sasha` | Sasha Nein | `characters/sasha.plb` |
| `/char milla` | Milla Vodello | `characters/milla.plb` |
| `/char ford` | Ford Cruller | `characters/janitor.plb` |
| `/char oleander` | Coach Oleander | `characters/coach.plb` |
| `/char boyd` | Boyd Cooper | `characters/boyd.plb` |
| `/char straitjacket` | Straitjacket Raz | `characters/dart_straightjacket.plb` |
| `/char bobby` | Bobby Zilch | `characters/bobbyziltch.plb` |
| `/char censor` | Censor | `characters/censorlevel1.plb` |

## Synced Animations & Visual FX
- **Melee Combos & Palm Bomb:** Giant psychic punching arm (`raz_meleearmrt_2.plb`) across 3-hit combos, uppercuts, slams, and Palm Bomb.
- **Thought Bubble:** Double-jump burst, Levitation rolling ball, Balloon float/glide, and PSI Shield sphere (`thoughtbubble.plb`).
- **PSI Powers:** PSI Blast beam (`psirail.plb`) + golden cast flash, Invisibility transparency fade, Pyrokinesis fiery aura, Confusion violet aura, Telekinesis cyan-green aura, and Clairvoyance indigo aura.
- **Psychic Waypoint Pings (`F5` / `⌥5`) & Quick Emotes (`F4` / `⌥4`):** 8-second glowing 3D Thought Bubble beacon + floating label + radar marker, and quick co-op callouts with cyan sparkle aura.

## Chat Commands Reference
- `/char <name>` — Switch playable character
- `/mode <coop|hide_and_seek|tag|figment_hunt>` — Change lobby gamemode (Host)
- `/hidestart [LEVEL]` / `/tagstart [LEVEL]` / `/huntstart [LEVEL]` — Start competitive rounds (Host)
- `/scores` / `/resetscores` — Display or reset scoreboard
- `/warp <LEVEL>` — Warp all players to a level code (`CAMA`, `CAGP`, `CAKC`, `CASA`, `MMI1`, `BVES`, `NIMP`, `MIFL`, etc.) (Host)
- `/cutscenes <on|off>` — Toggle Story Co-op vs Open-World cutscene skipping (Host)
