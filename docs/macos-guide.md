# macOS Crossplay Guide (Native 64-bit — Linux ↔ macOS ↔ Windows)

## Native macOS Support (Recommended — No Wine Required!)

GOG's updated macOS release (`psychonauts_enUS_gog_3_46977.pkg`, 2021+) ships a **native 64-bit `x86_64` Mach-O binary** that runs directly on Intel Macs and via Rosetta 2 on Apple Silicon (M1–M4) Macs. Even better, the executable is unstripped, so `psycoopdx` injects cleanly via `DYLD_INSERT_LIBRARIES` with `libpsycoopdx.dylib` — **no Wine or CrossOver needed!**

### 3-Step Setup on macOS
1. Install *Psychonauts* to `/Applications/Psychonauts.app` from your GOG macOS `.pkg` installer.
2. Download `psycoopdx-macos-x86_64.tar.gz` from [Releases](https://github.com/coreydwillis/psycoopdx/releases) and extract it.
   - If macOS Gatekeeper warns on `libpsycoopdx.dylib`, clear quarantine once:
     ```bash
     xattr -dr com.apple.quarantine ./psycoopdx-macos-x86_64
     ```
3. Launch using `launch_macos_gog.sh`:
   ```bash
   # Host a game (friends on Linux/Windows/macOS can join via LAN or Invite Code)
   ./launch_macos_gog.sh --host --name Raz

   # Join a Linux or Windows host using their Invite Code (PSY-...) or IP:Port
   ./launch_macos_gog.sh --join PSY-C0A8-012A-6C81 --name Lili --char lili
   ```

> [!TIP]
> You can also put a `psycoopdx.ini` file in the current directory or pass `--app /path/to/Psychonauts.app` if your game is installed outside `/Applications`.

---

## Alternative: Windows Copy via Whisky / CrossOver / Wine

If you only have the Windows copy of *Psychonauts*, you can still play on macOS using `psycoopdx-win32-x86.zip`:
1. Drop `dinput8.dll` and `psycoopdx.ini` next to `Psychonauts.exe` in your bottle.
2. Add a Wine DLL override for `dinput8` set to **`native, builtin`** (or launch with `WINEDLLOVERRIDES="dinput8=n,b"`).

### Firewall & Online Crossplay
- Allow **UDP `27777`** (gameplay) and **UDP `27778`** (LAN discovery) in macOS Firewall if hosting.
- For online play across different networks without port forwarding, install [Tailscale](https://tailscale.com) on both Macs/PCs and connect using the host's Tailscale IP or Invite Code.
