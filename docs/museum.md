# Museum

A room inside Psychonauts that shows how the game changed between its early builds, Xbox, PS2 and PC. It uses the Main Lodge from your own copy of the game, on Windows, Linux and macOS.

It's a fan project. It isn't made or endorsed by Double Fine.

## Visit It

1. In Brain Tumbler, open **Settings > Cut Content**.
2. Under **Museum**, choose **Visit**.
3. Walk up to a stand and press the Use button to read it. Press it again for the next page.

| Stand | What it covers |
| :--- | :--- |
| Versions | Xbox, PC and PS2, the last disc patch and the 2011 Steam update |
| Meat Circus | What the 2011 update made easier |
| PS2 Test Levels | The 11 leftover levels on the US PS2 disc |
| Xbox, December 2004 | A build from four months before release |
| Xbox, February 2005 | A build from two months before release |

The side door leads to ActionLand, one of the PS2 levels. It opens once you've [added your PS2 disc image](cut-content.md#play-the-levels). Sheegor stands near where you arrive in ActionLand, and takes you back.

**Nothing is saved** in the museum, so your story stays as it was. Close the game to go back to your story. Your gameplay options and cheats work in it. It's for single player, with the original game. The Recomp engine and multiplayer don't have it.

## How It Works

The launcher puts `cut_level_museum` first in `PSY_TWEAKS`, or `cut_level_museum_doors` when ActionLand is ready. That blocks saving the same way as for [a leftover level](cut-content.md#starting-a-level), and the museum doesn't open if it can't.

`psytweaks.h` then loads [`museum.lua`](../brain-tumbler/native/shared/museum.lua) after the shared tweaks. It loads the lodge from the start menu as a new game, removes the campers, shop and pickups, turns off the story scenes and exits, and adds the stands. The stands use camper models from the lodge.

After changing `museum.lua`, run `python3 brain-tumbler/scripts/embed_tweaks.py`, then the [tweak tests](../brain-tumbler/docs/development.md#gameplay-options-and-game-fixes). To change a panel, edit `PsyMuseumStands`. A page fits about 350 letters.

Panels state confirmed facts plainly. Leave out anything that isn't confirmed, and add its source here:

| Panel | Source |
| :--- | :--- |
| Patch 1.04 | [Worthplaying, October 4, 2005](https://worthplaying.com/article/2005/10/4/news/27953-psychonauts-v104-update-patch-available-now/) |
| The 2011 update | [Worthplaying, September 29, 2011](https://worthplaying.com/article/2011/9/29/news/83483-psychonauts-all-update-adds-achievements-cloud-saves-modified-meat-circus/) |
| Meat Circus values | Scripts of the PS2, Xbox and PC versions, in [issue 231](https://github.com/coreydwillis/brain-tumbler/issues/231) |
| PS2 levels | The US disc, in [Cut Content](cut-content.md) |
| Xbox builds | Both builds, in [issue 261](https://github.com/coreydwillis/brain-tumbler/issues/261) |

The plan is in [issue 263](https://github.com/coreydwillis/brain-tumbler/issues/263).
