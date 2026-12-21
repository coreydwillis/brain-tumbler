# In-Game Menu

Host or join from Psychonauts' own main menu, the brain with four doors. Choose **In-Game Menu** in the launcher to start it.

**This is an early version. The doors, the panels and joining have been tested outside the game only.**

## Doors

| Door | In single player | In multiplayer |
| :--- | :--- | :--- |
| 1 | New Game | Host a Game |
| 2 | Continue | Join a Game |
| 3 | Load | Choose a Character |
| 4 | Options | Options (the game's own) |

- **Host** uses the settings from the launcher's Host Game page. You can switch between online and local, and choose whether the room is in the public list.
- **Join** opens on public online rooms from the launcher's PsyNet directory and refreshes the list automatically. Select a room to join it, choose **Local Servers** for games on your network, or choose **Join by Code** to enter a room code, invite or address. **Online Servers** takes you back to the public list.
- **Choose a Character** lasts until you quit the game. The launcher's choice comes back next time.

Raz jumps through the door once hosting or connecting has worked. If it fails, he stays in the menu.

## Controls

Up and Down pick, Enter confirms, Esc goes back. Left and Right move ten characters at a time. The panels need a keyboard. A controller still works for walking to a door and choosing it.

## Not Built Yet

- Controller and mouse input in the panels
- Changing the game mode, world and rules
- Changing your name, and saving anything back to the launcher

## How It Works

The launcher starts the game with `mode = menu` in `psycoopdx.ini` (`PSYCOOP_MODE=menu`). Nothing in the game's program is patched for this. It all goes through the menu level's script, `st.STMU` in level `STMU`.

| Part | File |
| :--- | :--- |
| Labels, door takeover, holding Raz still, the jump | `kSharedLuaHelperChunkMenu` in `src/adapter/lua_bridge_script.h` |
| Panels, input, joining and hosting | `src/ui/brain_menu.h` |
| Starting a session, shared by the launcher and the menu | `src/core/session_start.h` |
| Test, with a stand-in for the menu level | `tests/test_brain_menu.cpp` |

### The Menu Level's Script

| Name | What it does |
| :--- | :--- |
| `currentDoor` | The door Raz is standing at: 1 New Game, 2 Continue, 3 Load, 4 Options. `nil` when he isn't at one |
| `onItemSelected` | The game calls it when the player picks the door. It sets the state `JumpToDoor` |
| `stateJumpToDoor` | Plays the jump and the camera move, then calls `MainMenuProcessSelection(currentDoor)` |
| `MainMenuProcessSelection(n)` | Starts a new game, continues, loads or opens the options |
| `DrawMainMenuText(n)` | Shows a door's label |
| `PauseMenuControlHandler(1)` | Stops the menu taking input. `0` starts it again |
| `bProfileExist` | 1 with a saved game. Doors 2 and 3 only respond when it's set |
| `bStartPressed` | 1 once the player is past the title screen |

The trigger volumes are numbered the other way round: `tv_door1` is door 4 and `tv_door4` is door 1.

The labels are the strings `GLZZ001TO` to `GLZZ004TO` in `Global.StringTable.Global`. `/AButton/` in a label becomes the player's own key or button.

Without a saved game, the level never creates doors 2 and 3, so the menu adds them the way the level would.

### Order of Events

1. `onItemSelected` is replaced on the level script. Doors 1 to 3 set `__psycoop_menu_door`, which the C++ side reads.
2. The panel opens. Raz and the doors are held still until it closes and its key is up.
3. The session starts while `hold_world_entry` keeps it from loading a level.
4. Once connected, `__psycoop_brain_menu_jump` runs the level's own `JumpToDoor`.
5. At the end of the jump the level calls `MainMenuProcessSelection`. Ours marks the jump finished, and the hold is released.
6. The session loads the level as usual. If the jump never finishes, the hold is released after 10 seconds.
