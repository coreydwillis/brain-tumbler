This version makes co-op start together and saves easier to understand, makes rounds fairer, and cleans up the game modes.

**Everyone in a multiplayer game needs this version.** 2.0.2 and older can't join 2.0.3 games, and 2.0.3 can't join theirs.

None of the new gameplay has been tried in the real game yet. You need your own copy of the game from GOG or Steam.

## Co-op

- **Everyone starts together.** A new story first opens a waiting room in the Main Grounds. When everyone picks **I'm Ready** in the `F2` menu, the opening movie plays for all players and the story starts in the Kids' Cabins. The host can press `F10` to start without waiting, or turn off **Wait for Everyone** in the rules.
- **Save slots are easy to see.** **Play Co-op** shows three slots with the area, rank and time of each, and **Play Without Saving**. Before, co-op didn't save unless the host found the setting for it.
- In the game, the host sees which slot the story saved in. **Save the Story** in the `F2` menu shows the slot and when it last saved.

## Rounds

- The host starts a round. It no longer starts because a second player joined. **Start a Round** can start it at a number of players instead.
- There are 30 seconds between rounds instead of 10. The host can change that, or start each round themselves.
- In Floor Is Lava, everyone starts together at the lowest place on the map, after a countdown.
- Losing all your health works the same in every mode with rounds. You turn into a figment and come back after 5 seconds. In Battle Royale you're out.
- Figments fly at a steady speed instead of zooming around.
- You can't start conversations with characters in the competitive modes.

## Game modes

- There are 14 modes instead of 18. Psychic Tag is now part of Hot Potato, Bounty Hunt is part of Psychic Crown, Censor Infection is part of Hide & Seek, and Dodgeball is part of Battle Royale.
- **King of the Mind:** hits shove players without hurting them, and nobody scores while the beacon is shared.
- **Freeze Tag:** Taggers wait 8 seconds at the start, and bigger groups get more Taggers.
- **Mental Race:** after someone wins, the others have 20 seconds to finish.
- **Figment Hunt and Scavenger Hunt:** everyone starts at the same time.
- **Capture the Brain:** a tie gets one more minute, and the next brain wins.
- **Boss Rush:** Linda the Lungfish should now appear. The other bosses' scenes play too.

## Menus and app

- **Read the Rules** in the `F2` menu, or `/rules` in chat, shows any player what the host has set. A small pop-up shows the rules when you join and when they change. The host can turn it off.
- There's more space between the sections of the menus, and **Choose a Character** says who each character is.
- On Mac, controller buttons no longer reach the game while a menu is open.
- The online player count refreshes every 10 seconds while nobody is online, and every 30 seconds after that.

## Install

If you have 2.0.0 or newer, open the app and update from the notice on the front page. The Flatpak shows one command to run. Otherwise, download it and install it over the version you have:

| System | File |
| :--- | :--- |
| Windows | `Brain_Tumbler_..._Windows_Setup.exe` |
| Mac | `Brain_Tumbler_..._macOS.dmg` |
| Steam Deck, Bazzite and other Flatpak systems | `Brain_Tumbler_..._Linux.flatpak` |
| Ubuntu, Debian, Mint | `Brain_Tumbler_..._Linux_amd64.deb` |
| Arch | `psychonauts-launcher-...-x86_64.pkg.tar.zst` |

The Windows files aren't signed yet, so your browser or Windows may warn about them. [What to do about it](https://coreydwillis.github.io/brain-tumbler/docs/troubleshooting.html).

The `psycoopdx-*.tar.gz` files are only for starting multiplayer from a terminal. Your settings and saves stay. The app shows 2.0.3, and the game shows Multiplayer v1.11.0 in **Options**.

## What was tested

GitHub's machines installed this version's code over 2.0.0 on Windows and as a Flatpak, and opened the app on a Mac. They ran the multiplayer code against a stand-in for the game.

## Not tried in the real game

- The waiting room, and the opening movie playing from inside a level
- The save slot list, and going on with a saved story
- Where Floor Is Lava starts you on each map, and whether there's a way up
- How figments fly, and coming back after losing all your health
- Linda and the other bosses in Boss Rush
- The changed and combined game modes
- The rules pop-up during play
- Controllers in the menus on a Mac

The finished files on this page weren't tried on a real computer before they were published, and neither was updating to them from inside the app.

If something goes wrong, [open an issue](https://github.com/coreydwillis/brain-tumbler/issues/new/choose).
