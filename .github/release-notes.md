This version fixes how co-op starts and what happens when someone joins during a cutscene. It also shows how many people are playing online.

You need your own copy of the game from GOG or Steam.

Everyone in a multiplayer game should update. You can still play with someone on 2.0.0, but joining their game can take 30 seconds longer, and they don't get the co-op fixes.

## Co-op

- A new story starts where the game does: the opening movie plays for the host, then everyone starts in the Kids' Cabins. Before, it started in the main camp. To skip the movie, turn off **Opening Story Movie** when you host.
- A saved story continues in its last level, without the movie.
- If the host is still in the menu or watching the movie, players who join wait for them. Before, they could end up in the camp alone.
- Starting a conversation no longer starts it for everyone else. Changes that others make to the level, and teleports, wait until your own cutscene ends.
- If a cutscene never ends, type `/unstuck` in the chat.

## Everything else

- The **Multiplayer** button shows how many people are playing online. It counts public games.
- In the game's **Join** list, the games come first, right under the switch between online and local games. Join by Code, Search, Show and Sort are below them.
- The Linux app starts on systems with GTK 4.12.

## Download

| System | File |
| :--- | :--- |
| Windows | `Brain_Tumbler_..._Windows_Setup.exe` |
| Mac | `Brain_Tumbler_..._macOS.dmg` |
| Steam Deck, Bazzite and other Flatpak systems | `Brain_Tumbler_..._Linux.flatpak` |
| Ubuntu, Debian, Mint | `Brain_Tumbler_..._Linux_amd64.deb` |
| Arch | `psychonauts-launcher-...-x86_64.pkg.tar.zst` |

The `psycoopdx-*.tar.gz` files are only for starting multiplayer from a terminal.

Install it over 2.0.0. Your settings and saves stay. The app shows 2.0.1, and the game shows Multiplayer v1.10.1 in **Options**.

## What was tested

GitHub's machines installed this version's code over 2.0.0 on Windows and as a Flatpak, and opened the app on a Mac. They started a stand-in for the game and checked co-op, joining and the new list with it.

## Not tried in the real game

- The opening movie followed by the Kids' Cabins
- Joining during the movie, and joining, skipping or leaving during a cutscene
- Continuing a saved story without seeing finished cutscenes again
- `/unstuck` in a cutscene that won't end
- The new order of the join list
- The player count with several real games open
- The Linux app on a system with GTK 4.12

If something goes wrong, [open an issue](https://github.com/coreydwillis/brain-tumbler/issues/new/choose).
