# Lua 5.4 Modding API (`psycoopdx`)

`psycoopdx` embeds a **sandboxed Lua 5.4.7** runtime inside `psycoopdx_core` (compiled with hidden symbol visibility so it never conflicts with *Psychonauts*' legacy Lua 4.0 engine). Community mods follow the `sm64coopdx` pattern and work identically across **Linux, macOS, and Windows**.

## Installing Community Mods

Drop any `<mod-name>/main.lua` folder or standalone `<mod-name>.lua` file into your platform's mods directory (or override the path via `PSYCOOP_MODS_DIR`):

- **Linux:** `~/.local/share/psycoopdx/mods/`
- **macOS:** `~/Library/Application Support/PsyCoopDX/mods/`
- **Windows:** `<Psychonauts folder>\psycoopdx_mods\`

In-game, press **`F3`** (or **`⌥3`** / **`/`**) and type:
- `/mods` - List all loaded Lua 5.4 mods and custom slash commands
- `/reloadmods` - Hot-reload all mods from disk live without restarting *Psychonauts*

Ready-to-use examples are bundled under `mods/` (including `mods/psychic-greeter/main.lua`, `mods/party-announcer/main.lua`, `mods/hide-and-seek/main.lua`, and `mods/character-select/main.lua`).

## Metadata Headers

Place optional comment headers at the top of your `main.lua`:

```lua
-- name: Psychic Greeter & Dice Roller
-- description: Adds /roll, /where, and welcome greetings
-- incompatible: gamemode
```

## Global Sync Tables & Network State

- **`gGlobalSyncTable.<key>`** - Replicated Host-to-Clients key-value store supporting `boolean`, `integer`, `number`, `string`, and `nil`.
- **`gPlayerSyncTable[idx].<key>`** - Per-player (`0..15`) replicated key-value store.
- **`gNetworkPlayers[idx]`** - Read-only table for player slot `0..15` with fields:
  - `.connected`, `.name`, `.level`, `.character` (numeric ID), `.characterName` (short name), `.isServerHost`, `.isAreaHost`, `.pingMs`, `.x`, `.y`, `.z`, `.yaw`, `.hp`, `.globalIndex`.

## Hooks

Register event callbacks with `hook_event(hookId, fn)`:

- `HOOK_UPDATE` (`function()`) - Called at 30 Hz while connected
- `HOOK_ON_PLAYER_CONNECTED` (`function(playerIndex)`)
- `HOOK_ON_PLAYER_DISCONNECTED` (`function(playerIndex)`)
- `HOOK_ON_LEVEL_INIT` (`function(levelCode)`)
- `HOOK_ON_CHAT_MESSAGE` (`function(playerIndex, text)`)
- `HOOK_ON_PLAYER_TOUCH` (`function(playerA, playerB)`) - Fired when two same-level players come within 120 cm
- `HOOK_ON_ROUND_END` (`function(winnerName)`) - Fired when any competitive round transitions to `Ended`

Register custom slash commands (automatically added to `TAB` autocomplete!) with:

```lua
hook_chat_command("roll", "Roll a psychic die", function(arg)
    psy_chat_broadcast("Rolled " .. tostring(tonumber(arg) or 20) .. "!")
    return true
end)
```

## Helper Functions

- `network_is_server()` -> `boolean`
- `network_local_index()` -> `integer` (`0..15`)
- `network_player_count()` -> `integer`
- `psy_chat_local(msg)` - Display a local HUD message
- `psy_chat_broadcast(msg)` - Broadcast a chat message to all players
- `psy_play_sound(cue)` - Play a native *Psychonauts* `CommonFX.icb` / `CommonVoice.icb` sound cue
- `psy_warp_level(levelCode)` - Warp all players to a level code (Host only)
- `psy_set_character(shortName)` - Switch the local playable character
- `psy_get_gamemode()` -> active gamemode string (`"coop"`, `"hide_and_seek"`, etc.)
- `psy_get_world_name(levelCode)` -> human-friendly world name (e.g. `"MMI1"` -> `"Milkman Conspiracy"`)
- `psy_is_all_powers()` -> `boolean` (whether Host enabled Unlock All PSI Powers)
- `psy_teleport(x, y, z)` -> `boolean` (teleports local player; automatically blocked during active competitive rounds)
- `psy_get_gravity()` / `psy_set_gravity(pct)` -> get or set server-wide gravity % (`25..200`, Host-only setter returns `boolean`)
- `psy_get_speed()` / `psy_set_speed(pct)` -> get or set server-wide player speed % (`50..250`, Host-only setter returns `boolean`)
- `psy_get_scale()` / `psy_set_scale(pct)` -> get or set server-wide character scale % (`50..175`, Host-only setter returns `boolean`)
- `psy_is_one_hit_ko()` / `psy_set_one_hit_ko(enabled)` -> get or toggle One-Hit KO Hardcore Mode (Host-only setter returns `boolean`)
- `psy_start_countdown(seconds)` -> trigger a synced `3..10s` Psychic Countdown (Host-only, returns `boolean`)
- `psy_character_count()` / `psy_gamemode_count()` / `psy_merit_count()` -> returns `60`, `15`, and `10` respectively
- `psy_get_merit_count([player_idx])` -> returns the number of Psychic Merit Badges unlocked by a player (defaults to local player)
- `psy_award_merit(player_idx, merit_slug)` -> awards a Psychic Merit Badge (e.g. `"bounty_hunter"`, `"camp_legend"`) and returns `boolean` (Host can award any player; clients can award local merits)

## Security Sandbox

To keep multiplayer lobbies safe when sharing community mods:
- `io`, `os`, `package`, `debug`, `dofile`, `loadfile`, `load`, and `collectgarbage` are completely disabled and never compiled into the embedded Lua 5.4 runtime.
- Precompiled binary Lua bytecode is rejected (`text`-only loader).
- Every mod load and hook callback runs under a **200,000 VM instruction budget** so infinite loops abort cleanly without freezing the game.
- Symlinks and mod files larger than 256 KB are skipped.
