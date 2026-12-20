# psycoopdx Documentation

The guides are split into two groups. **Player guides** are for anyone who wants to install psycoopdx and play. **Under the hood** is for modders, server hosts, and anyone curious about how it works.

## Player Guides

Start here if you just want to play.

- [Getting Started](getting-started.md): install psycoopdx, host a game, and join your friends.
- [Using the Launcher](launcher.md): every tab and setting in the psycoopdx app.
- [Game Modes & Characters](multiplayer-modes.md): all 15 modes, all 68 characters, and every chat command.
- [macOS Guide](macos-guide.md): playing on a Mac, including crossplay with Windows and Linux friends.
- [Nebula Integration](nebula-integration.md): adding psycoopdx to the Nebula GOG app.
- [Troubleshooting](troubleshooting.md): fixes for common problems and how to report a bug.

## Under the Hood

For the technically curious, modders, and server hosts.

- **[How psycoopdx Works](how-it-works.md): the best place to start.** A guided tour of how psycoopdx hooks into the game, syncs players, and connects over the internet.
- [Multiplayer Architecture](multiplayer.md): independent levels, Area Host authority, shared progression, and sync tables.
- [Technical Architecture](architecture.md): code layers and the two-phase plan for native decomp support.
- [Game Internals](game-internals.md): the game's Lua 4.0 engine, packfiles, and per-platform binary hooks.
- [Host PsyNet 2 on One Machine](psynet-2.md): deploy a PsyNet 2 directory, encrypted relay, and STUN server with Docker Compose.
- [PsyNet 2 Server Admin Guide](server-admin-guide.md): live IP banlist and username blocklist management (`scripts/psynet_admin.py`), routine upkeep, in-game host moderation, and Always-On Host Mode.
- [PsyNet Legacy Relay Reference](online-relay.md): legacy `psycoop_relay` CLI flags, systemd/Fly.io configs, and v1.0 protocol reference.
- [Online Matchmaking Design](online-matchmaking-design.md): design notes for online lobbies and matchmaking.
- [Lua 5.4 Modding API](modding-api.md): write and hot-reload your own `mods/*.lua` scripts.

## Contributing & Planning

- [Development Guide](development.md): build from source, run the tests, and sync findings from `psychonauts-decomp`.
- [Roadmap](roadmap.md): what works today and what's coming next.
