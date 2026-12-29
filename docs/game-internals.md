# Psychonauts (2005) Engine & Script Internals Reference

See also [File Formats](game-files.md), and the [list of every game function](game-reference/functions.md).

What Brain Tumbler relies on inside the game: its scripting engine, model rules, script functions and where Brain Tumbler hooks in on each system. Some facts and symbol names come from [DrDecki/psychonauts-decomp](https://github.com/DrDecki/psychonauts-decomp) (GPL-3.0). No code is copied from it.

---

## 1. Lua 4.0 Runtime & Modified Double Fine C-API

Psychonauts embeds a customized **Lua 4.0** interpreter (`lua_Number = float`):

- **Type constants (`lua_type`):** `LUA_TUSERDATA = 0`, `LUA_TNIL = 1`, `LUA_TNUMBER = 2`, `LUA_TSTRING = 3`, `LUA_TTABLE = 4`, `LUA_TFUNCTION = 5`. (Lua 5.x constants `3`/`4` will silently fail type checks.)
- **Language constraints:** No `#` length operator, no `string.find` module table (use `while` loops and global `strfind` if needed, or normalize strings in C++).
- **Script packfiles:**
  - `WorkResource/Scripts/packfile/common.lpf` holds 32 core compiled Lua 4.0 chunks (`\x1bLua@`), including `ScriptBase`, `Actor`, `Dart`, `global.GlobalClass`, `global.otherentities.RankPowerManager`, `global.otherentities.GoalManager`, `global.props.Geometry`, `PsiBlast`, `TKClaw`, and `scripts/dbgcommands.lua`.
  - Each level's `.ppf` (`WorkResource/PCLevelPackFiles/<LEVEL>.ppf`) packs level-specific compiled Lua chunks, `.plb` meshes, and `.jan` animations.

---

## 2. Packfile Mesh & Skeleton Rules (Playable Characters)

In retail PC builds (`bPackFileMode = true`), `EMeshManager::LoadMesh(path, datatype)` only loads `.plb` meshes preloaded in `common.ppf` or the active `<LEVEL>.ppf`. Calling `LoadMesh` for a mesh not present in the active pack logs a `HardBreak` warning and returns `nil`.

- **Always loaded in all 50 levels (`common.ppf`):**
  - `characters/dartnew.plb` (Raz, `DartNew` skeleton, 309 preloaded `anims/dartnew/*.jan` animations)
  - `characters/genericmover.plb` (empty mover mesh used by `Global.OtherEntities.Mover`)
- **Verified NPC `.plb` paths & packfile availability:**
  - `characters/lili.plb` - `CAMA`, `CAKC`, `CABH`, `BBA1`, `ASLB` (+ night variants); idle `anims/lili/lili_waitcycle.jan`
  - `characters/dogen.plb` - `CABH`, `CABU`, `CAGP`, `CAKC`, `BBA1`
  - `characters/janitor.plb` (Ford Cruller) - `CAMA`, `CABH`, `CABU`, `CAGP`, `CAJA`, `CAKC`; idle `anims/janitor/rake_loop_janitor.jan`
  - `characters/sasha.plb` - `CASA`, `SACU`, `NIMP`, `ASLB`; idle `anims/sasha/sasha_idle1.jan`
  - `characters/milla.plb` - `CABH`, `MIFL`, `MILL`, `MIMM`, `ASLB`; idle `anims/milla/meditate.jan`
  - `characters/coach.plb` - `CAKC`, `CABU`; idle `anims/coach/coach_radioidle1.jan`
  - `characters/boyd.plb` - `MMI1`, `ASGR`; idle `anims/boyd/idle1.jan`
- **Critical `EPlayerEntity::SetupMesh` constraint:**
  - `LoadNewPlayerMesh(path)` calls `EPlayerEntity::SetupMesh`, which unconditionally looks up `hatRoot_1`, `headJEnd_1`, `PackRootJ_1`, and `spineJC_1` and calls `pHatSkel->Constrain(...)` without a null check. Calling `LoadNewPlayerMesh` on an NPC mesh crashes with a null dereference.
  - Brain Tumbler instead spawns a physics-disabled visual avatar (`Global.OtherEntities.Mover`, fallback `Global.Props.Geometry`), ignores collisions with `Global.player`, loads the NPC `.plb`, and hides Raz via `SetEntityVisible(Global.player, 0)`. If the NPC `.plb` is not packed in the current level, Brain Tumbler falls back to `characters/dartnew.plb` tinted with `SetEntityColor(ent, r, g, b)`.

---

## 3. Verified Lua C-API Functions Used by Brain Tumbler

| Function | Verified Signature | Purpose in Brain Tumbler |
|---|---|---|
| `SpawnScript` | `(className, instanceName)` | Spawns `Global.OtherEntities.Mover` / `Global.Props.Geometry` puppets & avatars (`common.lpf`) |
| `KillScript` | `(entity)` | Removes puppets and avatars on disconnect or level change |
| `LoadMesh` | `(entity, path [, isCommon]) -> 1\|nil` | Loads `.plb` onto puppets/avatars; returns `nil` safely when mesh is absent from current `.ppf` |
| `LoadAnim` | `(entity, fullPath, blendSec, loop)` | Plays `anims/dartnew/<file>` on Raz-rigged puppets and native idle `.jan` on NPC puppets |
| `GetCurrentAnimName` | `(entity) -> string` | Returns bare filename (e.g. `listen.jan`); normalized to `anims/dartnew/<file>` in C++ |
| `SetPhysics` | `(entity, 0\|1)` | Disables gravity/physics on remote puppets & local visual avatars |
| `SetEntityCollideIgnoreEntity` | `(entA, entB, 0\|1)` | Prevents remote puppets & local avatars from colliding with `Global.player` |
| `SetEntityVisible` | `(entity, 0\|1)` | Hides Raz's mesh when wearing a local NPC visual avatar |
| `SetEntityColor` | `(entity, r, g, b [, time])` | Tints fallback Raz puppets/avatars (`0.0..1.0` RGB) |
| `EnableAuras` / `SetEntityAuraColor` | `(0\|1)` / `(ent, r, g, b, a)` | Highlights Seekers & IT players with a red psychic aura in Hide & Seek and Tag |
| `PausePlayerControls` | `(0\|1 [, arg2])` | Stops the player from moving during chat, menus, the emote wheel and some modes. See [Control Pause](#5-control-pause-and-input) |
| `ControlsArePaused` | `() -> 1\|0` | Tells whether the game or Brain Tumbler has paused the player |
| `CheckForCollision` | `(x1, y1, z1, x2, y2, z2 [, flags, radius, ignored entity]) -> hit, x, y, z, normal x, y, z, entity` | Finds floors and walls. `hit` is `1` or `0`. Flag `8` leaves out characters |
| `GetControlHandler` | `() -> number` | `0` while Raz is on foot. Ladders, the levitation ball and others have their own numbers |
| `CollectiblePickedUp` | `(entity)` | Native engine hook that updates `saved.<LEVEL>.Collectibles` / `GIOCollectibles` & figment textures; wrapped in Lua for real-time co-op collectible sync |
| `EnablePower` / `IsPowerEnabled` | `(0..7, bQuiet)` / `(0..7)` | Reads and quietly enables the 8 PSI powers (`8` = `kPOWER_ALL`) |
| `LoadNewLevel` | `(levelCode)` | Direct-to-world warping (preceded by `Global:prepareNewGame()` and `saved.Global.bLoadedFromMainMenu = 1`) |
| `DisplayText` | `(text, x, y, ...)` | Text on a 640x480 screen that stays until `RemoveText(handle)`. Floating labels above players and portals use it through `__psycoop_draw_text`, because `DrawText` shows nothing when called from the mod's script |

### The Story and What's in a Level

A level's script reads the story from `saved` while it loads, for example `saved.Global.bBBCompleted` for Basic Braining. What's in the level can depend on it, so two players who load the same level with different stories can meet different characters and animals. Don't save a story flag that didn't happen, except around the level that needs it, as `__psycoop_lend_door_flags` does for the doors in the Collective Unconscious.

---

## 4. Cross-Platform Binary Hook Map

| Platform | Target Binary | Entry / Frame Hook | Lua VM Resolution |
|---|---|---|---|
| **Linux (32-bit x86)** | GOG/Steam ELF (`ET_EXEC`) | `LD_PRELOAD` intercepting `SDL_GL_SwapBuffers` | `EScriptVM::m_spScriptVM` (`0x086b17ac`) + `GetGlobalState` (`0x082e212c`) |
| **macOS (64-bit x86_64)** | GOG `Psychonauts.app` (Mach-O PIE) | `DYLD_INSERT_LIBRARIES` swizzling `-[NSOpenGLContext flushBuffer]` + `CFRunLoopTimer` | `dlsym` + ASLR slide fallback (`EScriptVM::m_spScriptVM` `0x1006c0210` & `GameApp` `0x1006bf068`) |
| **Windows (32-bit x86)** | Steam `Psychonauts.exe` (`sha1 21e9b89c...`) & GOG/shifted builds | Drop-in `dinput8.dll` proxy (D3D9 `Present` hook) + Win32 layered HUD overlay | Multi-strategy PE auto-detector (`detect_win32_offsets_in_image`: ASLR-rebased Steam RVAs + GOG/shifted `lua_gettop`..`lua_dostring` signature & string-xref scanner + `bRequirePreload` scan) or `[win32_offsets]` in `brain-tumbler.ini` |
| **Phase 2 Native (64-bit)** | [`DrDecki/psychonauts-decomp`](https://github.com/DrDecki/psychonauts-decomp) (WIP) | Direct in-process C/C++ hook table (`DecompEngineAdapter` in `src/adapter/decomp_engine_adapter.h`) | Zero injection; calls `DecompEngineHooks` directly into the source port's embedded Lua 4.0 VM |

---

## 5. Control Pause and Input

- `PausePlayerControls` sets one on/off flag. It doesn't count calls, so a single `PausePlayerControls(0)` undoes every earlier pause, including the game's own. Check `ControlsArePaused()` first and only undo your own.
- It stops the player character. It doesn't stop the game reading the mouse and keyboard.
- **Windows** reads input with DirectInput 8. The mouse is buffered (`GetDeviceData`, 20-byte events, at most six a frame) and the keyboard is a 256-byte state (`GetDeviceState`).
- **Linux** uses SDL 1.2. Brain Tumbler intercepts `SDL_PollEvent` and `SDL_GetRelativeMouseState`. Which of them the game uses for the camera hasn't been confirmed in the game.
- **macOS** keyboard and mouse input passes through the application's `nextEventMatchingMask`. Controllers go through the SDL 2 built into the game. Each public SDL 2 function jumps through SDL's own table of pointers, so Brain Tumbler changes the entries for reading controllers (`src/adapter/sdl2_pads.h`). Which of them the game uses hasn't been confirmed in the game.

### Windows Addresses

Found in the GOG `Psychonauts.exe`. Other builds differ, so don't use these without checking the build first.

| Address | What it is |
|---|---|
| `0x782EF0` | DirectInput object |
| `0x782EFC` | Mouse device |
| `0x782EF8` | Keyboard device |
| `0x78BB14` | Control pause flag, set by the function at `0x4E6960` |
| `0x78BC20` | Pointer to the `GameApp` object |

| `GameApp` offset | What it is |
|---|---|
| `0x8C64` | Menus. The function at `0x654030` finds a page by name, such as `InGameMenu` |
| `0x8C80` | Saving and loading |
| `0x9A34` | Script manager |
| `0x9A3C` | Lua state |

No safe way to detect the open pause menu on Windows has been found yet.
