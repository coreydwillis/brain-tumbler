---
title: Home
description: "Fix resolution, camera, controller and graphics problems in the original Psychonauts (2005) on Windows, Linux, Steam Deck and Mac."
---

<div class="hero">
  <div class="hero-header">
    <img class="hero-icon" src="{{ site.icon | relative_url }}" alt="Psychonauts Launcher icon">
    <div>
      <span class="hero-badge">Windows / Linux &amp; Steam Deck / Mac</span>
      <h1>Psychonauts Launcher</h1>
    </div>
  </div>
  <p class="hero-lead">Fixes the zoomed-in screen, spinning camera and controller problems in the original 2005 <em>Psychonauts</em>. Choose your settings and click Play. Free, and works with your own GOG or Steam copy.</p>
  <div class="hero-actions">
    <a class="btn btn-primary" href="{{ site.releases_url }}">Download Latest Release</a>
    <a class="btn btn-secondary" href="#install">Install</a>
    <a class="btn btn-secondary" href="{{ '/docs/how-it-works.html' | relative_url }}">What Each Fix Does</a>
  </div>
  <div class="hero-shot">
    <img class="theme-img-dark" src="{{ '/docs/images/launcher-display-dark.png' | relative_url }}" alt="Display settings in Psychonauts Launcher (dark theme)">
    <img class="theme-img-light" src="{{ '/docs/images/launcher-display-light.png' | relative_url }}" alt="Display settings in Psychonauts Launcher (light theme)">
  </div>
</div>

## What It Fixes

| Problem | What the launcher does |
| :--- | :--- |
| Wrong or cropped resolution | Sets 720p to 4K, Steam Deck's 1280x800, or any size you type |
| Camera spins by itself | Corrects the right stick on modern controllers |
| Camera swings behind Raz | Lets you turn off automatic centering and leveling |
| Inverted look controls | Sets each axis separately |
| Wrong button icons | Adds Xbox, PlayStation and Nintendo Switch prompts |
| Objects vanish in the distance | Extends draw distance and object detail |

## Screenshots

<div class="shot-grid">
  <figure class="shot-card">
    <img class="theme-img-dark" src="{{ '/docs/images/launcher-controls-dark.png' | relative_url }}" alt="Camera and Controls page (dark theme)">
    <img class="theme-img-light" src="{{ '/docs/images/launcher-controls-light.png' | relative_url }}" alt="Camera and Controls page (light theme)">
    <figcaption>Camera, controller and key settings on one page.</figcaption>
  </figure>
  <figure class="shot-card">
    <img class="theme-img-dark" src="{{ '/docs/images/launcher-display-dark.png' | relative_url }}" alt="Display and Launch page (dark theme)">
    <img class="theme-img-light" src="{{ '/docs/images/launcher-display-light.png' | relative_url }}" alt="Display and Launch page (light theme)">
    <figcaption>Resolution, brightness and graphics quality.</figcaption>
  </figure>
</div>

## Install

<div class="card-grid">
  <a class="card" href="{{ site.releases_url }}">
    <h3>Windows</h3>
    <p>Run <code>Psychonauts_Launcher_&lt;version&gt;_Windows_Setup.exe</code>.</p>
  </a>
  <a class="card" href="{{ site.releases_url }}">
    <h3>Linux &amp; Steam Deck</h3>
    <p>Use the <code>.flatpak</code> on Steam Deck and Bazzite, the <code>.deb</code> on Ubuntu and Debian, or the <code>.pkg.tar.zst</code> on Arch.</p>
  </a>
  <a class="card" href="{{ site.releases_url }}">
    <h3>Mac</h3>
    <p>Open <code>Psychonauts_Launcher_&lt;version&gt;_macOS.dmg</code> and drag the app to Applications. Needs macOS 14 or later.</p>
  </a>
</div>

## Use It

1. Open Psychonauts Launcher. It looks for your game, or you can choose the folder.
2. Pick your resolution. If you use a controller, choose a layout in **Camera & Controls**.
3. Click **Play Psychonauts**. Your settings are saved for next time.

Always start the game from the launcher, because some fixes only apply that way. Your save progress is left alone.

## Play Online

Turn on **Play in Multiplayer** and click **Play Multiplayer** to start [PsyCoopDX](https://coreydwillis.github.io/psycoopdx/), a free multiplayer mod, with the same settings. If it isn't installed, click **Install** below the switch.

## FAQ

**Does it include the game?** No. It works with the copy you own from GOG or Steam, and it finds most installs by itself.

**Will it change my saves?** No. It edits the game's settings files and leaves your progress alone. If you change the button icons, the originals are backed up and come back when you choose **Original**.

**Does it work with Psychonauts 2?** No, only the original 2005 game.

**Something isn't working.** [Open an issue](https://github.com/coreydwillis/psychonauts-launcher/issues) and say which system you use, whether the game is from GOG or Steam, and what happened.
