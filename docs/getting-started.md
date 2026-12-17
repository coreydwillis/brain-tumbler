# Getting Started

This guide walks you through installing `psycoopdx` and starting your first multiplayer session.

## 1. Install `psycoopdx`

### Linux (Flatpak — Recommended for Bazzite / SteamOS / Nebula GOG)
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
1. Download `psycoopdx-win32-x86.zip`.
2. Copy `dinput8.dll` and `psycoopdx.ini.example` (rename to `psycoopdx.ini`) next to `Psychonauts.exe`.
3. Edit `psycoopdx.ini` and launch *Psychonauts*.

### macOS
See the dedicated [macOS Crossplay Guide](macos-guide.md) for Whisky, CrossOver, and Wine setup.

---

## 2. How to Host a Game

1. Open **psycoopdx** and select the **Host Game** tab.
2. Choose your **Player Name**, **Playable Character**, and **Gamemode** (`Co-op Campaign`, `Hide & Seek`, or `Tag`).
3. Click **Copy Code** to copy your Invite Code (e.g., `PSY-C0A8-012A-6C81`) and send it to friends.
4. Click **Host & Launch Psychonauts**.

Your lobby automatically broadcasts on your local Wi-Fi/LAN (`UDP 27778`) so friends on the same network don't even need the code.

---

## 3. How to Join a Game

- **Same Wi-Fi / LAN:** Open the **Join Game** tab. The host's lobby appears automatically under **Live LAN Lobbies** — click **Join**.
- **Online (Tailscale / ZeroTier / Port Forward):** Paste the host's `PSY-...` Invite Code (or `IP:Port`) into **Join by Invite Code or IP**, choose your character, and click **Join & Launch Psychonauts**.

---

## 4. Playing Online Without Port Forwarding

The easiest way to play across different networks (Linux ↔ macOS ↔ Windows) is **Tailscale**:
1. Both players install [Tailscale](https://tailscale.com) and join the same tailnet (or share the host machine).
2. The host shares their Tailscale IP (e.g., `100.x.y.z:27777`) or Invite Code.
3. Friends paste it into **Join Game** and play!

A dedicated public relay server (`PsyNet`, modeled on `sm64coopdx`'s CoopNet) is planned in Milestone 6.
