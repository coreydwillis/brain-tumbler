# Roadmap

## Working Now

- **Online play:** public and private rooms through PsyNet 2, with room codes and an encrypted relay when a direct connection isn't possible. LAN and direct IP also work.
- **Any PsyNet server:** every launcher can [use a different server](psynet-2.md#use-a-different-server).
- **15 game modes,** including the story in co-op. See [Game Modes & Characters](multiplayer-modes.md).
- **100 characters** on Windows, Linux and macOS, with portraits, animations and voice lines from the player's own game files.
- **Always-on lobbies** with mode rotation and player voting. See the [Host Admin Guide](server-admin-guide.md).
- **Lua mods,** which can add their own game modes. See the [Modding API](modding-api.md).

What changed in each version is on the [Releases page](https://github.com/coreydwillis/psycoopdx/releases).

## Next

- **[Issue 6](https://github.com/coreydwillis/psycoopdx/issues/6): run on the decompiled game.** Connect `src/adapter/decomp_engine_adapter.h` to [psychonauts-decomp](https://github.com/DrDecki/psychonauts-decomp) when it can build a playable game. That would allow native 64-bit versions and a server that doesn't need the game open. The adapter and its tests exist, but nothing uses them yet.
