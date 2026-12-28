# Roadmap

## Working Now

- **Online play:** public and private rooms through PsyNet 2, with room codes and an encrypted relay when a direct connection isn't possible. LAN and direct IP also work.
- **Any PsyNet server:** every system can [use a different server](psynet-2.md#use-a-different-server).
- **15 game modes,** including the story in co-op. See [Game Modes & Characters](multiplayer-modes.md).
- **100 characters** on Windows, Linux and macOS, with portraits, animations and voice lines from the player's own game files.
- **Always-on lobbies** with mode rotation and player voting. See the [Host Admin Guide](server-admin-guide.md).
- **Straight into the game:** **Launch** opens the game's start menu, with [multiplayer](in-game-menu.md) on it, where players host, join, pick a character and set their options.
- **Recomp in single player and multiplayer,** as a [preview](../brain-tumbler/README.md#recomp-preview-for-mac-and-linux) on Mac and Linux, with sound and videos working on both (versions up to 2.1.3 had no sound and skipped videos).
- **Lua mods,** which can add their own game modes. See the [Modding API](modding-api.md).

What changed in each version is on the [Releases page](https://github.com/coreydwillis/brain-tumbler/releases).

## The Goal: Every Copy of the Game

Multiplayer should work with every copy of *Psychonauts* players have: the Steam and GOG releases on Windows, Linux and macOS, and recompiled (recomp) builds as they become available. Players on any of them can join the same room.

| Build | Windows | Linux | macOS |
| :--- | :--- | :--- | :--- |
| GOG | Works | Works | Works until macOS 28 (Intel natively, Apple Silicon through Rosetta 2) |
| Steam | Works | Works | Not supported |
| Recomp | Planned | Preview | Preview, and the default on Apple Silicon. Multiplayer hasn't been tried in the game yet |

The GOG Mac build is Intel-only and hasn't been updated in years. It runs natively on Intel Macs and through Rosetta 2 on Apple Silicon, and it isn't expected to run on macOS 28. Recomp is how Mac players keep playing after that.

## Next

- **[Issue 192](https://github.com/coreydwillis/brain-tumbler/issues/192): finish multiplayer in Recomp.** Try it on a Mac, with players on the original game, and through a whole co-op story.
- **[Issue 198](https://github.com/coreydwillis/brain-tumbler/issues/198): finish Recomp.** Sound, videos and the launcher's display and graphics settings are in; what's left is trying them in the running game, reverb, and controllers on an M1 Mac.
- **[Issue 147](https://github.com/coreydwillis/brain-tumbler/issues/147): play on every build.** Steam, GOG and recomp builds on all three systems.
- **[Issue 148](https://github.com/coreydwillis/brain-tumbler/issues/148): starters and updates for each build.** Find the builds a player has, start the right one, and install the update files for it.

The in-game menu, the network protocol and PsyNet don't depend on which build is running. Only the adapter and the way Brain Tumbler is loaded differ.
