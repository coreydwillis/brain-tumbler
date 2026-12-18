# Using the Launcher

`psycoopdx` ships native GUI launchers for all three platforms:
- **Linux:** GTK4 / libadwaita Flatpak (`io.github.coreydwillis.PsyCoopDX`) with built-in update installation and automatic close & relaunch.
- **macOS:** Native SwiftUI app bundle (`PsyCoopDX.app` inside `.dmg`) with built-in updater & auto-relaunch and `⌥+4`..`⌥+⌫` Option hotkeys.
- **Windows:** PowerShell WinForms GUI launcher (`PsyCoopDX-Launcher.bat`) that stages `dinput8.dll` automatically.

## Tabs & Views

### Host Lobby
- **Shareable Invite Code:** Automatically detects your LAN IP and encodes `IP + UDP Port` into a `PSY-XXXX-XXXX-XXXX` invite code with 1-click Copy.
- **Player Name & Playable Character:** Choose any of the **11 playable characters** (`Raz`, `Lili`, `Dogen`, `Sasha Nein`, `Milla Vodello`, `Ford Cruller`, `Coach Oleander`, `Boyd Cooper`, `Straitjacket Raz`, `Bobby Zilch`, `Censor`).
- **Gamemode & Starting World:** Pick `Co-op Campaign`, `Hide & Seek`, `Psychic Tag`, or `Figment Hunt`, and choose whether to skip opening logos/menus (`Start Directly in World`) or keep story cutscenes (`Story Co-op`).
- **Online Play (PsyNet Relay — Optional):**
  - **PsyNet Relay Server (`host:27779`):** Point to any `psycoop_relay` server for internet play without router port forwarding.
  - **Online Room Code & Public Server Name:** Customize your room code and server browser listing title.
  - **Lobby Password (Optional):** Protected with salted SHA-256 hashing before UDP transmission; plaintext passwords are never saved to `psycoopdx.ini` or broadcast in server lists.
  - **List Publicly in Online Server Browser:** Toggle off for unlisted private rooms (joinable by Room Code only).

### Join Lobby & Online Server Browser
- **Live LAN Lobbies:** Automatically discovers lobbies on your Wi-Fi / LAN over UDP `27778` (deduplicated across multi-NIC hosts) with one-click **Join**.
- **Online Server Browser (PsyNet):** Queries `psycoop_relay` (`PSYRELAY1|LIST`), displays public servers with live search filtering, player counts, world codes, gamemodes, and a lock icon for password-protected lobbies (prompting for the password on click).
- **Join by Invite Code or Direct IP:** Supports `PSY-XXXX-XXXX-XXXX` codes, `IP:Port`, bare IPv4 addresses, or PsyNet Room Codes.

### Community Offensive-Word Filter
To keep public lobbies family-friendly without storing offensive words in this repository, all launchers fetch and cache the community-maintained **LDNOOBW** list over HTTPS from `raw.githubusercontent.com` (refreshed weekly) and block offensive Player Names, Server Names, and Room Codes locally. Self-hosted `psycoop_relay` instances can also enforce any external newline-delimited word list via:

```bash
psycoop_relay --port 27779 --blocklist /path/to/external_wordlist.txt
```

### Host Quit & Disconnect Handling
- When the Host exits cleanly or leaves via `F12` (`⌥⌫` on macOS), all connected clients are notified immediately (`PeerDisconnect`), remote puppets despawn, an alert sound plays, and clients return cleanly to the Main Menu (`STMU`).
- If a Host crashes or drops off the network unexpectedly, clients display a red **Host Connection Lost — Reconnecting...** countdown banner for 8 seconds before returning cleanly to the Main Menu.

---

## `psycoopdx.ini` Reference

All three platform adapters read `psycoopdx.ini` from the game directory (overridable via `PSYCOOP_*` environment variables; `PSYCOOP_PASSWORD` is passed strictly via environment variable so plaintext passwords are never written to disk):

```ini
[psycoopdx]
mode = host              ; host | client | standby
host = 127.0.0.1         ; Host IP (used when mode = client)
port = 27777             ; UDP lobby port
name = Raz               ; Display name
character = raz          ; raz | lili | dogen | sasha | milla | ford | oleander | boyd | straitjacket | bobby | censor
gamemode = coop          ; coop | hide_and_seek | tag | figment_hunt
skip_intro = true        ; Skip opening logos & title menus
keep_cutscenes = false   ; false = Open-World | true = Story Co-op
start_level = CAMA       ; Starting level code (CAMA, CAGP, CAKC, CASA, MMI1, BVES, NIMP, MIFL)
relay_host =             ; Optional PsyNet relay hostname/IP
relay_port = 27779       ; PsyNet relay UDP port
room_code =              ; Online room code
server_name =            ; Optional public server browser title
public_listing = true    ; true = listed in Online Server Browser | false = unlisted
```
