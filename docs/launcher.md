# Using the Launcher

The `psycoopdx` launcher (`io.github.coreydwillis.PsyCoopDX`) is a GTK4/libadwaita pre-launch lobby configurator that works standalone or as a `nebula-gog` companion (`--game-dir <path>`).

## Tabs

### Host Game
- **Shareable Invite Code:** Automatically detects your LAN IP and encodes `IP + UDP Port` into a `PSY-XXXX-XXXX-XXXX` invite code with a **Copy Code** button.
- **Your Player Name:** Displayed to other players in the lobby and chat.
- **UDP Port:** Default `27777`. Change this only if another service uses that port.
- **Playable Character:** Choose your starting character (`Raz`, `Lili`, `Dogen`, `Sasha Nein`, `Milla Vodello`, `Ford Cruller`, `Coach Oleander`, `Boyd Cooper`).
- **Gamemode:** Choose `Co-op Campaign`, `Hide & Seek`, or `Tag`.
- **Psychonauts Game Directory:** Auto-detects `~/Games/GOG/Psychonauts/game`, `~/GOG Games/Psychonauts/game`, and Steam paths, or uses `--game-dir` when launched from `nebula-gog`.

### Join Game
- **Live LAN Lobbies:** Listens on UDP port `27778` for active `psycoopdx` hosts on your local network and shows host name, gamemode, player count, and current level with a one-click **Join** button.
- **Join by Invite Code or IP:** Accepts either a `PSY-XXXX-XXXX-XXXX` invite code, `IP:Port` (e.g., `100.64.0.12:27777`), or a bare IPv4 address (defaults to port `27777`).

### How to Play
Quick built-in reference for LAN play, Tailscale online play, Linux ↔ macOS ↔ Windows crossplay, and chat commands.

---

## `psycoopdx.ini` Reference

Both the Linux adapter and the Windows/macOS `dinput8.dll` proxy read `psycoopdx.ini` from the game directory (overridable via `PSYCOOP_*` environment variables):

```ini
[psycoopdx]
mode = host          ; host | client | standby
host = 127.0.0.1     ; Host IP (used when mode = client)
port = 27777         ; UDP lobby port
name = Raz           ; Display name
character = raz      ; raz | lili | dogen | sasha | milla | ford | oleander | boyd
gamemode = coop      ; coop | hide_and_seek | tag
```
