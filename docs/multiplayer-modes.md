# Game Modes & Playable Characters

## Built-In Game Modes

Switch modes before launch or live in-game as Host with **`F11`** (Linux/Windows) / **`⌥-`** (macOS), and start/restart competitive rounds with **`F10`** / **`⌥0`**:

### 1. Co-op Campaign (`coop`)
Explore Whispering Rock and Mental Worlds together or independently while sharing PSI powers, PSI rank, arrowheads, collectibles, broken objects, quest goals, doors/switches, shared inventory items, and 10 Hz Area-Host NPC/enemy sync. Choose **Open-World** (cutscenes skipped) or **Story Co-op** (keep all cutscenes).
- **Co-op Discovery Feed:** Automatically celebrates with HUD banners and native sound cues whenever a teammate reaches a new PSI Rank (`RankUpPsi`) or unlocks a new PSI Power (`Find_PSI`).
- **Psychic Rally (`F4` / `⌥4`):** Using a quick-emote near teammates (`<= 4m`) triggers a **Psychic Rally** that restores **+2 Mental Health** with a cyan sparkle aura (5-second cooldown).

### 2. Hide & Seek (`hide_and_seek`)
- Host starts a round (`F10` / `⌥0` or `/hidestart [LEVEL]`) and warps everyone to the arena.
- The initial **Seeker** is frozen during the hiding countdown while **Hiders** scatter.
- The bottom-right **Psychic Radar** automatically hides opposing teams during active Hide & Seek so Seekers cannot cheat!
- Seekers earn **+100 pts** per tag (plus **DOUBLE TAG!** / **UNSTOPPABLE!** streak banners and **+150** win bonus); surviving Hiders earn **+250 pts**.

### 3. Psychic Tag (`tag`)
- Hot-potato tag match with a 3-second tag-back shield and glowing red seeker aura.
- Safe players earn **+10 pts every 2s**; tagging another player awards **+25 pts** and transfers "It".

### 4. Figment Hunt (`figment_hunt`)
- Collectible point race (first to 200 pts or highest score when timer ends): **Figments +10**, **First Find +15**, **PSI Cards / Vaults / Baggage +25**.

### 5. King of the Mind (`king_of_the_mind` / `koth`)
- A golden 3D Thought Bubble **Psychic Beacon** spawns in the arena (tracked on the Psychic Radar) and shifts to a new zone every **30 seconds**.
- Hold the beacon solo (`<= 2.8m`) to score **+10 pts/s** (or **+5 pts/s** each while **CONTESTED!** with 2+ players inside). Lead changes trigger **NEW KING!** announcements. First to **150 pts** (or highest score after 120s) wins.

### 6. Mental Race (`mental_race` / `race`)
- A 5-checkpoint circuit generated around the arena, with each player's active checkpoint shown as a 3D Thought Bubble beacon in-world and a cyan blip on the Psychic Radar (`CP 1/5` .. `CP 5/5`).
- Clearing each checkpoint awards **+25 pts** (`PsiCard` sound); first player to finish all 5 checkpoints wins with a **+100 pt** finish bonus.

### 7. Censor Infection (`infection`)
- One rotating player starts as the **Alpha Censor** (morphs into the Censor character with a red psychic aura and `CensorScream` cue) while everyone else starts as a **Psychonaut Survivor** earning **+15 pts every 3s**.
- Touching a Survivor converts them into a Censor (**+100 pts** to the tagger, with **DOUBLE INFECT!**, **UNSTOPPABLE CENSOR!**, and **LAST SURVIVOR!** announcements).
- Survivors who outlast the 90-second timer earn **+250 pts** + Win; infecting all Survivors awards Censors **+150 pts** + Win, and everyone transforms back to their chosen character when the match ends.

---

## All 11 Playable Characters (Available in Every Level)

On first launch, `psycoopdx` extracts the 10 non-Raz character `.plb` meshes, `.dds` textures, and native skeleton-matched `.jan` animations directly from your own installed *Psychonauts* packfiles into `WorkResource/` (no copyrighted assets are distributed with `psycoopdx`). Every character works with full models, textures, native animations, authentic character-specific voice & action sound effects (lazy-loading each character's native voice bank and intercepting Raz's native jump/pain vocals on non-Raz characters), and synced melee/PSI visual FX across all 50 levels on Linux, macOS, and Windows.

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

## Interactive In-Game Chat & Quick Menu
- **Quick-Action Menu (`F2` / `⌥2`):** Navigate with `Up`/`Down` (or press `1`-`9`) and press `Enter` to switch characters, open the **Psychic Warp Portal (Jump to Any Level)** across all 48 playable Psychonauts levels, **Exit Map -> Return to Main Hub (Campgrounds)** anytime, open chat, drop a waypoint ping, trigger Psychic Rally/Emote, warp to a teammate, inspect your invite/room code, toggle **Hub Warp Portal** (Host), toggle **Unlock All PSI Powers for Everyone** (Host), toggle Story Co-op vs Open-World cutscenes (Host), cycle gamemodes (Host), start rounds (Host), summon all players (Host), or leave multiplayer cleanly.
- **Hub Psychic Warp Portal (`E` in Main Campgrounds):** When enabled (default ON in all launchers and toggleable live via `/portal on|off`), a glowing Thought Bubble portal spawns in Whispering Rock Main Grounds (`CAMA` and `CAMA_NIGHT`). Walk inside and press `E` to open the 5-category level picker for direct solo jumps (or Host party warps with `Tab`) into any of the 48 playable levels, including Mental Worlds and boss arenas that have no normal hub door.
- **In-Game Chat & Slash-Command Console (`F3` / `⌥3` or `/`):** Opens a framed bottom-left chat box and locks character movement while typing. Press `TAB` to autocomplete slash commands, character names (`/char `), modes (`/mode `), `/portal on|off`, and `/allpowers on|off`, use `Up`/`Down` to recall recent messages, `Enter` to send, and `Esc` (or `F3`/`⌥3`) to close.

## Chat Commands Reference
- `/char <name>` - Switch playable character (type `/char` alone to list all 11 short names)
- `/goto <world>` - Travel independently to any of the 48 playable levels using friendly names (`camp`, `cabins`, `beach`, `lodge`, `sasha`, `tumbler`, `milla`, `lungfish`, `milkman`, `theater`, `waterloo`, `velvetopia`, `asylum`, `loboto`, `meat`, etc.) or codes (`SACU`, `MMI1`, `CAMA_NIGHT`, etc.); blocked during active competitive rounds
- `/hub` (alias `/camp`) - Always exit the current map and return straight to the Whispering Rock Main Grounds hub (`CAMA`)
- `/portal [on|off]` - Toggle the 3D Hub Psychic Warp Portal in Main Campgrounds (Host)
- `/worlds` - Show quick overview of all 48 playable Psychonauts worlds and aliases
- `/unstuck` - Safely reposition upward (or beside a nearby Co-op teammate) if stuck in geometry (10s cooldown; also in `F2`/`⌥2` Quick Menu)
- `/tp [player]` - Teleport or warp to a specific teammate (automatically disabled during active Hide & Seek, Tag, and Censor Infection rounds)
- `/w <player> <message>` (aliases `/whisper`, `/msg`) - Send a private whisper to one connected player
- `/ready` - Toggle Ready status (`[RDY]` in roster and waiting HUD; notifies Host when all players are ready)
- `/players` (alias `/who`) - Print connected players with slot, character, world, ping, and role flags
- `/mode <coop|hide_and_seek|tag|figment_hunt|koth|race|infection>` - Change lobby gamemode (Host; broadcasts a synced objective briefing and chime to all players)
- `/stopround` - Cancel an active competitive round cleanly back to Waiting without switching modes (Host; also in Quick Menu during active rounds)
- `/allpowers <on|off>` - Toggle server-wide Unlock All PSI Powers for every player in the lobby (Host)
- `/bring <player>` - Summon one specific player directly to the Host's level and position (Host)
- `/lock [on|off]` - Lock or unlock the lobby against new joiners (Host)
- `/kick <player> [reason]` / `/ban <player> [reason]` / `/unban` - Kick or session-ban a player, or clear session bans (Host)
- `/rules` - Print current gamemode, lobby lock status, All PSI Powers status, and cutscene setting
- `/hidestart [world]` / `/tagstart [world]` / `/huntstart [world]` / `/kothstart [world]` / `/racestart [world]` / `/infectstart [world]` - Start competitive rounds using friendly names or codes (Host; auto-reanchors beacons on arena change and ends with a Top-3 Podium summary)
- `/scores` / `/resetscores` - Display or reset scoreboard
- `/warp <LEVEL>` - Warp all players to a level code (`CAMA`, `CAGP`, `CAKC`, `CASA`, `MMI1`, `BVES`, `NIMP`, `MIFL`, etc.) (Host)
- `/cutscenes [on|off]` - Toggle Story Co-op vs Open-World cutscene skipping (Host)
- `/invite` - Display your active Online Room Code or LAN UDP port and player count
- `/mods` / `/reloadmods` - List or live hot-reload sandboxed Lua 5.4 community mods
- `/leave` - Cleanly leave the multiplayer session and return to Main Menu
- `/help` - Display available slash commands in the HUD
