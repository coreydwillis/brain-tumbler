# Getting Started

This guide walks you through installing Brain Tumbler and starting your first multiplayer session.

## 1. Install Brain Tumbler

Download the installer for your platform from [Releases](https://github.com/coreydwillis/brain-tumbler/releases). Everyone who plays together needs a matching version, so agree on the official one or the newest test version (**Pre-release**).

### Windows
1. Download and run `Brain_Tumbler_<version>_Windows_Setup.exe` (no extra runtimes required).
2. Open **Brain Tumbler** from the Start Menu or Desktop shortcut and choose **Launch**. It finds Steam and GOG copies of the game by itself.

### Linux and Steam Deck

On Steam Deck, the standalone multiplayer launcher uses 1280×800 for Gamescope until a display resolution has been saved. Saved resolutions remain in effect.
- **Ubuntu, Debian, and Linux Mint (`.deb`):**
  ```bash
  sudo apt install ./Brain_Tumbler_<version>_Linux_amd64.deb
  ```
- **Arch Linux (`.pkg.tar.zst`):**
  ```bash
  sudo pacman -U brain-tumbler-<version>-1-x86_64.pkg.tar.zst
  ```
  In 2.0.3 and older, the file is called `psychonauts-launcher-<version>-1-x86_64.pkg.tar.zst`.
- **Steam Deck, Bazzite, and other Flatpak desktops:** Use the [Linux install page](https://coreydwillis.github.io/brain-tumbler/linux.html).
- **Standalone archive (`.tar.gz`):** Extract `brain-tumbler-multiplayer-linux-x86.tar.gz`, copy `brain-tumbler.ini.example` to `brain-tumbler.ini` in your game directory, and run `./launch_linux_gog.sh`.

Open **Brain Tumbler** from your application menu and choose **Launch**.

### macOS
1. Install *Psychonauts* from GOG to `/Applications/Psychonauts.app`.
2. Download `Brain_Tumbler_<version>_macOS.dmg`, open it, and drag **Brain Tumbler** into **Applications**.
3. On first launch, go to **System Settings > Privacy & Security** and click **Open Anyway** (the app is ad hoc signed). See the [macOS Guide](macos-guide.md) for Rosetta 2, CLI, and Wine/CrossOver details.

---

## 2. How to Join a Game

Brain Tumbler starts Psychonauts on its main menu, the brain. Walk Raz to the extra door, **Join Multiplayer**, and press the action button. It lists public rooms from the community PsyNet 2 directory.

- **Online (default):** Pick a room. **Search**, **Show** and **Sort** narrow a long list. Or choose **Join by Code** and type a short room code (such as `CAMP-571`) or invite. You see who is hosting and what they play before you join. Your game goes through the PsyNet server, encrypted. To connect directly when possible, turn off **Keep My IP Private** in Options. No port forwarding or VPN is needed.
- **Switch to Local Games:** Shows games on your Wi-Fi (`UDP 27778`). **Join by Code** also takes a `PSY-...` invite code or `IP:Port` for local network or Tailscale play. These games are encrypted too. To check that it's the right host, compare the code you see when you join with the one `/invite` shows the host, or add it to the address: `192.168.1.5:27777#ABCD-EFGH-JKMN-PQRS`.
- **Custom Server:** To use a private PsyNet 2 server instead of the community directory, set **PsyNet Server** in **Profile** (the luggage tag).

Set your name and character (100 playable characters) in **Profile**, the luggage tag. **Choose a Character** there opens the list.

---

## 3. How to Host a Game

1. In the game, walk to the bacon on the brain, **Host Multiplayer**, and press the action button.
2. Choose **Play Co-op** to pick a save slot and start or go on with a story, **Other Game Modes** to pick another mode, or **Advanced** for every setting. The modes are `Free-Roam Hangout`, `Co-op Campaign`, `Psychic Battle Royale`, `Hide & Seek`, `Figment Hunt`, `King of the Mind`, `Mental Race`, `Boss Rush`, `Psychic Crown`, `Floor Is Lava`, `Psychic Freeze Tag`, `Psychic Hot Potato`, `Capture the Brain`, or `Scavenger Hunt`. **Start In** picks the world. In Psychic Hot Potato, the bomb holder has a red aura and a `[BOMB]` nameplate. In Free-Roam Hangout, people can gather, and you can switch to another mode at any time from the `F2` menu. It starts with peaceful enemies and animals, which you can change in **Rules**.
   In Psychic Crown and Capture the Brain, gold and cyan thought bubbles identify the respective carriers, including your own character.
   The host can browse the radio tracks in the multiplayer menu. Queue numbers show playback order, and Space removes the first queued occurrence of the selected track.
3. Set **Who Can Join**:
   - **Anyone Online** (default): registers your room on the community PsyNet 2 directory with a short room code like `CAMP-571`, and shows it in the public list.
   - **Friends I Invite**: online, but not in the public list. The room code is longer, so nobody can guess it. Send your friends the invite instead of typing it.
   - **My Network Only**: a local game for your Wi-Fi, a direct IP address or Tailscale.

   To limit who can join an online game, set a **Password**. Once you're in the game, press `F2` (`⌥2` on macOS) and pick **Invite Friends** to invite people on Discord or copy an invite.
4. Optional: in **Advanced** > **Rules**, turn on **Always-On Host** to leave a 24/7 lobby running with auto-rotating party modes (`/playlist`) and player voting (`/vote`).
5. Choose **Start Hosting**. A co-op story [saves by itself](multiplayer-modes.md#saving-a-co-op-story). In the game, `/invite` or the quick menu shows the room code to share.

You can also set up and start your room in Brain Tumbler, with **Host a Game** on its front page. See [Hosting Setups](hosting-setups.md).

---

## 4. In-Game Controls Quick Reference

- `Escape`: native game menu (stays live without pausing multiplayer).
- `F2` (`⌥2` on Mac): MP Menu.
- `F3` or `/` (`⌥3` or `/` on Mac): Chat and commands.
- `F9` (`⌥9` on Mac): Player Roster, ping, and scores (`Tab` stays bound to the native Stats screen).
- `B`: Emote Wheel. Point with the mouse and click.
- `E`: Enter Hub and World Portals.

**Help** in **Profile** lists the keys, and `/help` in chat lists every command.

---

## 5. Original 2005 PC Disc Release

If you own the original 5-disc PC CD release, Brain Tumbler recognizes both unpatched and official **patch 1.04** installs by their `Psychonauts.exe` SHA-256 hash. Both CD executables still use SecuROM and require Disc 1 to be inserted. Brain Tumbler does not host official patches or bypass copy protection.

From a source checkout, use the Python helper CLI to inspect an install, back up the 38 files updated by your own copy of `Psychonauts-v104-comprehensive.exe` before patching, or restore the backup later (this helper is not yet bundled in packaged Windows/macOS installers):

```sh
PYTHONPATH=launcher python3 -m brain_tumbler_multiplayer.pc_cd check "<CD game folder>"
PYTHONPATH=launcher python3 -m brain_tumbler_multiplayer.pc_cd backup "<CD game folder>" "<path/to/Psychonauts-v104-comprehensive.exe>"
PYTHONPATH=launcher python3 -m brain_tumbler_multiplayer.pc_cd restore "<CD game folder>" "<backup folder>"
```

On Windows PowerShell, set `$env:PYTHONPATH = "launcher"` first and run `python -m brain_tumbler_multiplayer.pc_cd ...`.

On Windows, the `apply` command verifies the official installer, backs up the
affected files and opens the patch wizard. Select the same game folder in the
wizard. The helper checks the executable afterward and keeps the backup even
if the wizard fails or is cancelled.

```powershell
python -m brain_tumbler_multiplayer.pc_cd apply "<CD game folder>" "<path to official patch.exe>"
```

Use `--out "<backup folder>"` to store the backup elsewhere. The default is
inside the game folder. The wizard and backup both need access to their
respective folders.

Restore requires a recognized PC CD installation. It checks the recorded CD and patch identifiers, the exact list of 38 files, and each backup file's SHA-256 before writing. It preserves the spelling of existing destination paths and rejects ambiguous paths and symlinks. Keep the backup and its manifest together.

If a failed patch leaves the executable unrecognizable, use
`restore "<CD game folder>" "<backup folder>" --allow-damaged` only after
checking the destination. This option requires the game's `common.lpf` file
and rejects recognized modern editions and Steam installations.

If you want the original CD-only Majesco opening logo (`MajescoLogo.bik`) on another owned install:

```sh
PYTHONPATH=launcher python3 -m brain_tumbler_multiplayer.pc_cd install-logo "<CD game folder>" "<target game folder>"
PYTHONPATH=launcher python3 -m brain_tumbler_multiplayer.pc_cd remove-logo "<target game folder>"
```

See [2005 PC CD vs. Modern GOG Comparison](pc-cd-comparison.md) for verified hashes, the 5-disc layout, video differences, and Meat Circus comparisons.
