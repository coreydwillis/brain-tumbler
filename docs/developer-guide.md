# Working on Brain Tumbler Without the Game

This is the map for changing Brain Tumbler when you can't run Psychonauts, for example when you only have this repository. It covers where things are, how a frame runs, and what you can and can't check. Some names in the C++ and Lua code still start with `psycoop`, from the multiplayer mod's old name.

Read [Game Internals](game-internals.md) for how the game behaves, and [File Formats](game-files.md) for how to look up game functions, scripts, animations and sounds.

## How One Frame Runs

Each system calls into Brain Tumbler once per drawn frame:

| System | File | Called from |
| :--- | :--- | :--- |
| Windows | `src/core/dll_main.cpp` | `tick_win32_game_frame`, from Direct3D 9 `Present` |
| Linux | `src/adapter/linux_preload_adapter.cpp` | `SDL_GL_SwapBuffers` |
| macOS | `src/adapter/macos_dylib_adapter.cpp` | `flushBuffer` |
| Recomp on Linux and macOS | `src/adapter/recomp_adapter.cpp` | `frame`, which Recomp calls before it shows a picture |

All four then do the same steps:

1. `net.tick` reads the player from the game, sends and receives packets, and moves the other players.
2. `gamemode.tick` runs the mode's rules, and `mods.tick` runs Lua mods.
3. The keyboard and mouse are read into an `OverlayKeySnapshot`.
4. `overlay.tick` handles chat, menus and the emote wheel.
5. `tick_gamemode_effects` applies the results to the game, including pausing the player.
6. The overlay is drawn.

The game can stop drawing, for example when its window is hidden. On macOS, timers keep running the steps. On Windows and Linux, a thread calls `net.tick_without_game` after 2 seconds without a frame. That keeps everyone in a hosted game, keeps it listed and lets players join, without touching the game.

The opening movie plays inside step 1 and draws its own frames. Those only run `net.tick_without_game`, so players can join meanwhile. The host shares where a new story is as `storyStart` (waiting, starting or started), and each player plays the movie and loads the first level on their own when it says starting.

The game's scripts play movies too, and each script runs on a stack of its own with only 24 KB. Those movies draw their frames from there, so a tick would write over other memory or crash the game. [`src/core/frame_stack.h`](../src/core/frame_stack.h) notices such a frame, and only `net.tick_without_game` runs, on a short-lived thread with a full stack. Keep anything else that hooks the game small enough for 24 KB.

On Windows, a crash adds a line that starts with `CRASH` to `brain-tumbler.log`. The game catches its own crashes and quits, so a vectored exception handler writes the line first. `CRASH seen` can also be an error that the game recovered from, so go by the last one. `CRASH unhandled` always ended the game. For an offset in `dinput8.dll`, open the `dinput8.pdb` from the same build: the CI Build and Release workflows keep it for 90 days as `windows-symbols`.

The log has no names, chat or room codes in it. `src/core/log_names.h` puts "Player 1" and so on in their place when a line is written, and the screen still shows the names. When code learns a player's name in a new way, pass it to `log_names().add_player`.

In a room, the game can't save. `src/adapter/save_block.h` makes the game's own check before each save answer no, which also turns off **Journal > Save**. As a second guard, `src/core/autosave_path.h` and the launcher's `psysaves.h` and `psysaves_win.h` keep the files `SavedGame0` and `SavedGame6` from changing. The game writes those by itself. Both last until the player is back in the start menu, because a room's level goes on after the connection is lost.

### Starting and Stopping Multiplayer

Multiplayer can start and stop in a running game, as often as needed. Nothing in the launcher or the start menu uses this yet. It's for the [one start menu](https://github.com/coreydwillis/brain-tumbler/issues/286).

`BRAIN_TUMBLER_MULTIPLAYER` says how the game starts:

| Value | What happens |
| :--- | :--- |
| `1` | Multiplayer is on from the first frame. The starters use this |
| `asleep` | Single player. The library is loaded and waits |
| Not set | Single player on Windows and in Recomp. The Linux and macOS libraries are only loaded for multiplayer, so there it's on |

A script in the game starts multiplayer with `BrainTumblerMultiplayer = 1` and stops it with `BrainTumblerMultiplayer = 0`. `src/core/multiplayer_switch.h` looks for that once a frame and loads the start menu again, because loading a level clears Lua's globals. **Return to Title** doesn't clear them, so a player in a level goes to the start menu first. What wasn't saved is lost, as with **Return to Title**. The game loads nothing while its journal is open, so in a level the switch waits until the journal is closed.

| Stopping undoes | Where |
| :--- | :--- |
| The room, mods, menus, hotkeys, Discord and hidden input | `stop_multiplayer` in `src/core/multiplayer_start.h` |
| Changes to the game's code, and skipped movies | The `stop_..._multiplayer` function in each system's file |
| The setting that lets characters load in other levels | `restore_game_settings` in each adapter |
| Multiplayer's Lua, and what it changed in the game's scripts | Loading the start menu |
| The room's progress in memory | `Global:prepareNewGame()`, in the new start menu |
| Save protection | Last, once the new start menu is there |

The library keeps the variable up to date. `psytweaks.h` reads it, so single player's gameplay options, fixes and museum door wait while multiplayer is on. If multiplayer starts during a visit to a leftover level or the museum, it ends the visit and turns saving back on. After stopping, the hooks stay in place and pass everything on.

On Windows, the game keeps the display mode it was set to. A window can't show over exclusive fullscreen, so there the HUD is drawn into the game's own frame (`src/ui/win32_frame_blit.h`), and in a window it uses the overlay window. Switching fullscreen to a borderless window made the picture stutter (#494).

**The four files do the same things. A change to one usually belongs in all of them.** Shared logic goes in a header that all of them include.

### Recomp

Recomp is the Windows game translated to C. It loads the library named in `RECOMP_PLUGIN` and gives it the functions in [`recomp_plugin.h`](../src/adapter/recomp_plugin.h), a copy of `recomp/runtime/plugin.h` in psychonauts-decomp. Change both together.

- The game's memory is one 4 GB block, and an address in the Windows game is a place in it. The adapter uses the same addresses as `dll_main.cpp`, and calls the game's functions through Recomp.
- The game's code can't be patched, because it's compiled. Where the other files do that, Recomp asks: `choose` keeps the world running behind the pause menu, and `can_save` and `keeps_file` protect the player's saves.
- `src/adapter/recomp_options.cpp` has single player's graphics options, gameplay options and fixes, and the leftover levels. It uses `psytweaks.h`, `psyscene.h` and `psyhud.h`, which the graphics enhancer uses too. In multiplayer only the graphics options run, and the host's rules decide the rest.
- Recomp's own drawing reads the anti-aliasing, filtering, shadow and blur options. On macOS, Recomp forces shadow resolution to 1x to avoid purple ground from enlarging unrelated render targets. It also uses 1x blur targets while the bottom-edge purple bar is investigated. This mitigation needs live macOS verification. `scripts/check_recomp_options.py` fails when a launcher sends an option that neither uses.
- Multiplayer skips the profile menu. The Windows and Recomp adapters apply SmartCamera to the field identified by
  the SmartCamera entry in GameApp::RefreshGlobalSettings. The Windows scanner requires a unique matching setting
  reference before writing. Linux applies the native field in its profile sync. Native macOS still needs a verified
  field location. On native Windows the graphics proxy also suppresses pending chase-camera hints while
  SmartCamera is off. It requires unique matches for both hint reads and restores them when SmartCamera
  is enabled. This is a mitigation for #564 that needs an in-game check. Other camera follow paths remain
  under investigation.
- Recomp draws the overlay as triangles. `triangle_recorder.h` stands in for OpenGL, so `gl_hud_overlay.h` is shared with Linux and macOS.
- The library is 64-bit, for both kinds of Mac and for Linux. `scripts/build_recomp_library.sh` builds it, checks it and runs `tests/test_recomp_library.c`, which loads it like Recomp does.

## Where to Make a Change

| To change | Edit |
| :--- | :--- |
| Chat, menus, emote wheel, keys | `src/ui/ingame_overlay_controller.h` |
| Mouse for the emote wheel, and keys kept from the game while a menu panel is open | `src/ui/overlay_mouse.h`, with `src/core/win32_input_hook.h` on Windows |
| How it's drawn | `src/ui/gl_hud_overlay.h` (Linux, macOS, Recomp) and `src/ui/win32_hud_overlay.h` (Windows). `src/ui/hud_layout.h` places the radar clear of the game's speech box, abilities and ammo. `src/ui/framerate.h` counts frames for **Show Framerate**, with the counter that single player uses too |
| Anything that runs inside the game | `src/adapter/lua_bridge_script.h` |
| First-person view | `src/ui/first_person_view.h` turns the mouse and stick into a direction, and `src/adapter/first_person.h` holds the camera there. Its scripts are in `first_person_script.h` |
| A new action the rest of the code can ask the game for | `src/adapter/engine_adapter.h`, then each system's adapter |
| Characters | `src/mods/character_registry.h` |
| Emote animations, voice lines and sounds. Every character needs one for each emote, and tests check it | `src/mods/emote_tables.h` |
| Levels | `src/mods/world_registry.h` |
| Game modes, rules, chat commands | `src/mods/gamemode_manager.cpp`, `gamemode_team_modes.cpp`, `gamemode_scavenger_hunt.cpp` and `gamemode_web_busters.cpp` next to it, `src/net/network_manager.cpp` |
| Packets | `src/net/packet.h`, `src/net/network_manager.cpp` |
| Effects on other players | [Effects on Other Players](#effects-on-other-players) |
| Character portraits | [Character Portraits](game-files.md#character-portraits) |
| Settings | `src/core/config.h`, and every launcher |
| Hosting rules, worlds and modes | `src/ui/menu_rules.h`, then [the list for the launcher](#hosting-options) |
| What players read about a mode's rules | `src/ui/game_rules.h`. Change its lines when you change how a mode plays |
| Hosting setup files | `src/ui/hosting_file.h`, and `Hosting` in each launcher |
| [Leftover levels](cut-content.md) | `brain-tumbler/native/levels/cut-levels.cpp`, and `CutContent` in each launcher |
| The launcher (single player settings, graphics and fixes) | `brain-tumbler/`, with its own [development guide](../brain-tumbler/docs/development.md) |

The starters are separate programs that must do the same things (there are no launcher windows any more, see [Launcher to Game](launcher-to-game.md)):

| System | Starter | Logic |
| :--- | :--- | :--- |
| Linux | `launcher/brain_tumbler_multiplayer/__main__.py`, `starter.py`, `setup_window.py`, `dialogs.py` | `core.py`, `network_helpers.py` |
| Windows | `platforms/windows/launcher/Program.cs`, `Starter.cs`, `GameSetupForm.cs` | `MultiplayerCore.cs`, `GameFinder.cs` |
| macOS | `platforms/macos/Sources/BrainTumblerMultiplayer/App.swift`, `Starter.swift`, `GameSetup.swift` | `Sources/LauncherCore/MultiplayerCore.swift`, `GameFinder.swift` |

`parity/features.json` lists where each starter feature is on each system, and `scripts/check_parity.py` fails if one is missing. Windows writes settings to `brain-tumbler.ini`. Linux and macOS pass them as `BRAIN_TUMBLER_*` environment variables. Windows starter code must build as C# 7.3.

The **Online** list in the game's Join menu refreshes every 5 seconds (`kOnlineRefreshSec` in `src/ui/brain_menu.h`). Hosts send their room to the server every 5 seconds, so asking more often shows nothing new.

## The Lua Bridge

Brain Tumbler controls the game by running Lua text in the game's own Lua 4.0. The functions it needs are in `lua_bridge_script.h`, named `__psycoop_*`.

- C++ calls them with `do_string(L, "__psycoop_set_controls_paused(1)")`.
- C++ reads answers from globals, such as `read_global_float(L, "__psycoop_in_hub_portal")`.
- Changing level wipes them. `ensure_helpers` loads them again when `__psycoop_helpers_loaded` isn't set. Anything kept in a Lua global is lost at that point, so keep lasting state in C++.

| Chunk | What's in it |
| :--- | :--- |
| `0`, `0b` | Cutscene skipping, sharing collectibles, doors and kills, control pause |
| `Scenes` | Holding other players' changes during a cutscene, and the story saved before a level loads |
| `1`, `1a` | Sounds, voice lines, messages, pings, emote effects, warping |
| `1b` | Portals, effects on other players, creature sharing |
| `2`, `2b` | Your own character's model and animations, reading your position and state |
| `3` | Other players: creating, moving, naming |
| `3b` | Player collision, items, Collective Unconscious, King of the Mind spots |
| `Places` | A place for each player after a scene, a level change or a warp |
| `Aside` | Showing others beside each other on the brain and during a scene. Only the drawn model moves, so use a player's real position for anything else |
| `Lava`, `Ring`, `Exits`, `Ghost` | The lava's surface, the ring around the King of the Mind spot, keeping players on the round's map, and players who are out |
| `Fx` | Starting, keeping and ending effects on other players |
| `4`, `4a`, `4b` | Combat, difficulty, spectating, scaling, power loadouts, bosses, checkpoints |
| `Revive` | Going down in co-op, and being rescued |

### Effects on Other Players

The game plays its own effects for your character. Other players are models without the game's player script, so Brain Tumbler adds theirs:

- `__psycoop_sync_actor_fx` adds objects that stay attached: the punching arm, levitation bubble and beam.
- `__psycoop_sync_actor_particles` starts particle effects. It runs every frame for each player you can see, and picks effects from the player's animation name and the `kFx` bits in `src/sync/sync_types.h`.
- `__psycoop_burst_fx` plays one effect class and remembers it. `__psycoop_reap_fx` gives it back when the game says it's done (`bDone`). At most 4 run for each player and 16 in all, and then the oldest makes room.
- `__psycoop_fx_starts` returns 1 when a move starts, however long it lasts and however often you ask. The game's number for the move, such as `#12`, makes the next one count at once.
- `__psycoop_hold_fx` keeps an effect going for as long as you call it. Remote rail effects use the level variant when only one is available. Mixed levels need a surface identifier to choose a variant.

Use the class the game uses for the same move, and play it as often as the game does. Find classes in [scripts.md](game-reference/scripts.md) by searching for `global.effects`. Check which levels have them: Black Velvetopia has its own versions, named `Global.Effects.BVRaz.BV...`. `__psycoop_fx_velvet` swaps them.

| Move | Effect | When |
| :--- | :--- | :--- |
| Slam landing | `PalmBombFX` and the `DartShockwave` prop, or `PalmBombSuperFX` if charged | When `palmbomb_end` or `bubblebomb_end` starts |
| Third melee hit | `MeleeCraneFX` | When `crane` starts |
| Double jump | `PsiBallRingsBounceFX`, `BallPopFX` | Once per jump |
| PSI Blast | `PsiBlastFX`, `PsiRailFX` | Once per shot, every 0.57 seconds at most |
| Pyrokinesis | `FireStartFX`, then `FireStartExplodeFX` | While it builds up, then when `firestart_end` starts |
| Confusion | `ConfusionBombFX` | When and where the grenade goes off, which the thrower's game tells the others |
| Invisibility | `invisibilityShockwaveFX` | When it starts and ends |
| Cobweb Duster | `DusterEndFX` | While it's in use |
| Hit | `RazDamageFX` | Once per hit |
| Knocked out, back again | `RazPreDeathFX`, `RazRespawnFX` | When `death` or `respawn` starts, and when a player who was out returns |
| Up a ledge | The level's own dirt | When `climbledge` starts |

Rolling-ball and shield rings follow the remote player while those moves are active. Each melee combo stage selects its own arm animation, with the first chop as a fallback when only the melee flag is available. Invisibility restores full opacity when a puppet is removed or replaced. Remote water-hop splashes and rail effects on supported levels are implemented. The rolling trail, chop contact sparks, rail surfaces on mixed levels, and the eyes of an invisible player still need work.

- **Some effects never end by themselves**, and one that nobody stops stays under the player. `PsiBallRingsFX` is one. A class with a part that has no `"end"` in its script needs a time in `__psycoop_fx_endless`.
- **Measure time with `__psycoop_fx_now()`.** Bridge code runs several times a frame, so a count of runs is shorter than it looks, and shorter still on a fast computer.
- **On a new level, forget effects and don't stop them.** They went with the old level.
- Add each new effect to `tests/test_remote_effects.cpp`. It checks that effects play once, last long enough, end, and leave nothing behind.

### Rules for Bridge Code

- **Use Lua 4.0 only.** No `#`, `string.`, `table.`, `for ... in pairs`, `true` or `false`. Use `strlen`, `strsub`, `strfind`, `while`, `next`, and `1` or `nil`.
- **Zero is true.** Compare with `== 1`.
- **Count time with `__psycoop_countdown`.** The script runs more than once a frame, so subtracting 1 each run makes a timer faster at a higher frame rate.
- **Move things by the game's clock, on every frame.** The mod runs on each drawn frame, so a fixed step per run turns or slides faster at a higher frame rate, and skipping frames makes what it moves stutter. A chosen character's stand-in is attached to Raz (`__psycoop_ride`), so the game moves the two together.
- **Up isn't always the same way.** In the Milkman Conspiracy, players walk on walls and ceilings. `GetEntityGravityDir(ent)` gives the way up for someone, away from their ground.
- **Look for entities with `foreach_entity(callback, 1)`** when you need the whole map. `ForEachEntityInRadius` only finds those in the part of the map the player is in.
- **Functions can't see outer locals.** Use globals, or `%name` to copy a value in.
- Check that a game function exists before calling it: `if PausePlayerControls then`.
- Check entities with `IsDead(ent) == 1` before using them. A dead one can crash the game.
- Characters walk the way they face. Check `__psycoop_is_fighter(ent) == 1` before turning one or changing its target, or it leaves its path. `__psycoop_is_combat_enemy` only says that it reacts to hits, which campers do too.
- A scene, a level or a warp can put several players on one spot. To warp someone to a player or a shared point, use `teleport_beside` and not `teleport_local_player`.
- Escape any player text you put into a script. Use the existing escaping helpers.
- Keep each chunk well under 32,768 characters. A test checks this, because Microsoft's compiler and the game both have limits.
- Don't undo something you didn't do. The game uses the same flags, so remember what you found and put that back. `__psycoop_set_controls_paused` is an example.

## Pausing the Player and Taking Input

Emote voice selections live in `src/mods/emote_tables.h`. Use `scripts/audit_emotes.py --game <local game directory>` to review subtitle matches and bank membership. Keep audit output private. The game still needs listening and animation checks. Use `--check-lengths` with the same command to compare native timeout overrides with local animation headers.

Chat, menus, the emote wheel and some modes stop the player from moving. `locks_controls()` in the overlay says when. `tick_gamemode_effects` then calls the game's `PausePlayerControls`, which is an on/off flag and not a counter.

Pausing doesn't hide the mouse or keyboard from the game's own menus and camera, so the emote wheel also hides input:

| System | Where events are caught |
| :--- | :--- |
| Windows | DirectInput `GetDeviceData` (mouse) and `GetDeviceState` (keyboard) |
| Linux | `SDL_PollEvent` and `SDL_GetRelativeMouseState` |
| macOS | `-[NSApplication nextEventMatchingMask:untilDate:inMode:dequeue:]` |

In first person, the mouse's movement and its left button, and the right stick and `RT`, go to the view and not to the game.

These rules keep input from getting stuck:

- Only new presses and movement are hidden. Releases always reach the game.
- The wheel closes if the window loses focus, the level changes, a cutscene starts or you disconnect.
- If frames stop for half a second, hiding turns off by itself.
- After a choice, the player stays paused until the button is released, for at most 0.75 seconds.

Windows and macOS can't tell when the game's own pause menu is open, so Brain Tumbler's keys still work there. Linux can, and ignores them.

## Packets

`PacketType` in `src/net/packet.h` lists them all. Numbers are fixed-width and little-endian.

Players can only play together on the same `kProtocolVersion`. Both sides compare it when someone joins, and the online and local lists mark rooms with another one. Raise it by one, in `packet.h` and in each launcher (a test compares them), when players on the last release shouldn't join:

- a packet's layout or meaning changed
- there's a new game mode or shared rule that the last release doesn't know

Once per release is enough. Fixes that work with the last release don't need it.

Don't change `kPacketFormat`, the byte in front of every packet, or the start of the Hello, Welcome and Reject packets. Add fields at the end. An older game must still be able to read them, or it times out instead of being told to update.

Anything received is untrusted. Check lengths, clean text, and check that the sender is allowed to do it.

## Add an Action: Checklist

1. Find a game function for it in [functions.md](game-reference/functions.md), or a class method in [scripts.md](game-reference/scripts.md).
2. Write a `__psycoop_*` function in `lua_bridge_script.h`.
3. Add a virtual function to `engine_adapter.h`, and override it in `dll_main.cpp`, `linux_preload_adapter.cpp`, `macos_dylib_adapter.cpp`, `lua_adapter.h` (Recomp) and `decomp_engine_adapter.h`.
4. Call it from the network, mode or overlay code.
5. Add a test with a mock adapter. `tests/test_security.cpp` has several.
6. If players see it, update every launcher's guide page, the docs and `parity/features.json`.

## What You Can Check

Without the game:

```sh
cmake -B build && cmake --build build --parallel && ctest --test-dir build --output-on-failure
python -m unittest tests.test_launcher_security tests.test_label_build
python scripts/check_parity.py
python scripts/sync_names.py --check
python scripts/sync_tweaks.py --check
python scripts/sync_product.py --check
```

Pull requests also run these, and build the game library and launcher on all three systems [when you ask for it](#when-the-builds-run).

| Test | Covers |
| :--- | :--- |
| `test_security` | Overlay, characters, emotes, untrusted input, and which saves multiplayer leaves alone |
| `test_gamemode_and_resilience` | Modes, rules, reconnecting |
| `test_party_modes` | Mode rules in a four-player lobby |
| `test_joining` | Who gets a place: join checks, passwords, coming back after dropping out, and that LAN and direct games are encrypted |
| `test_purse` | The [shared purse](networking.md#the-shared-purse): finding and spending at the same moment, new levels, dropping out, a new host and resuming a story |
| `test_bans` | Bans that hold under another name, after a server restart and with the next host, and IDs that differ in each room |
| `test_host_migration` | Another player taking over when the host leaves, on a LAN and through PsyNet: going back after a mistaken takeover, where the story is saved, and the copies that guests keep |
| `test_coop_scenes` | Story start, shared pickups and powers, save and rejoin, level following, the host's next level, independent travel, cutscenes, and places for up to 16 players after one |
| `test_coop_revive` | Going down and being rescued, with several games at once, and who enemies go for |
| `test_peer_channel` | Message delivery on a bad connection |
| `test_remote_effects` | [Effects on other players](#effects-on-other-players): they play once, end, and leave nothing behind |
| `test_overlay_mouse` | Emote wheel mouse, the first-person view, hidden input, control pause, where the radar goes |
| `test_radar_projection` | Camera-relative radar directions, screen-right orientation and edge clamping |
| `test_framerate` | **Show Framerate**: the counter, where single player shows it, and that OpenGL is left as it was |
| `test_game_rules` | Reading the rules, and the rules pop-up |
| `test_brain_menu` | Hosting and joining from the [in-game menu](in-game-menu.md), the room shown before joining, save slots and earlier saves |
| `test_multiplayer_switch` | [Starting and stopping multiplayer](#starting-and-stopping-multiplayer) in a running game, several times in a row |
| `test_hosting_file` | [Hosting setups](hosting-setups.md): bad files, and that the launcher's list is up to date |
| `test_public_listing` | Which builds are in the public list, signing a room with the [release key](release-key.md), and hosts proving their address |
| `test_psynet`, `test_relay_server` | Online connections and the room server |
| `test_discovery_and_entities`, `test_loopback_session`, `test_net_protocol`, `test_sync_table` | Local lobbies, shared world state, packets |
| `test_win32_scanner` | Finding the game's functions on Windows |
| `test_lua_mod_host` | Mods |
| `test_decomp_adapter` | The future native adapter |
| `test_log_names` | Names, chat and room codes stay out of the log |
| `test_triangle_recorder` | The overlay's shapes as Recomp draws them |
| `test_recomp_library` | Loading Recomp's library, its frames, input and closing, and single player's options. `scripts/build_recomp_library.sh` runs it |
| `test_launcher_security.py` | Linux launcher, and rules that apply to all launchers |
| `test_recomp_launcher.py` | Starting multiplayer in Recomp on Linux |
| `scripts/check_recomp_options.py FOLDER` | That Recomp uses every option the launchers send. `FOLDER` is the pinned version of psychonauts-decomp |

### Checking the co-op campaign in the game

The loopback tests request each registered map using a stand-in game. Use two real clients to check the story scripts and characters before signing off on a campaign playthrough.

1. Pick different models. Turn off **Profile > My Character in Cutscenes** on only one client. Host **Play Co-op** in an empty slot. Ready up and check that both see the opening movie and start at the Kids' Cabins with the normal starting inventory.
2. Play through Basic Braining. Have the guest collect a figment and the host complete a goal. Check both journals, then check that each new PSI power works on both clients. In live player scenes, check the model on each screen and that control returns afterward.
3. At a camp exit, let the guest leave first. They should return to the host. Then have the host move on while the guest finishes a scene. Check the guest follows, the next objective works and neither player is stuck behind a locked door.
4. Save with **Save the Story**, quit both games and resume the same slot. Join late from the second computer. Check the area, objectives, inventory, powers and collected objects against the previous session.
5. Continue through each mental world, nightfall, the asylum and Meat Circus. Repeat the save check at chapter boundaries. Verify scripted travel, boss defeats, the final scene and return to the menu. Record the first divergent objective, level code, player role and last save if progression stalls.
6. Start a separate Free-Roam game. Check the players can stay in different areas, then reopen the campaign and verify the party loadout stayed out of the story save.
7. After every scene, check that the players end up beside each other and not on one spot. Try some that end near a wall or a ledge, and skip some on one computer only.

### The Real PsyNet Server

The tests above use their own server. Before a release, run the [PsyNet workflow](../.github/workflows/psynet.yml) by hand: **Actions > PsyNet > Run workflow**. It lists rooms on the public server from Windows, Linux and macOS, then hosts, finds and joins a room there from the built Linux Flatpak with a stand-in game, and checks that the room has a ping, that players in the menu see each other, and that 6 players can join from one connection. Give it the number of a CI Build run to test that build, or leave it empty for the newest release.

`python scripts/check_psynet.py` does the first part from your own computer, and says whether the server is new enough for room pings and other players in the menu. If it gets an answer and the game doesn't, look at the game's settings and which copy is installed.

**Only the game can show** whether an animation looks right, a sound is heard, a function does what its name suggests, or input feels right. Tests use a stand-in for the game. Say in the pull request what wasn't tried in the game.

## Cheats, Tweaks and Fixes

[The launcher](../brain-tumbler/README.md) and multiplayer have the same ones. The code is in [shared/tweaks](../shared/tweaks/README.md). After changing it, run `python scripts/sync_tweaks.py` and `python brain-tumbler/scripts/embed_tweaks.py`. The [museum](museum.md) has its own script, only in the launcher.

For a new on/off option, add a line to `src/core/shared_options.h` and a field to `CoopConfig` and the three starters. The menus, chat commands and sync read that list. `tests/test_shared_options.py` fails when an option is missing.

## Hosting Options

The in-game menu's rules are the only list. The launcher's Hosting tab reads a copy, `brain-tumbler/brain_tumbler/core/hosting-options.json`. After changing a rule, a mode or a world, make it again:

```sh
./build/test_hosting_file --write brain-tumbler/brain_tumbler/core/hosting-options.json
```

`test_hosting_file` fails when it's out of date. The three launchers and the game each read setups themselves, and `brain-tumbler/tests/hosting-setup-mistakes.json` checks that they all leave out the same mistakes.

## Scripts

| Script | What it does |
| :--- | :--- |
| `game_files.py` | Reads an installed game. See [File Formats](game-files.md) |
| `check_parity.py` | Checks that every starter has every feature in `parity/features.json` |
| `sync_names.py` | Copies `moderation/blocked-names.txt` into each starter's shared logic and the game library |
| `sync_tweaks.py` | Puts `shared/tweaks/tweaks.lua` into the game library |
| `sync_product.py` | Puts the game ID, server, repository and Discord application from `product.json` into every file that has them |
| `mark_official.py` | Marks a release build as official, and gives it the [release key](release-key.md). Only the Release workflow runs it |
| `sync_decomp.py` | Reports new findings in `psychonauts-decomp` |
| `label_build.py` | Gives a test build its own version. See [Test builds](#test-builds) |
| `generate_icons.py` | Makes every icon from the SVG |
| `launch_linux_gog.sh`, `launch_macos_gog.sh` | Start the game with multiplayer, without the starter |

## Releases

Set Brain Tumbler's version in `brain-tumbler/platforms/shared/product.json` and `brain-tumbler/brain_tumbler/__init__.py`, add it to the metainfo file (a finished version replaces its own test versions there), write what changed since the last release in `.github/release-notes.md`, and only that, plus anything a player has to do to update, and merge that to main. `.github/workflows/tag-release.yml` then tags the merge commit `v<version>` and starts `.github/workflows/release.yml`, which builds every system's files and publishes them as a pre-release. It's offered only in apps where **Get Test Versions** is on. That starts on for versions with a label, like `-rc.1` or `-alpha.0`, and off for the rest. After testing it, edit the release on GitHub and untick **Set as a pre-release** to make it official. If the two files disagree, or the version is older than the newest release, the tag job fails and nothing is released. Pushes to main that keep an already released version do nothing.

The version in `CMakeLists.txt` and `launcher/brain_tumbler_multiplayer/__init__.py` is the multiplayer part's own version. Raise it when multiplayer changes. It doesn't decide who can play together: that's [`kProtocolVersion`](#packets).

Before publishing, the release workflow gives every file a GitHub attestation, which players can [check](code-signing.md). If that step fails, nothing is published.

### Test builds

Between releases, main's version ends in `-alpha.0`, like `2.1.0-alpha.0`. `tag-release.yml` never publishes those. Once a version is released, move main to the next one.

CI Build runs `scripts/label_build.py` first. It adds the workflow's run number and the commit, like `2.1.0-alpha.0+128.7120afe`. The launcher, the top left of the brain, the multiplayer log and the file names all show it. Update checks ignore the part after the `+`.

To label a build you make yourself, run `python scripts/label_build.py <number> <commit>` on a clean checkout, and don't commit what it changes.

A new test Flatpak replaces the one that's installed. Before build numbers were added, test Flatpaks were on the `master` branch and stayed installed beside the release, which kept opening the old one. Remove one of those with `flatpak uninstall io.github.coreydwillis.brain-tumbler//master`.

### Updates on Linux

The Linux app updates from a signed Flatpak repository on the website, at `/flatpak/repo/`. The [Pages workflow](../.github/workflows/pages.yml) builds it with `scripts/flatpak_repo.py` each time, from the `.flatpak` files of the releases:

- `stable` is the newest official release.
- `beta` is the newest release of any kind, for people who installed the test version.

Making a pre-release official moves it to `stable` in a few minutes. Nothing has to be uploaded. Only releases with the current app ID are used.

The updates are signed with the `FLATPAK_GPG_KEY` repository secret, made once with `scripts/make_flatpak_key.sh`. Without it, the website has no update source and builds everything else.

Bazaar, `flatpak update` and **Update Now** all use this source. Flatpak doesn't let an app update itself to a version with more sandbox permissions, so after such a change players have to update in their app store. Say so in the release notes.

`brain-tumbler/scripts/test_flatpak_repo.sh` installs, updates and restarts a built Flatpak from a source of its own. CI Build runs it when the packaging changes, which every release does.

Pushing a `v*` tag yourself still starts a release too, and `release.yml` can be run by hand from Actions: choose the tag under **Use workflow from**, and give its name too.

## Build Workflows

The workflows in `.github/workflows` use GitHub's own actions, like `actions/checkout`. GitHub retires the old Node versions those actions run on, and a build that still uses one shows a warning such as "Node.js 20 is deprecated" and later stops working. To keep that from happening:

- Every action is on its newest major version. All of them run on Node 24, except `actions/jekyll-build-pages`, which runs in Docker and has no Node version to retire.
- `.github/dependabot.yml` checks the actions every week and opens one pull request when any of them has a newer release. Merge it once its checks pass.
- When you add a workflow step, use the newest major version of the action. The action's own page on GitHub lists it.

### When the builds run

Every push to a pull request runs only the quick tests: the C++ tests on Linux, the Python tests, the gameplay script and the parity checks. The builds for Windows, macOS and Linux wait until you ask. To start them, do one of these:

- Mark a draft **Ready for review**, or open the pull request ready.
- Add the **`build`** label. It works on drafts too, builds the newest commit once, and takes itself off again. On a pull request from a fork, take it off yourself.

A later push cancels builds that still run and doesn't start new ones, even when the pull request is ready. Add the label when you're done pushing.

Main requires `build-core-linux`, `build-linux-preload-x86`, `build-macos-x86_64` and `build-win32`. The last job of `build.yml` reports all four, and only after everything that the change needs has passed. While the builds are held, that commit has none of them, so GitHub waits for them and doesn't allow the merge. Never give another job one of these names: GitHub counts a skipped required check as passed. An admin can merge without them, so look for all four before using that.

`scripts/plan_checks.py` decides what a change needs:

- Changes to text and the website build nothing and pass by themselves.
- Files that only one system uses build only that system.
- The build from the Flatpak manifest and its update test run when the packaging changes. A release changes the metainfo file, so it always runs them.
- Anything it doesn't know builds everything.

To keep builds fast:

- The [Caches workflow](../.github/workflows/caches.yml) compiles main's C++ code with ccache, and pull request builds reuse it, including Windows and the Flatpak manifest. It keeps the two newest copies of each. ccache compares the contents of a file, everything it includes, the options and the compiler, so it can't return an old result. Pull requests can't save to it, and releases don't use it.
- CI Build skips a merge to main when its files are identical to a pull request that passed with its builds (`scripts/already_tested.sh`). Direct pushes get the full build. A merged change's downloadable builds are on its pull request's run.

## Host soundtrack radio

An unavailable status poll leaves the last observed playback state intact. The host advances only after a later poll explicitly reports that playback ended. Level changes and cutscenes clear that observation.

The host can use the quick menu to advance or stop the radio. In chat, use `/radio list`, `/radio play <number>`, `/radio next`, `/radio stop`, or `/radio status`. Guests can inspect the list and status. The host broadcasts the selected track and a restart revision. Each client plays the cue from its installed game when it receives the change. Late joiners and level transitions start the track from the beginning.

The host can enable sequential advancement with /radio auto on or the quick menu, and disable it with /radio auto off. The host advances after observing the sound play and then stop. The game reports sound-level playback, so another instance of the same sound can delay advancement. When the host confirms a track failed to load, automatic playback tries the next queued or selected track. It stops after every track has failed in that level. A manual selection or level change starts a fresh attempt. /radio shuffle on chooses a different random track for Next and automatic advancement. /radio repeat on replays the current track on automatic advancement; manual Next still skips it. Both settings can be turned off and are synchronized by the host.

The quick menu also opens a track browser. Use Enter to play the selected track, Right to queue it, or Space to remove its first queued occurrence. Queue numbers beside each track show playback order. Everyone can inspect the queue with /radio queue list. The host can add tracks with /radio queue <number>, remove one with /radio queue remove <position>, or clear it with /radio queue clear. The quick menu can queue the next numbered track or clear the queue. Next and automatic advancement consume queued tracks before repeat or shuffle. Stop clears the queue. The queue holds up to 12 tracks.

The game exposes no verified seek or per-instance pause API. Playback is therefore approximate across clients and pause and resume are not implemented. Cues are available only when their game audio bank is loaded; the radio never loads or purges banks and does not stop the game's own music. Some tracks may be unavailable or overlap normal music. Live listening and transition checks remain necessary.

### Windows chase camera

The native graphics proxy checks the complete x86 `ECamera::testAutoRotateMode` function. When SmartCamera is off, it returns false from that check and restores the original instructions when enabled. The existing pending-hint suppression remains active. The scanner requires a unique match and leaves unrecognized code untouched. This also affects automatic camera adjustments that use the same check. Manual panning and obstruction behavior still need in-game verification.
