# Using the Launcher

`psycoopdx` ships native GUI launchers for all three platforms:
- **Linux:** GTK4 / libadwaita Flatpak (`io.github.coreydwillis.PsyCoopDX`) with built-in update installation and automatic close & relaunch.
- **macOS:** Native SwiftUI app bundle (`psycoopdx.app` inside `.dmg`) with built-in updater & auto-relaunch and `⌥+2`..`⌥+⌫` Option hotkeys.
- **Windows:** PowerShell WinForms GUI launcher (`PsyCoopDX-Launcher.bat`) that stages `dinput8.dll` automatically.

## Tabs & Views

### Host Lobby
- **How Are You Playing? (3-Mode Connection Picker):** Pick your exact setup upfront so you only see the fields you need:
  1. **Same Wi-Fi / LAN (Default):** Zero setup. Friends on your local network see your lobby automatically under Join Lobby, and any old online relay settings are ignored.
  2. **Online - Tailscale / Direct IP:** Shows your shareable `PSY-XXXX-XXXX-XXXX` Invite Code and UDP port for private games over Tailscale, ZeroTier, or port-forwarded UDP.
  3. **Online Relay (PsyNet):** Reveals the Online Play section with **PsyNet Relay Server (`hostname:27779`)**, a one-click **Test** button (measuring live ping, dedicated server name & active room count), an auto-generated **Room Code** with a **Generate** button (e.g. `CAMP-482`), **Public / Private** browser toggle, **Server Name**, and a **Dedicated Relay Server** helper for Docker / Fly.io / `./psycoop_relay 27779`.
- **Dynamic Share Card:** Automatically updates at the top of Host Lobby to show your LAN address, `PSY-...` Direct Invite Code, or a **1-Step Online Invite** (`CAMP-482@relay.example.com:27779`) with 1-click Copy.
- **Player Name & Playable Character:** Set once in **Your Profile** across all **60 playable characters** (with instant search filtering and local runtime character portraits), each with authentic character-specific action sounds, animations, radial wheel emotes, and spawn voice lines.
- **Gamemode, Starting World & Server Rules:** Pick any of the **15 built-in modes** (`Co-op Campaign`, `Free-Roam Hangout`, `Psychic Battle Royale`, `Hide & Seek`, `Psychic Tag`, `Figment Hunt`, `King of the Mind`, `Mental Race`, `Censor Infection`, `Boss Rush`, `Psychic Crown`, `Floor Is Lava`, `Psychic Freeze Tag`, `Psychic Hot Potato`, or `Psychic Bounty Hunt`), customize Co-op Save Slots 1-3, Gated vs Free-Roam progression, Unlock All Powers/Items, Peaceful Mode (`Enemies Attack`), Player Collision, Friendly Fire, Co-op Revive, Shared Healing, Enemy Difficulty Scaling, Gravity, Player Speed, Character Scale (50%-175%), and One-Hit KO Challenge.
- **Lobby Password (Optional):** Protected with salted SHA-256 hashing before UDP transmission; plaintext passwords are never saved to `psycoopdx.ini` or broadcast in server lists.

### Join Lobby & Online Server Browser
- **Your Player Profile:** Always visible at the top so your Player Name and Playable Character clearly apply to LAN, Online Browser, and Direct Code joins.
- **3-Way Join Switcher:**
  1. **Same Wi-Fi / LAN:** Automatically discovers lobbies on your Wi-Fi / LAN over UDP `27778` (deduplicated across multi-NIC hosts) with one-click **Join**.
  2. **Online Server Browser (PsyNet):** Enter a `psycoop_relay` server (`hostname:27779`), click **Test** or **Refresh** (`PSYRELAY1|PING` / `PSYRELAY1|LIST`), and browse public servers with live latency status, search filtering, player counts, world codes, gamemodes, and password prompts for locked rooms.
  3. **Invite / Room Code:** Single smart input with live target detection that automatically recognizes **1-Step Online Invites** (`CAMP-482@host:27779` or `psycoop://host:27779/CAMP-482`), `PSY-XXXX-XXXX-XXXX` Invite Codes, `IP:Port`, bare IPv4 addresses, and PsyNet Room Codes.

### Player and server names
All launchers check player names, server names and room codes locally. They refresh the [shared English list](https://raw.githubusercontent.com/coreydwillis/psycoopdx/main/moderation/blocked-names.txt) weekly and fall back to the bundled list offline. Names are never sent to the list provider. Matching uses whole words, phrases and common digit substitutions. It cannot detect all spellings or languages.

Edit `moderation/blocked-names.txt` (one lowercase word or phrase per line, keep the header), then run **python scripts/sync_names.py** before committing. CI checks every copy. Hosts enforce the bundled list on joining players. The relay checks registrations with its bundled copy by default. Operators can replace that copy at startup with a reviewed local file.

    curl -fsSL https://raw.githubusercontent.com/coreydwillis/psycoopdx/main/moderation/blocked-names.txt -o names.txt
    psycoop_relay --port 27779 --blocklist names.txt

### Psychonauts Launcher Fixes & Settings Sync
If [Psychonauts Launcher](https://github.com/coreydwillis/psychonauts-launcher) is installed on the same system, `psycoopdx` automatically reads its `config.json` (preferring the most recently modified native or Flatpak config on Linux) and keeps your modernization fixes active during multiplayer (displaying a **Launcher Fixes Synced** badge in the launcher):
- **All Platforms:** Inherits your configured game directory, custom `extra_args`, and profile `.ini` fixes (`uninvert_camera`, `disable_smart_camera`, and `fix_controller_spin` right-stick mapping).
- **Linux:** Respects `use_gamescope`, your `DisplaySettings.ini` resolution & fullscreen flag, `video_driver` (`SDL_VIDEODRIVER`), `linux_audio_driver` (`SDL_AUDIODRIVER`), and `linux_use_system_openal` (`ALSOFT_CONF` with `sources = 1024`).
- **macOS:** Applies `macos_disable_retina_hidpi` (`SDL_VIDEO_HIGHDPI_DISABLED=1`) and `macos_disable_steam_overlay` (`SteamNoOverlayUIDrawing=1` while preserving `DYLD_INSERT_LIBRARIES` for multiplayer).
- **Windows:** Applies `windows_high_dpi_fix` (`HIGHDPIAWARE`), `windows_compat_mode` (`WINXPSP3`), and `windows_limit_cpu_cores` (2-core CPU affinity).

### Host Quit & Disconnect Handling
- When the Host exits cleanly or leaves via `F12` (`⌥⌫` on macOS), all connected clients are notified immediately (`PeerDisconnect`), remote puppets despawn, an alert sound plays, and clients return cleanly to the Main Menu (`STMU`).
- If a Host crashes or drops off the network unexpectedly, clients display a red **Host Connection Lost - Reconnecting...** countdown banner for 8 seconds before returning cleanly to the Main Menu.

---

## `psycoopdx.ini` Reference

All three platform adapters read `psycoopdx.ini` from the game directory (overridable via `PSYCOOP_*` environment variables; `PSYCOOP_PASSWORD` is passed strictly via environment variable so plaintext passwords are never written to disk):

```ini
[psycoopdx]
mode = host              ; host | client | standby
host = 127.0.0.1         ; Host IP (used when mode = client)
port = 27777             ; UDP lobby port
name = Raz               ; Display name
character = raz          ; Any of the 60 playable character IDs (raz, lili, dogen, sasha, milla, ford, crispin, kochamara, ...)
gamemode = coop          ; coop | freeroam | battle_royale | hide_and_seek | tag | figment_hunt | king_of_the_mind | mental_race | infection | boss_rush | keep_away | floor_is_lava | freeze_tag | hot_potato | bounty_hunt
enemies_attack = true    ; true = normal enemy/boss AI | false = Peaceful Mode (default in freeroam)
skip_intro = true        ; Skip opening logos & title menus
keep_cutscenes = false   ; false = Open-World | true = Story Co-op
start_level = CAMA       ; Any of the 48 playable level codes (CAMA, CAGP, CAKC, CASA, MMI1, BVES, NIMP, MIFL, ...)
relay_host =             ; Optional PsyNet relay hostname/IP
relay_port = 27779       ; PsyNet relay UDP port
room_code =              ; Online room code
server_name =            ; Optional public server browser title
public_listing = true       ; true = listed in Online Server Browser | false = unlisted
unlock_all_powers = false   ; true = unlock all 8 PSI abilities for everyone in the server
unlock_all_items = false    ; true = unlock all key inventory items & Collective Unconscious doors
player_collision = false    ; true = solid player-to-player collision
friendly_fire = false       ; true = allow melee & PSI PvP damage
enemy_damage_pct = 100      ; 50..400 enemy/boss damage scaling %
enemy_health_pct = 100      ; 50..500 enemy/boss health scaling %
enemy_speed_pct = 100       ; 50..250 enemy/boss speed scaling %
gravity_pct = 100           ; 25..200 server gravity % (50 = Moon Gravity)
player_speed_pct = 100      ; 50..250 server movement speed % (150 = Turbo)
player_scale_pct = 100      ; 50..175 server character scale % (55 = Tiny, 165 = Giant)
one_hit_ko = false          ; true = One-Hit KO hardcore modifier
coop_revive = true          ; true = Co-op Psychic Revive stasis
shared_healing = true       ; true = Shared Co-op Healing
show_radar = true           ; true = show Psychic Compass Radar HUD (/radar)
compact_hud = false         ; true = Compact HUD layout (/compacthud)
```
