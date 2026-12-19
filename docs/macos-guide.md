# macOS Crossplay Guide (Native 64-bit - Linux ↔ macOS ↔ Windows)

## Native macOS Support (Recommended - No Wine Required!)

GOG's updated macOS release (`psychonauts_enUS_gog_3_46977.pkg`, 2021+) ships a **native 64-bit `x86_64` Mach-O binary** that runs directly on Intel Macs and via Rosetta 2 on Apple Silicon (M1–M4) Macs. Even better, the executable is unstripped, so `psycoopdx` injects cleanly via `DYLD_INSERT_LIBRARIES` with `libpsycoopdx.dylib` - **no Wine or CrossOver needed!**

### 4-Step Setup on macOS (Native `.app` / `.dmg`)
1. Install *Psychonauts* to `/Applications/Psychonauts.app` from your GOG macOS `.pkg` installer.
2. Download `PsyCoopDX_<version>_macOS.dmg` from [Releases](https://github.com/coreydwillis/psycoopdx/releases), open it, and drag **psycoopdx.app** to **Applications**.
3. Open **psycoopdx**. Because the app is signed ad hoc (not notarized), macOS stops it the first time - go to **System Settings > Privacy & Security** and click **Open Anyway**.
4. Use the **Host Game** tab (with 1-click **Copy Code**) or **Join Game** tab (with **Live LAN Lobbies** and Invite Code input) and click **Launch Psychonauts**!

### Optional CLI Launch (`psycoopdx-macos-x86_64.tar.gz`)
If you prefer launching from Terminal:
```bash
xattr -dr com.apple.quarantine ./psycoopdx-macos-x86_64
./launch_macos_gog.sh --host --name Raz
./launch_macos_gog.sh --join PSY-C0A8-012A-6C81 --name Lili --char lili
```

> [!TIP]
> You can also put a `psycoopdx.ini` file in the current directory or pass `--app /path/to/Psychonauts.app` if your game is installed outside `/Applications`.

---

## Alternative: Windows Copy via Whisky / CrossOver / Wine

If you only have the Windows copy of *Psychonauts*, you can still play on macOS by running `PsyCoopDX_<version>_Windows_Setup.exe` inside your Wine/CrossOver bottle (or copying `dinput8.dll` from an install):
1. Drop `dinput8.dll` and `psycoopdx.ini` next to `Psychonauts.exe` in your bottle.
2. Add a Wine DLL override for `dinput8` set to **`native, builtin`** (or launch with `WINEDLLOVERRIDES="dinput8=n,b"`).

### Firewall & Online Crossplay
- Allow **UDP `27777`** (gameplay) and **UDP `27778`** (LAN discovery) in macOS Firewall if hosting.
- For online play across different networks without port forwarding, use a **PsyNet Relay Server** (`psycoop_relay`, UDP `27779`) from the launcher's Online Relay tab, or connect directly over [Tailscale](https://tailscale.com) using the host's Tailscale IP or Invite Code.
