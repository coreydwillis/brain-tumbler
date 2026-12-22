# Launcher Options and Where They Live in the Game

PsyCoopDX is dropping the launcher window. Opening it starts Psychonauts on its own multiplayer menu (see [In-Game Menu](in-game-menu.md)). This page lists every option the Windows, Linux and macOS launchers had, and where each one is now.

Items marked **Not in the game yet** keep their code in the shared launcher logic (`platforms/windows/launcher/PsyCoopCore.cs`, `launcher/psycoopdx_launcher/core.py` and `network_helpers.py`, `platforms/macos/Sources/LauncherCore`) or in the game's own code, so the game can use it later. Each has an Issue.

## Starting the Game

| Launcher | Now |
| :--- | :--- |
| Find the Psychonauts folder | The starter finds it as the launcher did, from the saved folder or the usual Steam and GOG places |
| Choose the game folder by hand (Browse) | When the folder isn't found, the starter asks for it with the system's folder picker and remembers it. Changing it later from the game is **not in the game yet** ([#155](https://github.com/coreydwillis/psycoopdx/issues/155)) |
| Skip Opening Logos & Menu | Not needed: the game opens on its menu |
| Install psycoopdx into the game folder | The starter does this before each start, as the launcher did |
| Remove Mod (take psycoopdx out of the game folder) | **Not in the game yet** ([#155](https://github.com/coreydwillis/psycoopdx/issues/155)) |
| Update check and install | The starter checks before starting the game, and installs an update only if you asked for it. In the game: **U** on the brain, or Options > Install vX Next Start |
| Check for Updates now | The starter checks every start |
| Discord Join (friend presses Join while PsyCoopDX is closed) | The starter reads the invite from Discord and the game joins it from the menu |
| Discord Join, or opening an invite, while the game is already running | The game leaves what it was in and joins from the menu. See [Discord Invites](discord.md) |
| Opening a `psycoop://` link or `--join` | The game joins it from the menu |
| Open Logs Folder, Open Network Log | **Not in the game yet** ([#155](https://github.com/coreydwillis/psycoopdx/issues/155)). The log is `psycoopdx.log` in the game folder |
| Appearance (light or dark window) | Not needed without a window |

## Host

| Launcher | In the game |
| :--- | :--- |
| Game Mode | Host > Mode |
| Starting World (and its category) | Host > Start In |
| Story Co-op (keep cutscenes) | Host > Story Cutscenes |
| Online (PsyNet) or LAN / Direct IP | Host > Who Can Join. The starter carries the old choice into the first start (`play_online`, `PSYCOOP_PLAY_ONLINE`) |
| List Publicly in Online Browser | Host > Who Can Join: Anyone Online |
| Lobby Name | Host > Room Name |
| Lobby Password | Host > Password |
| UDP Port | Options > Game Port |
| Room Code, Random Code | The room gets a new code each time. Choosing your own code is **not in the game yet** ([#155](https://github.com/coreydwillis/psycoopdx/issues/155)) |
| Copy Invite | In a game: the quick menu's Show Room Code, or `/invite` |
| Co-op Save Slot | Host > Rules > Save Slot |
| Unlock All 8 PSI Powers, Key Items, Free-Roam Override, Story Intro | Host > Rules |
| Hub Warp Portals | Comes with Unlock All 48 Areas, and `/townportal` in a game |
| Friendly Fire, Player Collision, One-Hit KO, Enemies Attack, animals, Revive, Shared Healing | Host > Rules |
| Regenerate Health, Unlimited Lives, Unlimited PSI Blast and Confusion, Fix Known Bugs | Host > Rules |
| Enemy Damage, Health, Speed; Gravity; Player Speed; Character Scale | Host > Rules |
| Round Length, Hiding Countdown, Starting Seekers, Caught Hiders Join Seekers, Seeker Starting Map, Tag Shield, Target Score | Host > Rules, for the modes they apply to |
| Always-On Host Mode | Host > Rules > Always-On Host |
| Dedicated Server (host doesn't play) | **Not in the game yet** ([#142](https://github.com/coreydwillis/psycoopdx/issues/142)). `psycoopdx-server` on Linux still runs one |

## Join

| Launcher | In the game |
| :--- | :--- |
| Public online lobbies, Refresh | Join opens on them and refreshes by itself |
| Filter Lobbies | Join > Search and Show |
| Ping column | **Not in the game yet** ([#140](https://github.com/coreydwillis/psycoopdx/issues/140)) |
| Room code, invite code, IP:port, Paste | Join > Join by Code |
| Lobby password | The game asks when a room needs one |
| LAN lobbies | Join > Switch to Local Games |

## Profile and Settings

| Launcher | In the game |
| :--- | :--- |
| Display Name | Profile & Options > Your Name |
| Character (search, Surprise Me) | Profile & Options > Choose a Character. `/char random` in a game for a random one |
| Show Teammate & Objective Radar, Compact HUD | Options |
| Keep my IP private | Options > Keep My IP Private |
| Discord status and Join buttons | Options |
| Custom PsyNet Server, Recent Relays | Options > PsyNet Server. A list of recent servers is **not in the game yet** ([#155](https://github.com/coreydwillis/psycoopdx/issues/155)) |
| Test relay latency | **Not in the game yet** ([#155](https://github.com/coreydwillis/psycoopdx/issues/155)) |
| Start Local Relay | **Not in the game yet** ([#155](https://github.com/coreydwillis/psycoopdx/issues/155)). `psycoop_relay` runs one by hand |
| Open Lua Mods Folder | **Not in the game yet** ([#155](https://github.com/coreydwillis/psycoopdx/issues/155)). Mods are in `psycoopdx_mods` in the game folder; `/mods` and `/reloadmods` in a game |
| Guide page | Profile & Options > Help |
