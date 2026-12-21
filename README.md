<p align="center">
  <img src="packaging/io.github.coreydwillis.PsyCoopDX.svg" alt="psycoopdx logo" width="128" height="128">
</p>

<h1 align="center">psycoopdx</h1>

<p align="center">
  <b>Play the original Psychonauts with your friends.</b><br>
  A free, fan-made online multiplayer mod for Psychonauts (2005) on Windows, Linux, and Mac.
</p>

<p align="center">
  <a href="https://github.com/coreydwillis/psycoopdx/releases"><img src="https://img.shields.io/github/v/release/coreydwillis/psycoopdx?include_prereleases&label=release" alt="Latest release"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue" alt="License: MIT"></a>
  <img src="https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20(Native)%20%7C%20Windows-0078d4" alt="Platforms: Linux, macOS (Native), Windows">
  <a href="https://github.com/coreydwillis/psycoopdx/actions/workflows/build.yml"><img src="https://github.com/coreydwillis/psycoopdx/actions/workflows/build.yml/badge.svg" alt="CI Build"></a>
</p>

<p align="center">
  <a href="#install">Install</a> ·
  <a href="#play-with-friends">Play with Friends</a> ·
  <a href="#controls">Controls</a> ·
  <a href="#faq">FAQ</a> ·
  <a href="docs/README.md">Full Documentation</a>
</p>

---

## What Is This?

Ever wanted to run around Whispering Rock with your friends? **psycoopdx** adds online multiplayer to the original 2005 *Psychonauts*. If you've heard of the Super Mario 64 co-op mod ([sm64coopdx](https://github.com/coop-deluxe/sm64coopdx)), it's the same idea for Raz and the gang.

- **Play the story together.** Everyone shares progress. Unlock a PSI power, earn a rank, or find a collectible, and the whole group gets it.
- **Go where you want.** You don't have to stick together. One friend can be in the Milkman Conspiracy while you're in Black Velvetopia.
- **Be anyone.** Play as Raz, Lili, Sasha, Milla, Coach Oleander, Boyd, Fred, Gloria, the campers, the bosses, and more. There are 100 characters, and every one works in every level.
- **Party games.** There are 15 modes beyond the story, including Hide & Seek, Tag, Battle Royale, Floor Is Lava, Boss Rush, races, and a relaxed Free-Roam Hangout with every power unlocked.
- **Play with anyone.** Windows, Linux (including Steam Deck), and Mac players can all join the same game.
- **Chat and goof around.** You get in-game chat, an emote wheel with character voice lines, a teammate radar, waypoint pings, and a photo mode.

> [!NOTE]
> psycoopdx is an unofficial fan project. It is **free**, and it **does not include any game files**. You need your own copy of *Psychonauts*. Please purchase it from [GOG](https://www.gog.com/en/game/psychonauts) or [Steam](https://store.steampowered.com/app/3830/Psychonauts/) to support [Double Fine Productions](https://www.doublefine.com/), the original developer.

## What You Need

- **Psychonauts (2005) for PC** from [GOG](https://www.gog.com/en/game/psychonauts) or [Steam](https://store.steampowered.com/app/3830/Psychonauts/). On a Mac, use the GOG version. It's an Intel build, so it runs natively on Intel Macs and through Rosetta 2 on Apple Silicon. It isn't expected to run on macOS 28; a native Apple Silicon build is planned ([Roadmap](docs/roadmap.md)).
- **A Windows 10/11 PC, a Linux PC or Steam Deck, or a Mac.**
- **Friends to play with.** Everyone in the group needs psycoopdx and their own copy of the game.

## Install

Download the right file for your computer from the **[Releases page](https://github.com/coreydwillis/psycoopdx/releases)**.

### Windows

1. Download and run **`PsyCoopDX_<version>_Windows_Setup.exe`**.
2. Open **PsyCoopDX** from your Start Menu or Desktop.
3. It finds your Steam or GOG copy of *Psychonauts* automatically. If it can't, point it at your game folder.

### Linux and Steam Deck

- **Ubuntu, Debian, and Linux Mint:** Download **`PsyCoopDX_<version>_Linux_amd64.deb`** and double-click it, or run:
  ```bash
  sudo apt install ./PsyCoopDX_<version>_Linux_amd64.deb
  ```
- **Arch Linux:** Download **`psycoopdx-<version>-1-x86_64.pkg.tar.zst`** and run:
  ```bash
  sudo pacman -U psycoopdx-<version>-1-x86_64.pkg.tar.zst
  ```
- **Steam Deck, Bazzite, and other Flatpak desktops:** Download **`PsyCoopDX_<version>_Linux.flatpak`** and double-click it, or run:
  ```bash
  flatpak install --user -y PsyCoopDX_<version>_Linux.flatpak
  ```

Then open **psycoopdx** from your app menu. If you use [Nebula](https://github.com/coreydwillis/nebula-gog), you can also launch it from there.

### Mac

1. Install *Psychonauts* from GOG so it's at `/Applications/Psychonauts.app`.
2. Download **`PsyCoopDX_<version>_macOS.dmg`**, open it, and drag **psycoopdx** into **Applications**.
3. The first time you open it, macOS may block it. Go to **System Settings > Privacy & Security** and click **Open Anyway**.

Need more help? See the step-by-step [Getting Started guide](docs/getting-started.md).

## Play with Friends

**To join a game:**

1. Open psycoopdx. The launcher opens on **Join Game** and automatically loads public lobbies from the community PsyNet 2 directory.
2. Set your name and character in **Your Profile** if you want to customize them.
3. Click **Join** on any public lobby, or paste a short room code (like `CAMP-571`) or invite into the code field and click **Join & Launch**.
4. For local Wi-Fi or Tailscale/Direct IP games, switch the connection mode to **LAN / Direct IP**.

**To host a game:**

1. Open **Host Game** and choose a mode (start with **Co-op Campaign**).
2. Leave **Online (PsyNet)** selected for internet play (direct P2P via libjuice/ICE with automatic encrypted relay fallback, no port forwarding or VPN required), or switch to **LAN / Direct IP** for local network / Tailscale play.
3. Optional: enable **Always-On Host Mode (Dedicated Lobby)** for a 24/7 lobby with auto-rotating party modes and player voting (`/vote`).
   Or turn on **Dedicated Server (Host Doesn't Play)** to run a room where the host has no character and everyone who joins plays. On a Linux server with no monitor, use `psycoopdx-server`; see [Dedicated Server](docs/dedicated-server.md).
4. Click **Copy Code** to share your room code (like `CAMP-571`) with friends, then click **Host & Launch**.

Want to run your own community PsyNet 2 server? See [psynet-server](https://github.com/coreydwillis/psynet-server) and [how to use your own server](docs/psynet-2.md).

## Controls

These work on top of the normal *Psychonauts* controls. In multiplayer, the native `Escape` menu stays live without pausing the game, `Tab` stays bound to the native Stats screen, and `E` enters Hub and World Portals. On a Mac, use **Option (⌥) + number** instead of the F-keys.

| What it does | Windows / Linux | Mac |
| :--- | :--- | :--- |
| Open the MP quick menu | `F2` | `⌥2` |
| Chat or type a command | `F3` or `/` | `⌥3` or `/` |
| Emote wheel (point with the mouse and click) | `B` | `B` |
| Enter Hub or World Portals | `E` | `E` |
| Cheer on your team (heals nearby friends in Co-op) | `F4` | `⌥4` |
| Drop a waypoint marker | `F5` | `⌥5` |
| Switch character | `F6` | `⌥6` |
| Teleport to a friend | `F7` | `⌥7` |
| Bring everyone to your level (host) | `F8` | `⌥8` |
| Toggle player roster, ping, and scores (`Tab` stays native Stats) | `F9` | `⌥9` |
| Start or restart a round (host) | `F10` | `⌥0` |
| Change game mode (host) | `F11` | `⌥-` |
| Leave the game (press twice) | `F12` | `⌥⌫` |

Want the full list of chat commands, modes, and characters? See [Game Modes & Characters](docs/multiplayer-modes.md).

## FAQ

**Is this free? Does it include the game?**
Yes, it's free. No, it doesn't include the game. It works with the copy you already own, and it contains no copyrighted game files.

**Will it mess up my game?**
psycoopdx doesn't replace or edit any of the game's own files. On Windows it puts one extra file (`dinput8.dll`) in your game folder so it can load itself. The Windows launcher sets `PSYCOOP_MULTIPLAYER=1` for its game process. Direct launches use single-player, even with a saved host or join configuration. Run the updated multiplayer launcher once to refresh an older proxy.

**Windows Defender or my antivirus flagged a file.**
This is a common false alarm. Antivirus tools are often suspicious of the `dinput8.dll` loading trick that psycoopdx (and many other game mods) use. See [Troubleshooting](docs/troubleshooting.md) for how to allow it.

**My friends can't see my game.**
Check that you're on the same network and that your firewall isn't blocking it. Or just send them your invite code. See [Troubleshooting](docs/troubleshooting.md).

**Does it work with Psychonauts 2?**
No. psycoopdx is only for the original 2005 *Psychonauts*.

**Can I make my own mods or game modes?**
Yes. psycoopdx supports Lua scripts, much like sm64coopdx. See the [Modding guide](docs/modding-api.md).

## Works Great With

- **[Psychonauts Launcher](https://github.com/coreydwillis/psychonauts-launcher)** fixes resolution, controller, and display problems in the original game. psycoopdx automatically uses your Psychonauts Launcher settings when both are installed.
- **[Nebula](https://github.com/coreydwillis/nebula-gog)** is a GOG game library app for Linux, Mac, and Windows that can install and launch psycoopdx for you.

## Documentation

- **[Documentation Home](docs/README.md)** has every guide in one place.
- **[Dedicated Server](docs/dedicated-server.md)** covers running a room where the host doesn't play, including headless Linux servers.
- **[Discord Invites](docs/discord.md)** covers one-click Join and Invite to Join from Discord.
- **[Host Admin Guide](docs/server-admin-guide.md)** covers in-game host commands, player voting, and Always-On Host Mode.
- **[How psycoopdx Works](docs/how-it-works.md)** explains the technical details: how it hooks into the game, how syncing works, networking, and more.
- **[Troubleshooting](docs/troubleshooting.md)** covers common problems and how to report a bug.

## Contributing

Bug reports, ideas, and pull requests are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md) and the [Development Guide](docs/development.md).

## About AI

psycoopdx was built with the help of AI coding assistants under the maintainer's direction, testing, and review.

## Credits

Made by [Corey Willis](https://github.com/coreydwillis), with thanks to:

- **[Double Fine Productions](https://www.doublefine.com/)** for making *Psychonauts*.
- [sm64coopdx](https://github.com/coop-deluxe/sm64coopdx) for the inspiration and multiplayer design ideas.
- [psychonauts-decomp](https://github.com/DrDecki/psychonauts-decomp) for research into how the game works.
- [Astralathe](https://gitlab.com/scrunguscrungus/astralathe) and the PN Hub community for pioneering *Psychonauts* modding.

See [CREDITS.md](CREDITS.md) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for details.

## License

psycoopdx is released under the [MIT License](LICENSE).

*Psychonauts* and all related characters, names, and assets are the property of Double Fine Productions / Xbox Game Studios. This is an unofficial fan project, is not affiliated with them, and contains no copyrighted game files.
