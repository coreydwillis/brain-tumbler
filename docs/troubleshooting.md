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

## Reporting a Bug
Open an issue on [GitHub Issues](https://github.com/coreydwillis/psycoopdx/issues/new/choose) using the **Bug report** template and include your platform, game edition (GOG/Steam), `psycoopdx` version, and terminal output.
