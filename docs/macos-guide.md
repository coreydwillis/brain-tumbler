# macOS Crossplay Guide (Native 64-bit - Linux, macOS, Windows)

## Native macOS Support (Recommended, No Wine Required)

GOG's updated macOS release (`psychonauts_enUS_gog_3_46977.pkg`, 2021+) ships a **native 64-bit `x86_64` Mach-O binary** that runs directly on Intel Macs and via Rosetta 2 on Apple Silicon (M1-M4) Macs. Because the executable is unstripped, Brain Tumbler injects via `DYLD_INSERT_LIBRARIES` with `libbraintumbler.dylib` without Wine or CrossOver.

On Apple Silicon, Brain Tumbler starts [Recomp](../brain-tumbler/README.md#recomp-preview-for-mac-and-linux) by default, in multiplayer too. The steps below are for the original Mac version. Choose it under **Choose Game**.

### 4-Step Setup on macOS (Native `.app` / `.dmg`)
1. Install *Psychonauts* to `/Applications/Psychonauts.app` from your GOG macOS `.pkg` installer.
2. Download `Brain_Tumbler_<version>_macOS.dmg` from [Releases](https://github.com/coreydwillis/brain-tumbler/releases), open it, and drag **Brain Tumbler** to **Applications**.
3. Open **Brain Tumbler** and choose **Launch**. Because the app is signed ad hoc (not notarized), macOS blocks it the first time: go to **System Settings > Privacy & Security** and click **Open Anyway**.
4. Psychonauts starts on its main menu. Walk to the extra door, **Join Multiplayer**, to pick a public room or type a room code (like `CAMP-571`), or to the bacon, **Host Multiplayer**, to make your own. Press the action button there. If Brain Tumbler can't find Psychonauts, or finds more than one copy, it [asks which one to use](in-game-menu.md#choosing-your-game).

### Hot Potato

In Psychic Hot Potato, look for the red aura and `[BOMB]` nameplate to identify the bomb holder.

### Crown and Brain carriers

In Psychic Crown and Capture the Brain, gold and cyan thought bubbles identify the respective carriers. You also see the marker above your own character.

### Radio queue

The host can open Radio: Browse Tracks in the multiplayer menu. Use Enter to play, Right to queue, and Space to remove the first queued occurrence. Queue numbers show playback order. Everyone can use /radio queue list in chat.

### macOS In-Game Controls
On macOS, use **Option (`⌥`) + number** instead of F-keys:
- `⌥2`: MP Menu (`F2`)
- `⌥3` or `/`: Chat and commands (`F3` or `/`)
- `⌥9`: Toggle Player Roster (`F9`; `Tab` stays bound to the native Stats screen)
- `B`: Emote Wheel. Point with the mouse and click
- `E`: Enter Hub and World Portals
- `Escape`: Native game menu (stays live without pausing multiplayer)
- `⌥⌫`: Leave the game (press twice, `F12`)

### Optional CLI Launch (`brain-tumbler-multiplayer-macos-x86_64.tar.gz`)
If you prefer launching from Terminal:
```bash
xattr -dr com.apple.quarantine ./brain-tumbler-multiplayer-macos-x86_64
./launch_macos_gog.sh --host --name Raz
./launch_macos_gog.sh --join PSY-C0A8-012A-6C81 --name Lili --char lili
```

> **Tip:** You can also place a `brain-tumbler.ini` file in the current directory or pass `--app /path/to/Psychonauts.app` if your game is installed outside `/Applications`.

---

## Alternative: Windows Copy via Whisky / CrossOver / Wine

If you only have the Windows copy of *Psychonauts*, you can still play on macOS by running `Brain_Tumbler_<version>_Windows_Setup.exe` inside your Wine/CrossOver bottle, or by copying `dinput8.dll` from the `multiplayer` folder of an install:
1. Place `dinput8.dll` and `brain-tumbler.ini` next to `Psychonauts.exe` in your bottle.
2. Add a Wine DLL override for `dinput8` set to **`native, builtin`** (or launch with `WINEDLLOVERRIDES="dinput8=n,b"`).

### Firewall & Online Crossplay
- For internet play across different networks without port forwarding or a VPN, use the default **Online (PsyNet)** mode. It goes through the encrypted PsyNet 2 relay. To connect directly when possible, turn off **Keep My IP Private** in Options.
- For **LAN / Direct IP** hosting, allow **UDP `27777`** (gameplay) and **UDP `27778`** (LAN discovery) in macOS Firewall, or connect over [Tailscale](https://tailscale.com) using the host's Tailscale IP or `PSY-...` Invite Code.
- To connect to a self-hosted PsyNet 2 server instead of the community directory, set **PsyNet Server** in **Profile**, the luggage tag.
