Co-op players share one purse and can lose a fight together, and Apple Silicon Macs start in Recomp, the newer engine. These notes cover everything since 2.0.3.

**Coming from 2.0.3 or older? Uninstall it first.** The app's folders and IDs have new names, so this version can't take over from it. Your settings start fresh. See [Moving from 2.0.3 or older](#moving-from-203-or-older). From 2.1.0 or newer, update as usual.

**Everyone you play with needs 2.1.7.** Update together, because 2.1.6 and older can't play with it.

Some of it hasn't been tried by two players in the real game yet. See [Not tried](#not-tried). You need your own copy of Psychonauts from GOG or Steam.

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

## New since 2.1.5

- **One purse for everyone.** Arrowheads, PSI cards, PSI cores and cobwebs belong to the whole room. What anyone finds or spends counts for everyone, and what's spent stays spent.
- **Co-op fights can be lost.** Reviving a teammate takes 3 seconds of staying close, and starts over if you get hit. Enemies leave downed players alone. When everyone is down, the fight is lost. The host picks **Revive Time**, from instant to 5 seconds.
- **Loading together.** In a co-op story, everyone loads the next area at the same time as the host, not after.
- **Getting back in.** A player who drops out while their computer is busy rejoins right away.
- **One story, one slot.** When the host of a co-op story leaves, the next host saves it in the slot that already has it. Guests can pick **Keep a Copy of This Story** in the `F2` menu, or **Update My Save** when they have an older one, and host from it another time.
- **Everything collected counts for late joiners,** in every area and not only the one they arrive in.
- **See a room before you join by code.** A code, an invite or a saved room shows the room's name, host, mode, players and ping first. A password is asked for there.
- **Encrypted LAN and direct IP games,** like online ones. `/invite` shows a host code, and friends see the same one when they join. Added to an address, as in `192.168.1.5#CODE`, it makes sure they join you and nobody else.
- **Show Framerate,** under **Display**, shows the frames per second in the top left corner, in single player and multiplayer. It's off by default and works in Recomp too.
- **Cut levels** say so on the start menu when one didn't load.
- **Confusion clouds** show where they land when another player throws one.
- **Recomp by default on Apple Silicon Macs.** Brain Tumbler looks for GOG's Windows installer and builds Recomp by itself, also after an update. **Your saves from the original Mac version don't show up in Recomp.** They aren't changed. To go back to them, click **Choose Game** and pick **Original Mac Version**. Intel Macs still start with the original, and can choose Recomp.
- **Launch.** The play button says **Launch** on every system, whichever version is selected.
- **Problem reports.** **Settings > Menu > Advanced > Make a Problem Report** saves one file for an issue, without names, chat, addresses or room codes in it. It isn't sent anywhere.

## Known problem

- **Purple ground in Recomp on a Mac.** Parts of the ground turn purple with **Character Shadow Resolution** on anything but **Default (1x)**. New installs now start there. If you installed an earlier version, set it to **Default (1x)**. [Follow it here](https://github.com/coreydwillis/brain-tumbler/issues/384).

## New in 2.1.5

- **Your single player saves are safe.** Joining or hosting a room no longer overwrites your autosave. **Journal > Save** is off in rooms and says so. Saving is back at the start menu.
- **Multiplayer in Recomp.** On Linux and Apple Silicon Macs, **Multiplayer** plays in Recomp when that's the version you chose. If you built Recomp with 2.1.4 or older, it has to be built again first. A Mac does that by itself. Until then, Multiplayer starts the original game.
- **Every setting works in Recomp,** the same as on Windows.
- **Turning off bloom on Windows** can no longer freeze the game.
- **The museum.** A talk-to-it museum level you open from the game's start menu. Nothing is saved in there.
- **When the host leaves a co-op story,** the next host's game goes on saving it. Their own stories stay as they are.
- **Earlier saves.** Each co-op slot keeps its last five. Go back to one in **Host a Game > Play Co-op > Earlier Saves**.
- **Losing your own connection on a LAN** no longer leaves you hosting a second copy of the game. You go back to the group's game when the connection returns.
- **Scavenger Hunt** puts the items in different places each time.
- **More players on the brain.** The multiplayer menu shows up to 8 others instead of 6, and their moves make no sound.
- **The radar** no longer covers the ability icons, the ammo count or dialogue. It's at the left edge now.
- **The online list** leaves out rooms from copies and test builds. Friends can still join them by room code.

## Everything else since 2.0.3

### Multiplayer

- **Co-op story.** A new story starts with the opening movie and the Kids' Cabins. The host leads the way between areas, and the others follow once their own scenes end. When the host leaves, they see where it's going, and a player who gets there first is no longer sent back. To explore separately, choose Free-Roam Hangout.
- **Your character in cutscenes.** Scenes played live show the character you picked instead of Raz. Turn off **Profile > My Character in Cutscenes** to see Raz. Movies stay as they were. If you turned it off in 2.1.2 or 2.1.3, turn it off once more.
- **New installs** with no saved game now open the multiplayer menu. Before, the game went straight into its opening.
- **Mac menus.** Keyboard, mouse and controller work in the multiplayer menu without extra permissions.
- **Campers keep to their own paths.** In co-op, campers and other story characters no longer turn away and follow another player.
- **Room after a cutscene.** Co-op players no longer end up inside each other after a scene, a level change or a respawn. Each one gets their own place beside the others, checked for walls, ledges and water. `/tp`, `/bring` and the Team Checkpoint do the same.
- **Crash at movies on Windows.** Multiplayer no longer crashes the game when a story scene plays a movie, for example on the way to Basic Braining. In single player, Fix Known Bugs now waits for those movies to end too.
- **Green rings** no longer stay under other players.
- **Other players' moves** show their effects again, and for as long as in the game: slams, double jumps, the third melee hit, PSI powers and getting hit. Slams from the levitation ball, charged slams, being knocked out, coming back and climbing a ledge show theirs too.
- **Names over players**, pings and portal labels were drawn too far right and down on any screen larger than 640x480. They should now be where they belong.
- **Party Playlist.** Turning it on in Hangout starts the first mode once 2 players are there. In a playlist, a team has 10 minutes to beat a boss. In Co-op, the playlist waits for `/nextmode`.
- **Full rooms.** If your internet connection has no place left in an online room, the game says so and joins when a place opens.
- **Dropping out.** If your connection drops, you get back into a locked or full room for 5 minutes, with your wins and score. The countdown shows the time really left and who is hosting now.
- **Story progress.** Every change reaches everyone, once. Joining late no longer announces every old goal.
- **Steady timers.** Being downed, healing and boss effects last as long at any frame rate. Hosting on Windows keeps going while the game draws nothing, such as during a long load.
- **Unlisted rooms** (**Friends I Invite**) get longer codes that nobody can guess.
- **Game modes.** Someone who joins a Freeze Tag round shares the win only after half of it. Progress bars follow the host's round times. Boss Rush says when a run was lost.
- **Mods.** One that gets stuck is stopped, and turned off after 3 times. Guests' games can set only their own values, so mods that let them set more need `psy_allow_guest_value`.

### Launcher

- **Leftover levels.** **Settings > Cut Content** converts 11 test levels and early maps from your own US PS2 disc image and starts them, with a progress bar while it converts. Quitting one from the pause menu goes to the normal main menu, with saving on again. [How it works](https://coreydwillis.github.io/brain-tumbler/docs/cut-content.html).
- **Original Meat Circus.** **Settings > Gameplay** and the host's rules can undo most of what the 2011 update made easier in Meat Circus. Off at first. [What changes](https://coreydwillis.github.io/brain-tumbler/docs/how-it-works.html#gameplay-options).
- **Museum.** **Settings > Cut Content > Visit** opens a room in the game about how Psychonauts changed between its early builds, Xbox, PS2 and PC. Each stand is a conversation with several pages, and more is hidden up on the beams. [How it works](https://coreydwillis.github.io/brain-tumbler/docs/museum.html).
- **Closing the game on Windows** after multiplayer no longer ends in a hidden crash.
- **GOG on Windows.** The game no longer fails to start with an error about administrator rights.
- **Saves on Windows.** **Journal > Save** in a leftover level no longer erases the slot you pick, as it did in 2.1.1 to 2.1.3.
- **Game preferences.** Brain Tumbler no longer changes the game's `savegameprefs.ini`. On Windows, starting multiplayer no longer repeats sections in a profile's settings.
- **Field of view.** The recommended setting is now 90 degrees, down from 115.
- **Shorter Settings menu.**
- **Settings on Windows.** Notes and descriptions are no longer cut off or covered by buttons, at any window size or display scaling. The gaps between settings are even.
- **Linux updates.** **Update Now** installs the new version and offers **Restart Now**, with no Terminal. Bazaar and other app stores can update it too.
- **Windows updates** remove files the new version no longer has.
- **Recomp on Linux and Mac.** It has sound (music, voices and effects, without reverb) and plays the game's movies. It adds controllers and rumble, prepares shaders in the background, and follows your fullscreen, VSync and texture settings.

### Name and downloads

- **One name everywhere.** Files, folders, settings and invite links now say Brain Tumbler. Invite links start with `braintumbler://`.
- **Check your download.** Every file has a GitHub attestation that shows it was built by this project. [How to check it](https://coreydwillis.github.io/brain-tumbler/docs/code-signing.html).

## Moving from 2.0.3 or older

Don't update from inside the old app. Do this instead:

- **Windows:** uninstall Brain Tumbler, then run the new Setup.
- **Flatpak:** run `flatpak uninstall io.github.coreydwillis.PsychonautsLauncher`, then install the new one as shown below.
- **Mac:** replace the app in Applications.
- **Ubuntu, Debian, Mint and Arch:** install the new package. It replaces the old one.

Set your options again after that. Single-player saves belong to the game and stay where they are. Co-op stories have to be moved by hand: [how to keep them](https://coreydwillis.github.io/brain-tumbler/docs/troubleshooting.html#two-copies-of-brain-tumbler-or-settings-that-are-gone).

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

In the real game on Windows with the GOG version, a test build of 2.1.4 showed the picked character in cutscenes and no green rings. The museum opened and led back, campers kept to their paths, and saving and resuming a co-op story seemed right.

Hosting a game and joining one with the launcher's settings worked there too, 5 times out of 5 each.

All 11 leftover levels loaded there too, and no save file changed. They weren't played through. Early Lungfishopolis Arena crashed once in 28 starts, and the cause isn't known.

GitHub's machines test the rest without the game. They install and open the app, and run multiplayer against a stand-in for the game.

On a Mac, Recomp has sound and plays the game's movies. On Linux, two copies of Recomp on one computer hosted, joined, moved and chatted, and one took over when the host closed.

The museum's door, and keeping the autosave in a room, worked on Windows in earlier builds.

## Not tried

Not tried in the real game, in what's new since 2.1.6:

- The new start menu on the GOG version, Linux or Mac, in Recomp, or with a controller, and playing on from its New Game, Continue and Load doors
- The other seven emotes, and leaving a museum level by holding Backspace
- Web Busters on a Mac or the original Linux game, with a controller, on ladders, rails and ledges, joining mid-round, another player leaving mid-round, the duster's final place on the screen, the look settings, the maps BBA2, NIMP, MILL, WWMA, BVRB and MCTC, and the fix for jitter on a Mac

Nothing that was new in 2.1.6 had been tried in the real game when it came out:

- Buying and trading with a second player in the room, and the number changing while the store is open
- A boss fight with one of two players down, and whether 3 seconds is the right time for a rescue
- Two players loading from the Kids' Cabins to Basic Braining and on, and both seeing the opening scene
- Rejoining after a computer was busy for longer than 8 seconds
- A Confusion cloud from another player
- Hosting a co-op story from a guest's copy, and updating an older save from the host's
- The room card, and an invite that opens it
- An encrypted LAN or direct IP game between two computers, and a host code in an address
- The framerate display during play, cutscenes and movies, after Alt+Tab on Windows, in photo mode and in Recomp
- The message about a cut level that didn't load
- Recomp built by the Mac app from a real GOG installer, and the questions macOS asks about folders
- A problem report after a real crash

No test in the real game has been recorded for these either:

- A whole co-op story with two players: puzzles, bosses and the ending
- The fix for the crash at movies on Windows, and following the host to the next area
- Co-op players spreading out after a cutscene
- The effects of other players' moves
- Getting back into a room after the connection drops, and hosting while the game is minimized
- Opening multiplayer on a new install, and the Mac menu fix
- The GOG fix on Windows
- Leftover levels on Linux, Mac or Steam
- Original Meat Circus, alone or with other players
- Controllers, rumble and any of the settings with Recomp
- Multiplayer in Recomp on a Mac, between two computers, or with someone on the original game
- Recomp on an Intel Mac
- Recomp from an installed Linux package
- Save being off in rooms, and the museum's door, in their finished versions
- Saving a co-op story after the host leaves, going back to an earlier save, and going back to the host's game after losing a LAN connection
- The museum on Linux or Mac, or with a controller
- The radar's new place during dialogue and boss fights
- Removing 2.0.3 and installing this on someone's own computer, or moving a co-op story by hand
- Installing or updating in Bazaar
- Quitting a leftover level or the museum to the main menu, the museum's talks, and what's hidden on its beams
- The Party Playlist with real players
- The new place for names, pings and portal labels
- Several computers behind one internet connection in the same room

If something goes wrong, [open an issue](https://github.com/coreydwillis/brain-tumbler/issues/new/choose).
