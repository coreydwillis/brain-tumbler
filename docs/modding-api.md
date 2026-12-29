# Lua 5.4 Modding API (Brain Tumbler)

Brain Tumbler embeds a **sandboxed Lua 5.4.7** runtime inside `brain_tumbler_core` (compiled with hidden symbol visibility so it never conflicts with *Psychonauts*' legacy Lua 4.0 engine). Community mods follow the `sm64coopdx` pattern and work identically across **Linux, macOS, and Windows**.

## Mod packs

See [Mod pack authoring](mod-packs.md) for the offline validator and exporter.

## Installing Community Mods

Drop any `<mod-name>/main.lua` folder or standalone `<mod-name>.lua` file into your platform's mods directory (or override the path via `BRAIN_TUMBLER_MODS_DIR`):

- **Linux:** `~/.local/share/brain-tumbler-multiplayer/mods/`
- **macOS:** `~/Library/Application Support/BrainTumblerMultiplayer/mods/`
- **Windows:** `<Psychonauts folder>\brain_tumbler_mods\`

In-game, press **`F3`** (or **`⌥3`** / **`/`**) and type:
- `/mods` - List all loaded Lua 5.4 mods and custom slash commands
- `/reloadmods` - Hot-reload all mods from disk live without restarting *Psychonauts*

The [`mods/` folder](https://github.com/coreydwillis/brain-tumbler/tree/main/mods) has examples to copy. The Windows version installs them for you.

- `psychic-greeter`, `party-announcer` and `character-select`: hooks and chat commands
- `hide-and-seek`: Sardines, a game mode where everyone who finds the hider hides with them
- `red-light-green-light`: a game mode where you run on green and freeze on red

## Metadata Headers

Place optional comment headers at the top of your `main.lua`:

```lua
-- name: Psychic Greeter & Dice Roller
-- description: Adds /roll, /where, and welcome greetings
-- version: 1.0.0
-- requires: Brain Tumbler 2
-- incompatible: gamemode
```

## Global Sync Tables & Network State

- **`gGlobalSyncTable.<key>`** - Replicated Host-to-Clients key-value store supporting `boolean`, `integer`, `number`, `string`, and `nil`.
- **`gPlayerSyncTable[idx].<key>`** - Per-player (`0..15`) replicated key-value store. The host can write anyone's. A guest can write only their own, and only values the game uses for guests or that a mod has allowed with `psy_allow_guest_value`.
- **`psy_allow_guest_value(key)`** - Lets guests set this value for themselves. Call it while the mod loads, on the host and the guests, so guests need the mod too. Returns `false` for the host's own values, such as `score`, and after 64 values.
- Mods can read but not write the round's own keys: `gamemode`, `roundState`, `roundNumber`, `timer`, `winner`, `arenaLevel`, `modeName`, `customModes`, `matchWins`, `matchChampion`, `winnerSlots`, `ghostsBack` and `hostStarts`. During a built-in mode's round they also can't write `isSeeker` or `isCaught`. To run your own rounds, [add a game mode](#game-modes).
- **`gNetworkPlayers[idx]`** - Read-only table for player slot `0..15` with fields:
  - `.connected`, `.playing` (false for a dedicated server, which fills a slot but doesn't play), `.name`, `.level`, `.character` (numeric ID), `.characterName` (short name), `.isServerHost`, `.isAreaHost`, `.pingMs`, `.x`, `.y`, `.z`, `.yaw`, `.hp`, `.globalIndex`.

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

## Mod metadata

The first 24 lines may include `name`, `description`, `version`, `requires`, and
`incompatible` comments. Requirements and incompatibilities are author-supplied
text for players. They are not automatically installed or enforced. In game,
`/mods` lists mod names, IDs and versions. Use `/mods <id>` to see the details.
For additional pages, use `/mods <id> --page <number>` or `/mods --page <number>` for the list.

## Game Modes

`register_mode` adds a game mode. It shows up in **Host a Game**, the `F2` mode list, `/mode <id>` and `/vote <id>`, and gets a timer, scoreboard, results and matches like the built-in ones. The mod runs on the host only, so other players don't need it.

```lua
-- name: Coin Rush
register_mode({
    id = "coin_rush",             -- a-z, 0-9 and _, up to 24 characters
    name = "Coin Rush",           -- up to 32 characters
    description = "First to 100 points wins.",
    round_time = 120,             -- seconds, 10 to 1800, or 0 for no limit (default 180)
    score_goal = 100,             -- ends the round when someone reaches it (default none)
    min_players = 2,              -- default 2
    on_start = function() psy_set_mode_text("GO!") end,
    on_tick = function(dt) end,   -- every frame of a round, dt in seconds
    on_touch = function(a, b) end, -- called both ways round when two players meet
    on_end = function() end,
})
```

Call it while the mod loads, not from a hook. If a callback has an error, the round stops and everyone is told.

These work on the host during the mode's round:

- `psy_add_score(player, points)`: points can be negative
- `psy_set_role(player, role)`: `"it"`, `"out"` or `"none"`. It shows in the HUD and scoreboard.
- `psy_set_mode_text(text)`: a short line beside the timer, for everyone
- `psy_set_mode_text(text, player)`: a banner for one player. Use `""` to clear it.
- `psy_end_round(winner)`: a player number, or a name such as `"HIDERS"`. With nothing, the top score wins.

These work any time:

- `psy_time_left()`: seconds left in the round
- `psy_in_round(player)`: whether the player is in the arena, has loaded, and isn't out

Players take a few seconds to load when a round starts in another level, so check `psy_in_round` before you judge anyone's position.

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
- `psy_character_count()` / `psy_gamemode_count()` / `psy_merit_count()` -> returns `100`, `14`, and `10` respectively
- `psy_map_spots()` -> a list of good places on the current map, as `{x, y, z}` tables: the ones the host saved with `/markspot`, or up to 10 found around the map's collectibles. Empty in menus and while a level loads.
- `psy_get_merit_count([player_idx])` -> returns the number of Psychic Merit Badges unlocked by a player (defaults to local player)
- `psy_award_merit(player_idx, merit_slug)` -> awards a Psychic Merit Badge (e.g. `"crown_thief"`, `"camp_legend"`) and returns `boolean` (the host can award any player; a guest can award themselves `camp_legend` and `psychic_medic`)

## Original game limits for mods

The Windows executable has a few unchecked limits that matter when replacing game assets or spawning entities. These findings come from the decompilation and have not been verified in a live game.

- **Sound banks (OB-009)** Use a bank name already present in the game's 102-entry table. An unknown name can make the game read past the table. Replacing a bank also requires a compatible bank format.
- **Invisibility (OB-013)** The game reserves ten simultaneous invisible entities. Account for entities already made invisible by the game and avoid adding an eleventh until one expires.
- **Shaders (OB-045)** Keep each shader file below 16,000 bytes. The original loader copies into a 16,384-byte stack buffer without checking the file size.

See the [original bug investigation](https://github.com/coreydwillis/psychonauts-decomp/blob/main/docs/original-bugs.md) for the code paths and proposed engine fixes.

## Security Sandbox

To keep multiplayer lobbies safe when sharing community mods:
- `io`, `os`, `package`, `debug`, `dofile`, `loadfile`, `load`, and `collectgarbage` are completely disabled and never compiled into the embedded Lua 5.4 runtime.
- Precompiled binary Lua bytecode is rejected (`text`-only loader).
- Every mod load and hook callback runs under a **200,000 VM instruction budget** so infinite loops abort without freezing the game. Catching the error with `pcall` doesn't help, because every further instruction raises it again. A mod that hits the limit 3 times is turned off until `/reloadmods`.
- `setmetatable` refuses a `__gc` field, and there are no coroutines, because both would get around that limit.
- A mod can use up to 64 MB of memory, and 16 game modes can be loaded at once.
- Symlinks and mod files larger than 256 KB are skipped.
