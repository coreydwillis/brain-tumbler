---
title: Home
description: "Play the original Psychonauts (2005) online with friends on Windows, Linux, Steam Deck and Mac. Shared story co-op, 15 modes and 100 characters."
---

<div class="hero">
  <div class="hero-header">
    <img class="hero-icon" src="{{ site.icon | relative_url }}" alt="psycoopdx icon">
    <div>
      <span class="hero-badge">Windows / Linux &amp; Steam Deck / Mac</span>
      <h1>psycoopdx</h1>
    </div>
  </div>
  <p class="hero-lead">Online multiplayer for the original 2005 <em>Psychonauts</em>. Play the story together with shared progress, or pick a party mode. Free, and no game files are included, so everyone needs their own copy from GOG or Steam.</p>
  <div class="hero-actions">
    <a class="btn btn-primary" href="{{ site.releases_url }}">Download Latest Release</a>
    <a class="btn btn-secondary" href="{{ '/docs/getting-started.html' | relative_url }}">Getting Started</a>
    <a class="btn btn-secondary" href="{{ '/docs/multiplayer-modes.html' | relative_url }}">Modes &amp; Characters</a>
  </div>
</div>

## What You Can Do

- **Play the story together.** PSI powers, ranks and collectibles are shared with the whole group.
- **Split up.** One player can be in the Milkman Conspiracy while another is in Black Velvetopia.
- **Choose from 100 characters.** Raz, the campers, the teachers, the bosses and more.
- **Switch to a party mode.** Hide & Seek, Tag, Battle Royale, Floor Is Lava, Boss Rush, races and others.
- **Mix systems.** Windows, Linux, Steam Deck and Mac players can join the same game.

## Install

<div class="card-grid">
  <a class="card" href="{{ site.releases_url }}">
    <h3>Windows 10 &amp; 11</h3>
    <p>Run <code>PsyCoopDX_&lt;version&gt;_Windows_Setup.exe</code>. It finds your GOG or Steam copy.</p>
  </a>
  <a class="card" href="{{ site.releases_url }}">
    <h3>Linux &amp; Steam Deck</h3>
    <p>Use the <code>.flatpak</code> on Steam Deck and Bazzite, the <code>.deb</code> on Ubuntu and Debian, or the <code>.pkg.tar.zst</code> on Arch.</p>
  </a>
  <a class="card" href="{{ '/docs/macos-guide.html' | relative_url }}">
    <h3>Mac</h3>
    <p>Open <code>PsyCoopDX_&lt;version&gt;_macOS.dmg</code> and follow the Mac guide.</p>
  </a>
</div>

## Start a Game

1. Open psycoopdx. It starts *Psychonauts* on its main menu, the brain with doors. Set your name and character at the middle door, **Profile & Options**.
2. To host, walk to the right door, **Host a Game**. Pick a mode, choose **Start Hosting**, and send friends the room code. `/invite` in chat shows it.
3. To join, walk to the left door, **Join a Game**. Pick a public room, or choose **Join by Code**.

The [In-Game Menu guide](docs/in-game-menu.md) covers every option.

Everyone should be on the latest version. You don't need to forward any ports.

## Handy Controls

| What it does | Windows / Linux | Mac |
| :--- | :--- | :--- |
| Multiplayer menu | `F2` | `⌥2` |
| Chat and commands | `F3` or `/` | `⌥3` or `/` |
| Emote wheel | `B` | `B` |
| Drop a waypoint | `F5` | `⌥5` |
| Switch character | `F6` | `⌥6` |
| Teleport to a friend | `F7` | `⌥7` |

The [full list of modes, characters and commands](docs/multiplayer-modes.md) has the rest.

## Need Help?

[Troubleshooting](docs/troubleshooting.md) covers antivirus warnings, connection problems and where to find the log. For anything else, [open an issue](https://github.com/coreydwillis/psycoopdx/issues).
