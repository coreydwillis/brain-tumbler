# Getting Started

This guide walks you through installing `psycoopdx` (`v1.5.0`) and starting your first multiplayer session.

## 1. Install `psycoopdx`

Download the installer for your platform from [Releases](https://github.com/coreydwillis/psycoopdx/releases).

### Windows
1. Download and run `PsyCoopDX_<version>_Windows_Setup.exe` (no extra runtimes required).
2. Open **PsyCoopDX** from the Start Menu or Desktop shortcut. It detects Steam and GOG installs automatically, stages `dinput8.dll`, and inherits Psychonauts Launcher fixes if installed.

### Linux and Steam Deck
- **Ubuntu, Debian, and Linux Mint (`.deb`):**
  ```bash
  sudo apt install ./PsyCoopDX_<version>_Linux_amd64.deb
  ```
- **Arch Linux (`.pkg.tar.zst`):**
  ```bash
  sudo pacman -U psycoopdx-<version>-1-x86_64.pkg.tar.zst
  ```
- **Steam Deck, Bazzite, and Flatpak desktops (`.flatpak`):**
  ```bash
  flatpak install --user -y PsyCoopDX_<version>_Linux.flatpak
  ```
- **Standalone archive (`.tar.gz`):** Extract `psycoopdx-linux-x86.tar.gz`, copy `psycoopdx.ini.example` to `psycoopdx.ini` in your game directory, and run `./launch_linux_gog.sh`.

Open **psycoopdx** from your application menu or via **Nebula GOG**.

### macOS
1. Install *Psychonauts* from GOG to `/Applications/Psychonauts.app`.
2. Download `PsyCoopDX_<version>_macOS.dmg`, open it, and drag `psycoopdx.app` into `/Applications`.
3. On first launch, go to **System Settings > Privacy & Security** and click **Open Anyway** (the app is ad hoc signed). See the [macOS Guide](macos-guide.md) for Rosetta 2, CLI, and Wine/CrossOver details.

---

## 2. How to Join a Game

The launcher opens on **Join Game** and automatically loads public rooms from the community PsyNet 2 directory.

- **Online (PsyNet) - Default:** Pick a room under **Public Online Lobbies** and click **Join**, or paste a short room code (such as `CAMP-571`) or invite string and click **Join & Launch**. Direct P2P via libjuice/ICE is used automatically, with encrypted relay fallback if a router blocks direct UDP. No port forwarding or VPN is needed.
- **LAN / Direct IP:** Switch the connection mode to **LAN / Direct IP** to see automatic Wi-Fi lobbies (`UDP 27778`), or paste a `PSY-...` invite code or `IP:Port` for local network or Tailscale play.
- **Custom Server:** If you are connecting to a private PsyNet 2 server instead of the community directory, expand **Advanced: Custom Server & Local Relay** to enter its address.

Set your display name and character (68 playable characters) anytime in **Your Profile**.

---

## 3. How to Host a Game

1. Open **Host Game**.
2. Choose your **Gamemode** (`Co-op Campaign`, `Free-Roam Hangout`, `Psychic Battle Royale`, `Hide & Seek`, `Psychic Tag`, `Figment Hunt`, `King of the Mind`, `Mental Race`, `Censor Infection`, `Boss Rush`, `Psychic Crown`, `Floor Is Lava`, `Psychic Freeze Tag`, `Psychic Hot Potato`, or `Psychic Bounty Hunt`).
3. Pick your connection mode:
   - **Online (PsyNet)** (default): registers your room on the community PsyNet 2 directory with a short room code like `CAMP-571`. Choose whether to list it publicly or keep it unlisted, and optionally set a lobby password.
   - **LAN / Direct IP**: broadcasts on your local Wi-Fi (`UDP 27778`) and provides a `PSY-...` invite code for LAN or Tailscale play.
4. Optional: toggle **Always-On Host Mode (Dedicated Lobby)** if you want to leave a 24/7 lobby running with auto-rotating party modes (`/playlist`) and player voting (`/vote`).
5. Click **Copy Code** to share your room code or invite with friends, then click **Host & Launch**.

---

## 4. In-Game Controls Quick Reference

- `Escape`: native game menu (stays live without pausing multiplayer).
- `F2` (`⌥2` on Mac): MP Menu.
- `F3` or `/` (`⌥3` or `/` on Mac): Chat and commands.
- `F9` (`⌥9` on Mac): Player Roster, ping, and scores (`Tab` stays bound to the native Stats screen).
- `B`: Emote Wheel. Point with the mouse and click.
- `E`: Enter Hub and World Portals.

Check the **Controls & Guide** tab in the launcher for the full key list.
