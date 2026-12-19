# Getting Started

This guide walks you through installing `psycoopdx` and starting your first multiplayer session.

## 1. Install `psycoopdx`

### Linux (Flatpak - Recommended for Bazzite / SteamOS / Nebula GOG)
1. Download `PsyCoopDX_<version>_Linux.flatpak` from [Releases](https://github.com/coreydwillis/psycoopdx/releases).
2. Install it:
   ```bash
   flatpak install --user -y PsyCoopDX_<version>_Linux.flatpak
   ```
3. Open **psycoopdx** from your application menu or via **Nebula GOG**.

### Linux (Standalone Archive)
1. Download `psycoopdx-linux-x86.tar.gz` and extract it.
2. Copy `psycoopdx.ini.example` to `psycoopdx.ini` in your game directory (`~/Games/GOG/Psychonauts/game`).
3. Launch with `./launch_linux_gog.sh`.

### Windows
1. Download `PsyCoopDX_<version>_Windows_Setup.exe` from [Releases](https://github.com/coreydwillis/psycoopdx/releases) and run it (zero extra runtimes required).
2. Open **PsyCoopDX** from the Start Menu or Desktop shortcut (automatically detects both Steam and GOG installs, stages `dinput8.dll`, and inherits Psychonauts Launcher fixes if installed).

### macOS
1. Download `PsyCoopDX_<version>_macOS.dmg` from [Releases](https://github.com/coreydwillis/psycoopdx/releases) and drag `psycoopdx.app` into `/Applications`.
2. Launch `psycoopdx.app` (supports native 64-bit GOG `Psychonauts.app` on Intel & Apple Silicon Macs; see [macOS Guide](macos-guide.md) for Wine/CrossOver details).

---

## 2. How to Host a Game

1. Open **PsyCoopDX**, set your **Player Name** & **Character** (60 playable characters) in **Your Profile**, then select **Host Game**.
2. Choose your **Gamemode** (`Co-op Campaign`, `Free-Roam Hangout`, `Psychic Battle Royale`, `Hide & Seek`, `Psychic Tag`, `Figment Hunt`, `King of the Mind`, `Mental Race`, `Censor Infection`, `Boss Rush`, `Psychic Crown`, `Floor Is Lava`, `Psychic Freeze Tag`, `Psychic Hot Potato`, or `Psychic Bounty Hunt`).
3. Click **Copy Code** to copy your Invite Code (e.g., `PSY-C0A8-012A-6C81`) and send it to friends, or configure a `psycoop_relay` server for online public/password-protected lobbies.
4. Click **Host & Launch**.

Your lobby automatically broadcasts on your local Wi-Fi/LAN (`UDP 27778`) so friends on the same network can click **Join** directly.

---

## 3. How to Join a Game

- **Same Wi-Fi / LAN:** Open **Join Game**. The host's lobby appears automatically under **Live LAN Lobbies** - click **Join**.
- **Online Server Browser (PsyNet):** Enter a `psycoop_relay` address (`host:27779`), click **Refresh**, and join any public or password-protected lobby.
- **Direct IP / Invite Code (Tailscale / ZeroTier / Port Forward):** Paste the host's `PSY-...` Invite Code, `IP:Port`, or PsyNet Room Code, choose your character, and click **Join & Launch**.

---

## 4. Playing Online Without Port Forwarding

You have two built-in options for cross-platform internet play (Linux ↔ macOS ↔ Windows):
1. **PsyNet Relay (`psycoop_relay`):** Included in `psycoopdx`, supports public server browsing, unlisted private room codes, and SHA-256 salted lobby passwords.
2. **Tailscale:** Install [Tailscale](https://tailscale.com) on both devices, share your Tailscale Invite Code (`PSY-...`), and join directly over UDP `27777`.
