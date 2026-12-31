# Cut Content

## Xbox Prototypes

**Settings > Cut Content > Xbox Prototypes** reads a folder containing one of your own Xbox
`.iso` or `.bin` images. The image stays in its original location. Brain Tumbler does not
download or include game files.

The picker shows levels whose scene versions can be prepared. Choose a level and select **Add Level**. Brain Tumbler prepares it automatically in the
background. Then select it under **Installed Level** and choose **Play Level**.
The February 2005 port is experimental. It combines the Xbox scene and compatible models
and scripts with the corresponding PC pack. Textures and audio come from the PC game, and
Xbox-only textures, audio and other files are not converted. Some objects or behavior may
be missing. Play has not been verified in the game. The December 2004 scenes and many of
their models use versions the PC game cannot read, so preparation is currently unavailable
for them.

To prepare the museum's larger gallery, add the PS2 levels first, then choose the
February prototype folder and select **Museum Gallery**. Visit it through the door
in the lodge. See [Museum](museum.md#prototype-gallery) for the current exhibits and limits.

These are individual level visits. Saving is blocked using the same protection as the PS2
levels, and normal story progression across levels is not supported. Close Psychonauts
before preparing or removing levels. **Remove Levels** removes the converted PS2 and Xbox
levels that Brain Tumbler still owns. Files changed by another mod are left alone.

The converter accepts a folder or image path on the command line.
Scanning reads each level pack to identify its scene version. This can take a few seconds.
The December packs use scene versions 0x13B and 0x13C, which are not yet supported by
the converter.

```text
cut-levels prototype-scan FOLDER_OR_IMAGE
cut-levels prototype-add FOLDER_OR_IMAGE GAME X05_CALI
cut-levels prototype-list GAME
cut-levels prototype-remove GAME X05_CALI
```

Each prepared level gets a separate name and an ownership record in the game's level pack
folder. Existing PC level packs are left in place. The converter checks the record before
removing a level. See [#261](https://github.com/coreydwillis/brain-tumbler/issues/261) for
the remaining format and play-testing work.

## PS2 Levels

The US PS2 disc of Psychonauts still has 11 test levels and early maps that the PC game doesn't. Brain Tumbler can convert them from your own disc image and start them on Windows, Linux and macOS.

Brain Tumbler has no game files and doesn't download any. You need your own copy of the PS2 disc, as an `.iso` file.

## Play the Levels

1. In Brain Tumbler, open **Settings > Cut Content**.
2. Choose your PS2 disc image. Converting takes a few seconds and adds about 180 MB to the game folder.
3. Pick a level, and choose **Play Level**.

**Remove** takes the levels out again. The disc image is only read, and none of the game's own files are changed.

- **Nothing is saved** while you play a leftover level, so your story stays as it was. If you use **Journal > Save**, the menu shows the new save until you're back in the main menu, but your old one is still there. Settings you change in the game may not stay.
- **To leave, quit from the pause menu,** or hold Backspace (Delete on a Mac) or both sticks for a second. You're then in the normal main menu: saving is on again, and New Game, Continue and Load work as usual. Loading a save from inside a leftover level also takes you to the main menu first. To play a level again, start it from Brain Tumbler.
- **Don't use Journal > Save on Windows in versions 2.1.1 to 2.1.3.** It erases the slot you pick (#283).
- They work in single player, with the original game or [Recomp](../brain-tumbler/README.md#recomp-preview-for-mac-and-linux). Multiplayer doesn't have them. For Recomp, add them with Recomp chosen in **Settings > Launch**: it plays from a different game folder. A Recomp build from before this was added has to be built again once.
- Your gameplay options and cheats work in them.
- **If a level doesn't load,** the main menu says so after about half a minute. Quit the game and start the level again.

| Level | What's there |
| :--- | :--- |
| ActionLand | A gym for testing Raz's moves |
| ActionLand at Night | The same gym with night lighting |
| Combat Test | Several fighting areas |
| Early Asylum Room | A small room |
| Early Lungfishopolis Arena | Scenery only |
| Early Nightmares | The largest one. Scenery only |
| Bottle Arena | An empty round arena |
| Fire Cave | An empty cave with fire outside |
| Gravity Cube | A cube with gravity on every side |
| Rounded Gravity Cube | The same with rounded edges |
| Collision Test | Has no lights, so it's black |

The levels were never finished. Many objects do nothing, because their scripts aren't in the PC game. The teleport pads in ActionLand and Combat Test use a script written for Brain Tumbler. Early Lungfishopolis Arena crashed once in 28 test runs, and the cause isn't known.

Only the US release works, SLUS-21120.

## How It Works

`brain-tumbler/native/levels/cut-levels.cpp` is a small program that all three launchers run:

```text
cut-levels check IMAGE        says which disc it is
cut-levels add IMAGE GAME     converts every level into the game folder
cut-levels list GAME          the levels that are ready to play
cut-levels remove GAME        takes them out
```

It prints one line for each step, with tabs between the words. The launchers show `step` and `converting` lines beside a progress bar. `note` lines say what was left out of a level.

For each level it writes `<LEVEL>.ppf` and `<LEVEL>.apf` beside the game's own. `brain-tumbler-cut-content.txt` in the same folder records the name, size and checksum of each converted file. If another mod replaces a file, Brain Tumbler leaves it alone when removing levels and stops before converting again. It prepares the new files in a temporary folder before replacing any levels. If a conversion is interrupted, start it again: the next one clears what was left. Only one can run at a time.

A new `.ppf` starts as a copy of a PC level's, which brings Raz's scripts, models and textures. The program then takes out that level's own script and adds the scene, models and textures from the disc. The `.apf` is a plain copy.

`sources()` in the program lists each disc and its levels. To support another one, add it there.

### Starting a Level

The launcher puts `cut_level_<name>` first in `PSY_TWEAKS`. `PsyLauncherCutLevel` in [`tweaks.lua`](../shared/tweaks/tweaks.lua) then loads the level from the start menu, as a new game. The menu can ignore this at first, so it's tried up to 6 times in half a minute. If the level still doesn't load, the player stays in the menu with saving on. A line on the menu says so until they pick a door (`PsyLauncherSay`), and so does [`psygraphics.log`](../brain-tumbler/docs/how-it-works.md).

The game saves by itself when a level starts, which would replace the player's story. So the graphics library keeps saves from changing, and if it can't, the level doesn't start and the menu says why:

- **Windows:** `psysaves_win.h` replaces the file functions the game imports. Anything written to a save or profile goes to `NUL`, and those files can't be removed or renamed. The game's save function still runs, because the save menu clears the slot before calling it.
- **Linux and macOS:** `psysaves.h` sends anything written to a save or profile to `/dev/null`, and saves can't be removed or renamed.
- **Recomp:** `src/adapter/recomp_options.cpp` tells Recomp which files are saves, and Recomp leaves them alone.

### Leaving a Level

The library remembers that the player has been in the level (`PsyLauncherReached`). After that, `PsyLauncherVisit` lets the start menu and the bunkhouse, where save slots are picked, work as usual. It ends the visit there:

1. It clears the game in memory, so that nothing from the level can be saved. A save that was loaded since then is left as it is.
2. The library takes the level out of its list and lets the game save again.

Saving comes back on only in the start menu, because the game never saves there, and it reads every slot from the disk again when it opens. So a slot can't show a save that was never written. Any other level that the player ends up in leads to the start menu first.

While saving is off, the library looks at Backspace and the controller's stick buttons in every frame. `psytweaks_held` in `psytweaks.h` counts the second and sets `PsyLauncherKey` for one tick of the script. `PsyLauncherWayOut` then goes to the start menu, or back to the museum from a level that was entered there. It also shows the message about the key, with the game's own `PrintMessage`. Multiplayer uses both sticks for its quick menu, but it doesn't have these levels.

## The Disc

`RESOURCE.PAK` holds the files. All numbers are little-endian.

| Offset | Contents |
| :--- | :--- |
| 0 | `0xFEFE0003` |
| 4 | Number of files |
| 12 | For each file: hash of its name, offset divided by 4, size |

There are no names. A name is hashed in lowercase with forward slashes, such as `workps2/levels/cmbt.pl2`, with Bob Jenkins's one-at-a-time hash. Each letter is added as a signed byte.

### `.pl2` Models

The same as a [`.plb`](game-files.md#plb-model), except for:

- **Parts:** the points are PS2 graphics (VIF) packets. Each batch has positions in slot 2, normals in 3, colors in 4, and texture coordinates from 5. In a strip, a batch repeats the last two points of the one before.
- **Collision:** triangle numbers are 3 bytes in place of 4.

What the PC game needs in a part:

- one set of texture coordinates for each texture, and one even without a texture
- colors exactly when part flag `0x40` is set
- tangents when any of the flags `0x960000` is set, or the part has a reflection

Parts that bend with a skeleton aren't converted, so a few characters are missing.

### `.ps2` Textures

`PS2`, a type byte, width, height, and the offset of the palette, then one byte for each pixel. The palette has 256 RGBA colors with bits 3 and 4 of the index swapped, and alpha from 0 to 128. With `0x80` in the type, the pixels are in the order of PS2 graphics memory.
