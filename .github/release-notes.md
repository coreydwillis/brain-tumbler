**Coming from 2.0.3 or older? Uninstall it first.** On Flatpak, run `flatpak uninstall io.github.coreydwillis.PsychonautsLauncher`. On Windows, uninstall Brain Tumbler, then run the new Setup. On a Mac, replace the app, and on Ubuntu, Debian, Mint or Arch install the new package. Settings start fresh, and co-op stories have to be [moved by hand](https://coreydwillis.github.io/brain-tumbler/docs/troubleshooting.html#two-copies-of-brain-tumbler-or-settings-that-are-gone).

**Everyone you play with needs 2.1.7.** Update together, because 2.1.6 and older can't play with it.

## New since 2.1.6

- **One start menu for everything.** **Launch** opens the game's brain with its own New Game, Continue and Load doors, plus a door to **Join Multiplayer** and objects on the brain: a luggage tag for **Profile**, bacon for **Host Multiplayer** and a duster for the **Museum**. Turn on **Standard Brain** in **Gameplay** for the original menu, which has no multiplayer or museum.
- **Web Busters** is a new first-person mode for 2 or more players, on 13 maps. Dust more purple cobwebs than anyone else with the Cobweb Duster. On a tie, whoever reached that many first wins. Mouse speed, controller speed, field of view and invert are in the main menu's options and `/look`.
- **The radar** had left and right swapped in every mode.
- **Losing a round no longer crashes the game.** Whoever was knocked out could crash in Battle Royale and other modes that put players out, as host or guest.
- **The rules pop-up** has a new layout and plainer wording in every mode.
- **Room bans** still apply after a player changes their name. `/banlist` and `/unban <player>` are new.
- **Emotes.** All 100 characters have their own animation for each of the 8 emotes.
- **Animals only a guest could see** attacking are fixed, and players no longer stand inside each other on the brain or in cutscenes.
- **Leaving the museum's levels.** Hold **Backspace** (**Delete** on a Mac), or both sticks, for one second.
- **Recomp** offers to rebuild an older build before the game starts.
- **Recomp on a Mac** takes **Option** with a number for the multiplayer hotkeys.
- **Smoother multiplayer.** The game does less work every frame with other players around.
- **Character Shadow Resolution** on a new Mac install now starts at **Default (1x)**.

## Known problem

- **Purple ground in Recomp on a Mac** with **Character Shadow Resolution** above **Default (1x)**. If you installed an earlier version, set it to **Default (1x)**. [Follow it here](https://github.com/coreydwillis/brain-tumbler/issues/384).

## Install

| System | File |
| :--- | :--- |
| Windows | `Brain_Tumbler_..._Windows_Setup.exe` |
| Mac | `Brain_Tumbler_..._macOS.dmg` |
| Steam Deck, Bazzite and other Flatpak systems | The [Linux page](https://coreydwillis.github.io/brain-tumbler/linux.html) |
| Ubuntu, Debian, Mint | `Brain_Tumbler_..._Linux_amd64.deb` |
| Arch | `brain-tumbler-...-x86_64.pkg.tar.zst` |

On Flatpak systems, use the Linux page instead of the `.flatpak` file here. The file only gets updates once a version is official. The page can take a few minutes to show a new version.

The Windows files aren't signed yet, so your browser or Windows may warn about them. [What to do about it](https://coreydwillis.github.io/brain-tumbler/docs/troubleshooting.html#your-browser-or-windows-warns-about-the-download).

The `brain-tumbler-multiplayer-*.tar.gz` files are only for starting multiplayer from a terminal.

## What was tested

In the real game on Windows with the Steam version, a test build of 2.1.7:

- The new start menu showed **Join**, **Profile**, **Host** and **Museum**, and each opened. New Game, Continue and Load showed their own prompts, and **Standard Brain** showed the original menu.
- Two copies on one computer hosted and joined, and played Web Busters. Knocked out in Battle Royale, neither the host nor the guest crashed.
- The rules pop-up, getting back in after leaving, a ban after a name change, `/banlist`, `/unban` and the Wave emote worked.
- No save file changed.

## Not tried

Not tried in the real game, in what's new since 2.1.6:

- The new start menu on the GOG version, Linux or Mac, in Recomp, or with a controller, and playing on from its New Game, Continue and Load doors
- The other seven emotes, and leaving a museum level by holding Backspace
- Web Busters on a Mac or the original Linux game, with a controller, on ladders, rails and ledges, joining mid-round, another player leaving mid-round, the duster's final place on the screen, the look settings, the maps BBA2, NIMP, MILL, WWMA, BVRB and MCTC, and the fix for jitter on a Mac

If something goes wrong, [open an issue](https://github.com/coreydwillis/brain-tumbler/issues/new/choose).
