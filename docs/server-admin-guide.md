# Host Admin Guide

This guide covers running a lobby from inside the game. Whoever creates a room is its host, and controls its gamemode, rules and players.

To run a PsyNet 2 server, ban addresses or block names on it, see the [psynet-server admin guide](https://github.com/coreydwillis/psynet-server/blob/main/docs/admin-guide.md).

## In-Game Host Admin Commands

Type these in the in-game chat box (`F3` or `/`; on macOS, `⌥3` or `/`).

### Gamemodes & Playlists (Host Only)

- `/mode <name>`: Switch gamemode (for example: `coop`, `freeroam`, `hideseek`, `hunt`, `koth`, `race`, `bossrush`, `crown`, `lava`, `freeze`, `potato`, `br`).
- `/playlist on`: Auto-rotate through party gamemodes between rounds.
- `/playlist chaos`: Auto-rotate party modes with random chaos mutators enabled.
- `/playlist off`: Stop automatic mode rotation.
- `/nextmode`: Immediately advance to the next mode in the playlist.
- `/firstto <2-10|off>`: Play a match until someone has won that many rounds.
- `/modeset <name> <value>`: Change a setting of the current mode. `/modeset` lists them, and the [mode settings table](multiplayer-modes.md#mode-settings) explains them.

### Player Voting (Any Player)

Any connected player can start a 20-second majority vote:

- `/vote <mode>`: Vote to switch gamemode (e.g., `/vote lava`, `/vote potato`, `/vote freeze`).
- `/vote <world>`: Vote to warp the lobby to a world (e.g., `/vote milkman`, `/vote camp`).
- `/vote rule <rule>`: Vote to toggle a server rule:
  - `pvp`: Friendly Fire / PvP
  - `lowgrav`: Moon / Low Gravity (50%)
  - `turbo`: Turbo Player Speed (150%)
  - `onehit`: One-Hit KO mode
  - `portal`: Hub Warp Portal
  - `freeroam`: Co-op Free-Roam Override
  - `collision`: Player Collision
- `/yes` / `/no`: Cast your vote during an active poll.

### Lobby Moderation (Host Only)

- `/kick <player> [reason]`: Disconnect a player from the current lobby.
- `/ban <player> [reason]`: Disconnect a player and keep them out, also under another name. The ban goes by the ID their game sends ([how it works](networking.md#recognizing-a-banned-player)), and also by name in online rooms and by address on your network. Someone who deletes that ID comes back as a new player. `/lock on` stops all new joins.
- `/banlist`: Show who's banned.
- `/unban <player>`: Let one player back in. `/unban` alone lets everyone back in.
- Bans last until the room closes. They move along when another player becomes the host, and a [dedicated server](dedicated-server.md#bans) keeps them.
- `/lock on` / `/lock off`: Prevent or allow new players from joining the lobby. Players who dropped out in the last 5 minutes can still come back.

## Always-On Dedicated Host Mode

You can run a 24/7 community lobby from a spare Windows, Linux, or macOS PC (such as a laptop or mini-PC) by turning on **Always-On Host** in the in-game Host panel's **Rules** (or setting `dedicated_host = true` in `brain-tumbler.ini` / `BRAIN_TUMBLER_DEDICATED_HOST=1`).

When enabled on a Host:

- **Drop-in / Drop-out Play:** Players can join and leave your room at any time without needing someone sitting at the host keyboard.
- **Automatic Mode Rotation:** For party and competitive modes, the party playlist is enabled automatically at startup so rounds rotate between gamemodes without manual host input.
- **Player Voting (`/vote`):** Connected players can change gamemodes, warp worlds, or toggle server rules on their own using `/vote` and `/yes` / `/no`.

To run a room where the host doesn't play at all (no character, not counted in modes), use a **[Dedicated Server](dedicated-server.md)** instead. On a Linux machine with no monitor, `brain-tumbler-server` runs it on a virtual screen and takes host commands from a console.

> **Why does this still run Psychonauts?** Psychonauts (2005) is a closed-source binary, so level geometry, physics, and Lua 4.0 scripts currently require a live game instance to host a world. A server that doesn't need the retail game open depends on [multiplayer in Recomp](https://github.com/coreydwillis/brain-tumbler/issues/192).
