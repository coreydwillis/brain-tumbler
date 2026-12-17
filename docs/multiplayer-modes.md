# Game Modes & Playable Characters

## Built-In Game Modes

### 1. Co-op Campaign (`coop`)
The default open-world mode. Players can explore Whispering Rock and Mental Worlds together or split up across different minds while sharing PSI powers, rank, and campaign unlocks.

### 2. Hide & Seek (`hide_and_seek`)
Inspired by `sm64coopdx/mods/hide-and-seek.lua`:
- The host starts a round with `/hidestart [level_code]` (defaults to `CASA` — Whispering Rock Campground).
- All connected players warp to the chosen arena.
- The host starts as the initial **Seeker** (`isSeeker = true`); everyone else starts as a **Hider**.
- During the hiding countdown (default 30s), Hiders scatter. Once active, any Hider who comes within tag range of a Seeker in the same level becomes a Seeker!
- **Seekers win** if all Hiders are found; **Hiders win** if the round timer expires.

### 3. Tag (`tag`)
- One player is "It" (`isSeeker = true`).
- Tagging another player transfers "It" to them with a 3-second tag-back cooldown.

---

## Playable Characters

Choose your character in the launcher before playing or switch via `/char <short>`:

| Command | Character | Mesh Path |
| :--- | :--- | :--- |
| `/char raz` | Razputin Aquato | `characters/dartnew.plb` |
| `/char lili` | Lili Zanotto | `characters/lili.plb` |
| `/char dogen` | Dogen Boole | `characters/dogen.plb` |
| `/char sasha` | Sasha Nein | `characters/sashanein.plb` |
| `/char milla` | Milla Vodello | `characters/millavodello.plb` |
| `/char ford` | Ford Cruller | `characters/fordcruller.plb` |
| `/char oleander` | Coach Oleander | `characters/coacholeander.plb` |
| `/char boyd` | Boyd Cooper | `characters/boydcooper.plb` |

> [!NOTE]
> Non-Raz NPC skeletons do not share all of Raz's bespoke acrobatic animations (such as levitation or rail grinding). Full animation retargeting / fallback mapping is tracked under Milestone 5.

## Chat Commands Reference
- `/char <name>` — Switch playable character
- `/hidestart [LEVEL]` — Start a Hide & Seek round (host only)
- `/mode <coop|hide_and_seek|tag>` — Change lobby gamemode (host only)
- `/warp <LEVEL>` — Warp all players to a level code such as `CASA`, `MMI1`, or `BVES` (host only)
