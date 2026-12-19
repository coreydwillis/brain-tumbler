# Troubleshooting

## LAN Lobbies Don't Appear in "Join Game"
- Make sure both machines are on the same local network/subnet (not isolated guest Wi-Fi).
- Allow **UDP port `27778`** (LAN discovery) and **UDP port `27777`** (game traffic) in your firewall:
  - **Linux (firewalld / Bazzite / Fedora):**
    ```bash
    sudo firewall-cmd --add-port=27777-27778/udp
    ```
  - **Windows:** Allow *Psychonauts* through Windows Defender Firewall for Private networks.
- If LAN broadcast is blocked on your router, copy the Host's **Invite Code** (`PSY-...`) and paste it directly into **Join by Invite Code or IP**.

## macOS (Whisky / CrossOver / Wine) Doesn't Load `dinput8.dll`
Wine defaults to its built-in `dinput8` unless overridden:
- In **Whisky / CrossOver**, open Wine Configuration -> Libraries -> add `dinput8` -> set to **`native, builtin`**.
- From Terminal, launch with `WINEDLLOVERRIDES="dinput8=n,b" wine Psychonauts.exe`.

## Native Linux `Psychonauts` Won't Start
The GOG Linux release is a 32-bit x86 binary. Make sure 32-bit compatibility libraries (`glibc.i686`, `libstdc++.i686`, 32-bit OpenGL/Mesa drivers) are installed on your distribution (Bazzite and SteamOS include these out of the box).

## macOS Gatekeeper ("Unidentified Developer")
Because `psycoopdx.app` is signed ad hoc (not Apple-notarized), macOS blocks it on first launch:
- Go to **System Settings -> Privacy & Security**, scroll down, and click **Open Anyway**.
- If using the CLI tarball (`psycoopdx-macos-x86_64.tar.gz`), remove quarantine once with:
  ```bash
  xattr -dr com.apple.quarantine ./psycoopdx-macos-x86_64
  ```

## Windows SmartScreen or Antivirus Blocking `dinput8.dll`
- When launching `PsyCoopDX-Launcher.bat` for the first time, click **More info -> Run anyway** on the SmartScreen prompt.
- If Windows Defender quarantines `dinput8.dll` (a common false positive for DLL injectors), add your *Psychonauts* folder to Windows Security exclusions and re-extract `dinput8.dll`.
- If *Psychonauts* is installed inside a read-only `Program Files (x86)` folder and the launcher reports a permissions error writing `psycoopdx.ini`, right-click `PsyCoopDX-Launcher.bat` and choose **Run as administrator** (or move the game to a user-writable folder).

## Linux Flatpak Setup & Custom Game Folders
- Make sure Flathub is configured so Flatpak can pull `org.gnome.Platform//50`, `org.freedesktop.Platform.Compat.i386//25.08`, and `org.freedesktop.Platform.GL32.default//25.08`.
- If your *Psychonauts* install is on an external drive or non-standard folder, grant Flatpak access or select it in **Your Profile -> Psychonauts Game Directory**.

## PsyNet Online Relay Shows "Room Not Found" or "Unreachable"
- Verify the relay server allows **UDP port `27779`** and click **Test** in the launcher to confirm connectivity and ping.
- Make sure the Host has clicked **Host & Launch** and is in-game before friends try to join the room code.

## Reporting a Bug
Open an issue on [GitHub Issues](https://github.com/coreydwillis/psycoopdx/issues/new/choose) using the **Bug report** template and include your platform, game edition (GOG/Steam), `psycoopdx` version, and terminal output.
