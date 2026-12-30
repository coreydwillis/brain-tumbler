# Museum

A room inside Psychonauts that shows how the game changed between its early builds, Xbox, PS2 and PC. It uses the Main Lodge from your own copy of the game, on Windows, Linux and macOS.

It's a fan project. It isn't made or endorsed by Double Fine.

## Visit It

There are two ways in:

- **From the game:** click **Launch**, walk to the duster on the brain, **Museum**, and press the action button.
- **From Brain Tumbler:** open **Settings > Cut Content**, and choose **Visit** under **Museum**.

Walk up to a stand and press the Use button to start a talk. Press Jump, or Use again, for the next page. It ends after the last one, or when you walk away. Quit from the pause menu to go to the main menu.

| Stand | What it covers |
| :--- | :--- |
| Versions | Xbox, PC and PS2, the last disc patch and the 2011 Steam update |
| Meat Circus | What the 2011 update made easier |
| PS2 Test Levels | The 11 leftover levels on the US PS2 disc |
| Xbox, December 2004 | A build from four months before release |
| Xbox, February 2005 | A build from two months before release |

The side door leads to ActionLand, one of the PS2 levels. It opens once you've [added your PS2 disc image](cut-content.md#play-the-levels). Sheegor stands near where you arrive in ActionLand, and takes you back.

Some of the museum is hidden: three displays, and ways into Gravity Cube, Combat Test and Early Nightmares. They're [up on the beams](#secrets-on-the-beams). The ways in open with the same disc image, and Sheegor takes you back from those levels too.

### Prototype Gallery

The gallery uses a separate copy of the ActionLand gym, with more room for exhibits.
To prepare it, add the US PS2 disc under **Settings > Cut Content** first. Then choose
the February 2005 Xbox prototype folder under **Xbox Prototypes** and prepare
**Museum Gallery**. A door appears beside the ActionLand entrance in the lodge.
Sheegor takes you back. Saving remains off during the visit.

The first gallery includes the vault reel and the Meat Circus flaps from the local
February build. Their available PC textures are copied into the separate gallery pack.
The original ActionLand and PC packs remain unchanged. The gallery does not yet play
prototype voices or sounds, or convert Xbox-only textures. The December models need
additional format conversion. No game files are included in Brain Tumbler.

### Prototype animation and sound names

The local December and February Xbox images were compared with the GOG PC
installation by case-insensitive relative name. The December animation index
comes from `scratchdrive.bin`; the February index comes from the level APFs and
the compressed package. The PC index combines its level APFs and main package.
Names alone cannot establish whether two files have identical content.

| Indexed names | December Xbox | February Xbox | PC |
| :--- | ---: | ---: | ---: |
| Animation paths | 2,862 | 3,910 | 3,931 |
| Animation paths absent from the PC index | 13 | 11 | n/a |
| XACT sound banks | 44 | 44 | 42 |
| Wave banks | 55 | 101 | 102 |

The two Xbox builds share the same sound-bank names. Both include
`00_null reverb` and `commontemp`, which have no matching PC sound-bank stem.
The PC uses `.icb` and `.isb` files; Xbox uses `.xsb` and `.xwb`.
February has every PC wave-bank stem except `stfx`. December also has
`commontemp`, and 48 PC wave-bank stems are absent from its disc inventory.
These are filename comparisons, not a comparison of individual voices or audio.

December includes `anims/dartnew/dance02a.jan`,
`anims/dartnew/dance02b.jan` and `anims/dartnew/dance02c.jan`, all absent
from the PC index. Other differences include scene and object animations.
The gallery can use these names to plan exhibits. Playback and Xbox-to-PC
conversion still need verification with the player's own files.

Exhibit definitions live in `PsyMuseumExhibits` in
[`museum.lua`](../brain-tumbler/native/shared/museum.lua). The converter checks model
versions and texture dependencies before adding a model to the gallery. It places the
exhibits on nearby level ground after the player arrives.

**To go back from anywhere in one of these levels,** hold Backspace for a second, or press in both sticks on a controller for a second. On a Mac keyboard, Backspace is the Delete key. A message says so when you arrive. You come back at the side door, as with Sheegor.

**Nothing is saved** in the museum, so your story stays as it was. When you quit to the main menu, saving comes back on and you can continue your story. If you came in by the door, it also comes back on when you load one of your own saves from the journal. Your gameplay options and cheats work in it. It's for single player, with the original game or Recomp. Multiplayer doesn't have it.

## How It Works

### From the Door

The door is on the start menu when the launcher's graphics library is loaded and at least one gameplay option or fix is on, as they are from the start. With an option or fix on, it's also there after a visit that Brain Tumbler started. Multiplayer doesn't have it.

`PsyMuseumAddMenuDoor` in `museum.lua` adds the door. When Raz jumps in, the script sets `PsyMuseumBlockSaves`, and `psytweaks.h` tells the library to turn saving off. Only then does the lodge load, because the game saves by itself when a level starts. The museum's game has the same mark as a leftover level's, `Global.saved.Global.PsyLauncherVisit`. Without the mark, the level is the player's own story, and saving goes back on. While a level is still loading, saving stays as it was. If the script stops with an error in the museum, it's tried again until saving is back on.

A multiplayer room protects saves [in its own way](developer-guide.md#how-one-frame-runs), so neither turns the other's protection off.

On Windows, the file functions in `psysaves_win.h` are replaced when the game starts, and pass everything on until saving is turned off. If they can't be replaced, there's no door.

### From Brain Tumbler

The launcher puts `cut_level_museum` first in `PSY_TWEAKS`, or `cut_level_museum_doors` when ActionLand is ready. That blocks saving the same way as for [a leftover level](cut-content.md#starting-a-level), and the museum doesn't open if it can't.

### In the Lodge

`psytweaks.h` loads [`museum.lua`](../brain-tumbler/native/shared/museum.lua) after the shared tweaks. It loads the lodge from the start menu as a new game, removes the campers, shop and pickups, turns off the story scenes and exits, and adds the stands. The stands use camper models from the lodge. From Brain Tumbler, `PsyLauncherVisit` in the shared tweaks takes the player there and lets them [leave](cut-content.md#leaving-a-level).

A talk uses the game's own speech bubble, with the same `sayLine` call as its characters. The bubble shows the Jump button and closes when it's pressed. If nobody presses anything, the game goes on by itself after 0.7 seconds for each word.

After changing `museum.lua`, run `python3 brain-tumbler/scripts/embed_tweaks.py`, then the [tweak tests](../brain-tumbler/docs/development.md#gameplay-options-and-game-fixes). To change a talk, edit `PsyMuseumStands`. A page is one bubble: up to 170 letters, with no `/`.

### Secrets on the Beams

`PsyMuseumSecrets` lists what's hidden, in the order it's placed. To add, move or take out a secret, change the list. One with a `level` is a way into that level.

The places aren't in the list, because nobody has measured the beams. `PsyMuseumFindBeams` looks for them in the player's own game during the first seconds, with the game's own collision check. A beam is a thin, level surface at least 300 units up, with air under it, room for Raz on top, a roof over it, and no wall between it and the stands. The secrets go on beams of one height, at least 300 units apart. If fewer places are found, the last secrets in the list are left out. If any were hidden, the Versions stand says to look up.

In another level, Sheegor stands on the floor nearest to where Raz lands. The [key](cut-content.md#leaving-a-level) that leaves the level calls `PsyMuseumReturn`, as Sheegor does.

Talks and secrets state confirmed facts plainly. Leave out anything that isn't confirmed, and add its source here:

| Subject | Source |
| :--- | :--- |
| Patch 1.04 | [Worthplaying, October 4, 2005](https://worthplaying.com/article/2005/10/4/news/27953-psychonauts-v104-update-patch-available-now/) |
| The 2011 update | [Worthplaying, September 29, 2011](https://worthplaying.com/article/2011/9/29/news/83483-psychonauts-all-update-adds-achievements-cloud-saves-modified-meat-circus/) |
| Meat Circus values | Scripts of the PS2, Xbox and PC versions, in [issue 231](https://github.com/coreydwillis/brain-tumbler/issues/231) |
| PS2 levels | The US disc, in [Cut Content](cut-content.md) |
| Xbox builds, Raz's dances and Milla's props | Both builds, in [issue 261](https://github.com/coreydwillis/brain-tumbler/issues/261) |
| Platforms on the burning climb | The PC version's script, in [issue 231](https://github.com/coreydwillis/brain-tumbler/issues/231) |
| Files without names, and the level with no lights | The US disc, in [Cut Content](cut-content.md#the-disc) |

The plan is in [issue 263](https://github.com/coreydwillis/brain-tumbler/issues/263).
