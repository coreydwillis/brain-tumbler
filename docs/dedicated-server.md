# Dedicated Server

A dedicated server runs a multiplayer room with no one playing on that machine, like a Mario 64 Co-op (sm64coopdx) server. Everyone who joins is a player; the server keeps the world going, runs the modes, and enforces the host rules.

## How it differs from Always-On Host Mode

| | Always-On Host Mode | Dedicated Server |
| :--- | :--- | :--- |
| Host has a character | Yes, the host plays | No |
| Host counts as a player in modes | Yes | No (never a seeker, never scored) |
| Host shows in the online list's player count | Yes | No |
| Modes rotate and players can `/vote` | Yes | Yes |
| Runs without a monitor | No | Yes, on Linux |

Psychonauts is a closed game, so the server still runs a copy of it to simulate the world. In dedicated server mode that copy has no character in any level: it never sends a position, no one sees it, and the players in each level simulate that level as usual. It keeps full host authority, with the same checks on what players send as any hosted game.

## On Windows and macOS

Run the multiplayer starter inside Brain Tumbler with `--server`.

Windows, in PowerShell or a shortcut:

```powershell
& "$env:LOCALAPPDATA\Programs\Brain Tumbler\multiplayer\BrainTumblerMultiplayer.exe" --server
```

macOS, in Terminal:

```sh
"/Applications/Brain Tumbler.app/Contents/Helpers/BrainTumblerMultiplayer.app/Contents/MacOS/BrainTumblerMultiplayer" --server
```

The first start writes a `server.ini` with normal settings and starts the server with them. Change it and start the server again to use your own. It's in `%APPDATA%\BrainTumblerMultiplayer` on Windows and `~/Library/Application Support/BrainTumblerMultiplayer` on macOS. To keep it somewhere else, put its path after `--server`.

- It uses the game folder you chose in Brain Tumbler. Set `game_dir` in `server.ini`, or add `--game-dir`, to use another. On macOS it needs the macOS version of the game.
- The game opens in a window, because Psychonauts can't run without one there. The room shows in the online list, and `/invite` in the game's chat copies an invite.
- Type host commands in the game's chat, as when you host normally.
- Close the game to stop the server. If the game crashes, it starts again after a few seconds, unless you set `restart = no`.
- The computer must stay awake and signed in.

The settings are the ones [below](#settings), except `headless`. The room code it makes is kept in `server-room-code.txt`, next to `server.ini`.

On a desktop Linux PC, use `brain-tumbler-server` as described next.

## On a Linux server, with no monitor

`brain-tumbler-server` comes with the Linux packages. It needs the native Linux build of Psychonauts (GOG or Steam) and, on a machine without a display, `Xvfb` (Debian/Ubuntu: `sudo apt install xvfb`).

```sh
mkdir -p ~/.config/brain-tumbler-multiplayer
cp deploy/dedicated/server.ini.example ~/.config/brain-tumbler-multiplayer/server.ini   # from the brain-tumbler-multiplayer source
brain-tumbler-server --config ~/.config/brain-tumbler-multiplayer/server.ini
```

It prints the invite to share, then who joins and leaves. It starts the game on a virtual screen with sound off, restarts it if it crashes, and stops it cleanly on Ctrl+C or `systemctl stop`.

At the prompt, or from another terminal:

- `brain-tumbler-server --send "/mode hide_and_seek"` runs a host command.
- `brain-tumbler-server --send "Server restarts in 5 minutes"` sends a chat message from the server.
- `brain-tumbler-server --status` shows who's playing, and an invite that also checks your friends reached this server. That invite stops working when the server restarts. The one printed at startup keeps working.

Every host command from the [Host Admin Guide](server-admin-guide.md) works this way. Only the Linux user that runs the server can send commands; they go through a folder in that user's data directory.

To run it in the background and start it at boot, use the systemd user service in `deploy/dedicated/brain-tumbler-server.service` (instructions are at the top of the file).

### Settings

All settings go in `server.ini` (see `deploy/dedicated/server.ini.example`). The ones you'll use most:

- `name`, `password`, `gamemode`, `public`: the lobby as it shows in the online list. `gamemode` is `freeroam` unless you set it.
- `directory`: the PsyNet server to list on. Empty means LAN / direct IP only.
- `room_code`: leave empty, and the server makes a hard-to-guess code once and keeps it, so your invite never changes.
- `hosting`: a [hosting setup](#use-a-hosting-setup) to use.
- `[rules]`: any host setting by its `brain-tumbler.ini` name, such as `friendly_fire = true` or `round_time_sec = 240`.

Nobody on the server can press start, so rounds start by themselves with 2 players, and there are 30 seconds between them. `auto_start_players` and `round_break_sec` under `[rules]` change that.

Command-line flags (`--hosting`, `--name`, `--password`, `--gamemode`, `--directory`, `--room-code`, `--port`, `--headless`, `--no-restart`) override the file. `--print-config` shows the final game settings without starting anything.

### Bans

The server keeps its bans in `server-bans.txt`, next to the co-op saves, so they still count after a restart. Use `/ban`, `/banlist` and `/unban` to change them. The file also has the key that the server recognizes players by, so don't share it. If you delete it, the bans are gone. Servers that run under the same account share the file, so a ban on one counts on all of them, and a player has the same ID on each. They see each other's changes after a restart. For separate bans and IDs, give each server its own saves folder with `BRAIN_TUMBLER_SAVES_DIR`.

### Use a Hosting Setup

Choose the room and rules on Brain Tumbler's **Hosting** tab, export them, and name the file in `server.ini`:

```ini
[server]
hosting = my-setup.json
```

The path starts from `server.ini`'s folder. Where both have a setting, the hosting setup wins. On Linux, `brain-tumbler-server --hosting my-setup.json` works without a `server.ini`, and the other command-line flags override the setup. See [Hosting Setups](hosting-setups.md) for the file.
