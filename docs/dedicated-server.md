# Dedicated Server

A dedicated server runs a PsyCoopDX room with no one playing on that machine, like a Mario 64 Co-op (sm64coopdx) server. Everyone who joins is a player; the server keeps the world going, runs the modes, and enforces the host rules.

## How it differs from Always-On Host Mode

| | Always-On Host Mode | Dedicated Server |
| :--- | :--- | :--- |
| Host has a character | Yes, the host plays | No |
| Host counts as a player in modes | Yes | No (never a seeker, never scored) |
| Host shows in the online list's player count | Yes | No |
| Modes rotate and players can `/vote` | Yes | Yes |
| Runs without a monitor | No | Yes, on Linux with `psycoopdx-server` |

Psychonauts is a closed game, so the server still runs a copy of it to simulate the world. In dedicated server mode that copy has no character in any level: it never sends a position, no one sees it, and the players in each level simulate that level as usual. It keeps full host authority, with the same checks on what players send as any hosted game.

## On Windows, macOS or a desktop Linux PC

The in-game menu can't start a dedicated server yet ([#142](https://github.com/coreydwillis/brain-tumbler/issues/142)). Use [Always-On Host Mode](server-admin-guide.md#always-on-dedicated-host-mode) instead, where the host keeps a character. On desktop Linux, `psycoopdx-server` works as described below.

## On a Linux server, with no monitor

`psycoopdx-server` comes with the Linux packages. It needs the native Linux build of Psychonauts (GOG or Steam) and, on a machine without a display, `Xvfb` (Debian/Ubuntu: `sudo apt install xvfb`).

```sh
mkdir -p ~/.config/psycoopdx
cp deploy/dedicated/server.ini.example ~/.config/psycoopdx/server.ini   # from the psycoopdx source
psycoopdx-server --config ~/.config/psycoopdx/server.ini
```

It prints the invite to share, then who joins and leaves. It starts the game on a virtual screen with sound off, restarts it if it crashes, and stops it cleanly on Ctrl+C or `systemctl stop`.

At the prompt, or from another terminal:

- `psycoopdx-server --send "/mode hide_and_seek"` runs a host command.
- `psycoopdx-server --send "Server restarts in 5 minutes"` sends a chat message from the server.
- `psycoopdx-server --status` shows who's playing, and an invite that also checks your friends reached this server. That invite stops working when the server restarts. The one printed at startup keeps working.

Every host command from the [Host Admin Guide](server-admin-guide.md) works this way. Only the Linux user that runs the server can send commands; they go through a folder in that user's data directory.

To run it in the background and start it at boot, use the systemd user service in `deploy/dedicated/psycoopdx-server.service` (instructions are at the top of the file).

### Settings

All settings go in `server.ini` (see `deploy/dedicated/server.ini.example`). The ones you'll use most:

- `name`, `password`, `gamemode`, `public`: the lobby as it shows in the online list. `gamemode` is `freeroam` unless you set it.
- `directory`: the PsyNet server to list on. Empty means LAN / direct IP only.
- `room_code`: leave empty, and the server makes a hard-to-guess code once and keeps it, so your invite never changes.
- `[rules]`: any host setting by its `psycoopdx.ini` name, such as `friendly_fire = true` or `round_time_sec = 240`.

Command-line flags (`--name`, `--password`, `--gamemode`, `--directory`, `--room-code`, `--port`, `--headless`, `--no-restart`) override the file. `--print-config` shows the final game settings without starting anything.
