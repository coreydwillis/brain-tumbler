# Troubleshooting

## Public Online Lobbies Don't Load or Room Shows "Not Found"
- Make sure both players are running the same version of psycoopdx, from the [latest release](https://github.com/coreydwillis/psycoopdx/releases/latest).
- Confirm outbound UDP traffic on port `27779` (PsyNet 2) and port `3478` (STUN) is not blocked by your firewall or network.
- Make sure the Host has clicked **Host & Launch** and is in-game before friends try to join the room code (e.g. `CAMP-571`).
- If you are connecting to a self-hosted PsyNet 2 server instead of the community directory, expand **Advanced: Custom Server & Local Relay** in the launcher and verify the server address (`hostname:27779`). You can also test reachability with [`check_psynet.py`](https://github.com/coreydwillis/psynet-server/blob/main/scripts/check_psynet.py).
- If direct connections fail behind a strict router, turn on **Keep my IP private from other players** in **Your Profile**. It's on by default, and sends online games through the PsyNet server.

## LAN Lobbies Don't Appear in "Join Game"
- Switch the connection mode on **Join Game** to **LAN / Direct IP**.
- Make sure both machines are on the same local network/subnet (not isolated guest Wi-Fi).
- Allow **UDP port `27778`** (LAN discovery) and **UDP port `27777`** (game traffic) in your firewall:
  - **Linux (firewalld / Bazzite / Fedora):**
    ```bash
    sudo firewall-cmd --add-port=27777-27778/udp
    ```
  - **Windows:** Allow *Psychonauts* through Windows Defender Firewall for Private networks.
- If LAN broadcast is blocked on your router, copy the Host's **Invite Code** (`PSY-...`) or IP address and paste it into the **Join Game** code input.

## Windows SmartScreen or Antivirus Blocking `dinput8.dll`
- When running `PsyCoopDX_<version>_Windows_Setup.exe` for the first time, click **More info -> Run anyway** if SmartScreen prompts.
- If Windows Defender quarantines `dinput8.dll` (a common false positive for DLL proxies), add your *Psychonauts* folder to Windows Security exclusions and relaunch the PsyCoopDX app to re-stage `dinput8.dll`.
- If *Psychonauts* is installed inside a read-only `Program Files (x86)` folder and the launcher reports a permissions error writing `psycoopdx.ini`, run **PsyCoopDX** as administrator or move the game to a user-writable folder.

## macOS Gatekeeper ("Unidentified Developer")
Because `psycoopdx.app` is signed ad hoc (not Apple-notarized), macOS blocks it on first launch:
- Go to **System Settings -> Privacy & Security**, scroll down, and click **Open Anyway**.
- If using the CLI tarball (`psycoopdx-macos-x86_64.tar.gz`), remove quarantine once with:
  ```bash
  xattr -dr com.apple.quarantine ./psycoopdx-macos-x86_64
  ```

## macOS (Whisky / CrossOver / Wine) Doesn't Load `dinput8.dll`
Wine defaults to its built-in `dinput8` unless overridden:
- In **Whisky / CrossOver**, open Wine Configuration -> Libraries -> add `dinput8` -> set to **`native, builtin`**.
- From Terminal, launch with `WINEDLLOVERRIDES="dinput8=n,b" wine Psychonauts.exe`.

## Native Linux `Psychonauts` Won't Start
The GOG Linux release is a 32-bit x86 binary. Make sure 32-bit compatibility libraries (`glibc.i686`, `libstdc++.i686`, 32-bit OpenGL/Mesa drivers) are installed on your distribution (Bazzite, SteamOS, and the `.deb` / `.pkg.tar.zst` / Flatpak packages handle or document these dependencies).

## Linux Flatpak Setup & Custom Game Folders
- Make sure Flathub is configured so Flatpak can pull `org.gnome.Platform//50`, `org.freedesktop.Platform.Compat.i386//25.08`, and `org.freedesktop.Platform.GL32.default//25.08`.
- If your *Psychonauts* install is on an external drive or non-standard folder, grant Flatpak access or select it in **Your Profile -> Psychonauts Game Directory**.

## Reporting a Bug
Open an issue on [GitHub Issues](https://github.com/coreydwillis/psycoopdx/issues/new/choose) using the **Bug report** template and include your platform, game edition (GOG/Steam), `psycoopdx` version, and terminal/log output.
