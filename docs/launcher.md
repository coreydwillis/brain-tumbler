# Using the Launcher

`psycoopdx` (`v1.7.0`) ships native GUI launchers for all three platforms:
- **Windows:** Native Fluent desktop app installed via `PsyCoopDX_<version>_Windows_Setup.exe` that stages `dinput8.dll` automatically.
- **Linux:** GTK4 / libadwaita app distributed as Flatpak (`io.github.coreydwillis.PsyCoopDX`), `.deb` (Ubuntu/Debian/Mint), and `.pkg.tar.zst` (Arch Linux).
- **macOS:** Native SwiftUI app bundle (`psycoopdx.app` inside `.dmg`) with built-in updater and `⌥+2`..`⌥+⌫` Option hotkeys.

**Opening PsyCoopDX now starts the game on its own multiplayer menu.** See [Starting PsyCoopDX](in-game-menu.md#starting-psycoopdx). This window opens with `--launcher`, for a join from Discord or an invite, and when the game can't be started.

## Tabs & Views

The launcher opens directly on **Join Game** so you can jump into a lobby right away, followed by **Host Game**, **Your Profile**, and **Controls & Guide**.

### 1. Join Game

- **Online** opens by default. Paste a room code or invite and select **Join & Launch**, or browse **Public Online Lobbies**. The list updates every 5 seconds while it's open, or every 15 while another window is in front.
- **Local** shows lobbies discovered on your network. You can also paste an invite or enter an IP address and port.
- Locked lobbies prompt for a password. Expand **Lobby Password** under the invite to supply one before joining. **Advanced** on the Online tab contains custom PsyNet and local relay tools.
- **Edit Profile** changes the display name and playable character used for joining or hosting.

### 2. Host Game
- **Connection Mode Picker:**
  1. **Online (PsyNet) (Default):** Registers your room on the community PsyNet 2 directory, generates a short room code (for example `CAMP-571`), hides raw IP/UDP port fields, and supports Public / Private listing plus optional lobby passwords.
  2. **LAN / Direct IP:** Broadcasts on local Wi-Fi (`UDP 27778`) and displays your `PSY-XXXX-XXXX-XXXX` invite code and UDP port (`27777`) for local network, Tailscale, or port-forwarded UDP sessions.
  - **Advanced: Custom Server & Local Relay:** Expand to use a self-hosted PsyNet 2 directory or launch a local `psycoop_relay` process.
- **Dynamic Share Card:** Updates at the top of Host Game with 1-click **Copy Code** for your short room code (`CAMP-571`), full online invite, or `PSY-...` LAN/Direct IP code.
- **Always-On Host Mode (Dedicated Lobby):** Toggle to run a 24/7 lobby from a spare PC. Enables drop-in/drop-out play, automatic party mode rotation (`/playlist`), and player voting (`/vote <mode>`, `/vote rule <rule>`). See [Host Admin Guide](server-admin-guide.md#always-on-dedicated-host-mode) for details.
- **Gamemode, Starting World & Server Rules:** Pick any of the **15 built-in modes** (`Co-op Campaign`, `Free-Roam Hangout`, `Psychic Battle Royale`, `Hide & Seek`, `Psychic Tag`, `Figment Hunt`, `King of the Mind`, `Mental Race`, `Censor Infection`, `Boss Rush`, `Psychic Crown`, `Floor Is Lava`, `Psychic Freeze Tag`, `Psychic Hot Potato`, or `Psychic Bounty Hunt`), Co-op Save Slots 1-3, Gated vs Free-Roam progression, Unlock All Powers/Items, Peaceful Mode (`Enemies Attack`), Player Collision, Friendly Fire, Co-op Revive, Shared Healing, Enemy Difficulty Scaling, Gravity, Player Speed, Character Scale (50%-175%), and One-Hit KO Challenge.
- **Lobby Password (Optional):** Protected with salted SHA-256 hashing before transmission; plaintext passwords are never saved to `psycoopdx.ini` or broadcast in server lists.

### 3. Your Profile
- **Player Name & Playable Character:** Set your name and choose from **100 playable characters** with search. Portraits are made from your own game files the first time.
- **Game Directory & HUD Preferences:** Configure your *Psychonauts* install path if auto-detection needs an override, toggle Psychic Compass Radar (`show_radar`) and Compact HUD (`compact_hud`), and turn off **Keep my IP private from other players** if you want faster direct connections. It's on by default, so online games go through the PsyNet server.

### 4. Controls & Guide
- Built-in reference for all multiplayer hotkeys (`F2` MP Menu, `F3`/`/` Chat, `F9` Roster with `Tab` kept on native Stats, `B` Emote Wheel, `E` Hub/World Portals, and live `Escape` menu) plus common chat commands.

### Player and Server Names
All launchers check player names, server names, and room codes locally. They refresh the [shared English list](https://raw.githubusercontent.com/coreydwillis/psycoopdx/main/moderation/blocked-names.txt) weekly and fall back to the bundled list offline. Names are never sent to the list provider. Matching uses whole words, phrases, and common digit substitutions.

Edit `moderation/blocked-names.txt` (one lowercase word or phrase per line, keep the header), then run `python scripts/sync_names.py` before committing. CI checks every copy. Hosts enforce the bundled list on joining players. PsyNet 2 servers have their own list (see the [psynet-server admin guide](https://github.com/coreydwillis/psynet-server/blob/main/docs/admin-guide.md)).

### Psychonauts Launcher Fixes & Settings Sync
If [Psychonauts Launcher](https://github.com/coreydwillis/psychonauts-launcher) is installed on the same system, `psycoopdx` automatically reads its `config.json` (preferring the most recently modified native or Flatpak config on Linux) and keeps your fixes active during multiplayer (displaying a **Launcher Fixes Synced** badge):
- **All Platforms:** Inherits your configured game directory, custom `extra_args`, and profile `.ini` fixes (`uninvert_camera`, `disable_smart_camera`, and `fix_controller_spin` right-stick mapping).
- **Linux:** Respects `use_gamescope`, your `DisplaySettings.ini` resolution & fullscreen flag, `video_driver` (`SDL_VIDEODRIVER`), `linux_audio_driver` (`SDL_AUDIODRIVER`), and `linux_use_system_openal` (`ALSOFT_CONF` with `sources = 1024`).
- **macOS:** Applies `macos_disable_retina_hidpi` (`SDL_VIDEO_HIGHDPI_DISABLED=1`) and `macos_disable_steam_overlay` (`SteamNoOverlayUIDrawing=1` while preserving `DYLD_INSERT_LIBRARIES` for multiplayer).
- **Windows:** Applies `windows_high_dpi_fix` (`HIGHDPIAWARE`), `windows_compat_mode` (`WINXPSP3`), and `windows_limit_cpu_cores` (2-core CPU affinity).

### Host Quit & Disconnect Handling
- When the Host exits or leaves via `F12` (`⌥⌫` on macOS), all connected clients are notified immediately (`PeerDisconnect`), remote puppets despawn, an alert sound plays, and clients return to the Main Menu (`STMU`).
- If a Host crashes or drops off the network unexpectedly, clients display a red **Host Connection Lost - Reconnecting...** countdown banner for 8 seconds before returning to the Main Menu.

---

## `psycoopdx.ini` Reference

All three platform adapters read `psycoopdx.ini` from the game directory (overridable via `PSYCOOP_*` environment variables; `PSYCOOP_PASSWORD` is passed strictly via environment variable so plaintext passwords are never written to disk):

```ini
[psycoopdx]
mode = host              ; host | client | menu (pick in the game's main menu) | standby
host = 127.0.0.1         ; Host IP (used when mode = client in LAN / Direct IP mode)
port = 27777             ; UDP lobby port
name = Raz               ; Display name
character = raz          ; Any of the 100 playable character IDs (raz, lili, dogen, sasha, milla, ford, crispin, kochamara, ...)
gamemode = coop          ; coop | freeroam | battle_royale | hide_and_seek | tag | figment_hunt | king_of_the_mind | mental_race | infection | boss_rush | keep_away | floor_is_lava | freeze_tag | hot_potato | bounty_hunt
dedicated_host = false   ; true = Always-On Host Mode (Dedicated Lobby) with auto-rotating playlist & /vote
enemies_attack = true    ; true = normal enemy/boss AI | false = Peaceful Mode (default in freeroam)
skip_intro = true        ; Skip opening logos & title menus
keep_cutscenes = false   ; false = Open-World | true = Story Co-op
start_level = CAMA       ; Any of the 48 playable level codes (CAMA, CAGP, CAKC, CASA, MMI1, BVES, NIMP, MIFL, ...)
relay_host =             ; Optional custom PsyNet 2 directory hostname/IP (leave blank for community default)
relay_port = 27779       ; PsyNet 2 directory UDP port
room_code =              ; Online room code (e.g. CAMP-571)
server_name =            ; Optional public server browser title
public_listing = true    ; true = listed in Public Online Lobbies | false = unlisted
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
