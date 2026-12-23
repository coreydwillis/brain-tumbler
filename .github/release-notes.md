Brain Tumbler is one app for playing Psychonauts alone or online. It replaces Psychonauts Launcher and PsyCoopDX. You need your own copy of the game from GOG or Steam.

This is the first full release. Everyone in a multiplayer game needs this version.

## What's new

- The front page has two big buttons, **Single Player** and **Multiplayer**. Multiplayer is included, so there's nothing else to install.
- Bug fixes and better graphics are on from the start. Your screen size and controller prompts are set for you. Every option is still in **Settings**.
- Single player and multiplayer have the same cheats, gameplay options and fixes.
- Hosting is online from the start. If you want local games only, choose **My Network Only**.
- Set up a game to host in the app, on the new **Hosting** tab, then press **Start Hosting**. You can save the setup to a file, open one from a friend, or use it for a dedicated server.
- In the game, **Host a Game** starts with **Play Co-op**, **Other Game Modes** and **Advanced**. Advanced has every setting.
- When someone joins with a different multiplayer version, the game says who has to update.
- In rounds where players are knocked out, they fly around as figments until it's over, and the winner gets time to celebrate.
- Recomp can be built from the app on Mac and Linux, including in the Flatpak. **Start Fresh** builds it again from nothing. Your saves and your copy of the game stay.
- The front page tells you when there's an update. Windows and Mac install it with one click. The Flatpak gives you one command to run.

New since 2.0.0-rc.1:

- A new Flatpak replaces the one you have, and app stores like Bazaar show its icon, description and version.
- If the 32-bit files that the Linux game needs are missing, the Flatpak shows the command that installs them.
- On Linux with desktop scaling, the launcher picks your screen's real resolution. A wrong size saved by an earlier version is corrected once.
- **Single Player** and **Multiplayer** show that the game is starting, then that it's running, and can't be pressed twice. If the game doesn't start, the app says so.
- On Linux, a hosted game stays listed while the game's window is hidden.
- On Linux, you can pick GOG's Windows installer for Recomp. Before, the window for picking it showed no files.
- On Mac, **Single Player** starts the game from the folder its data is in. Before, the game could stop with a crash report.
- On Mac and Linux, **Multiplayer** works when single player is set to Recomp. It uses your original copy of the game.

## Download

| System | File |
| :--- | :--- |
| Windows | `Brain_Tumbler_..._Windows_Setup.exe` |
| Mac | `Brain_Tumbler_..._macOS.dmg` |
| Steam Deck, Bazzite and other Flatpak systems | `Brain_Tumbler_..._Linux.flatpak` |
| Ubuntu, Debian, Mint | `Brain_Tumbler_..._Linux_amd64.deb` |
| Arch | `psychonauts-launcher-...-x86_64.pkg.tar.zst` |

The `psycoopdx-*.tar.gz` files are only for starting multiplayer from a terminal.

If you installed a test Flatpak that didn't come from this page, remove it first: `flatpak uninstall io.github.coreydwillis.PsychonautsLauncher//master`. Your settings and saves stay.

## What was tested

In the real game, 2.0.0-rc.1 started on Windows and Linux, and a game hosted on Windows was joined from a Mac. Online play also worked on Linux in a test build of this version.

GitHub's machines installed the app on Windows and Ubuntu, installed the Flatpak over 2.0.0-rc.1, and opened the app on a Mac. They pressed both buttons and started a stand-in for the game, which got the right settings and files.

Those checks ran on builds of the same code. The finished files on this page weren't tried on a real Windows, Mac or Linux computer before they were published.

## Not tried in the real game

- Linux and Mac playing together
- Hosting from the **Hosting** tab, hosting files, and the new **Host a Game** menu
- Playing as a figment, the winner's celebration, and the message about different versions
- Most bug fixes, cheats and gameplay options, and how the graphics look and run
- Leaving the map during a round, which should put you back
- Single player on a Mac, Intel Macs, and the Steam Deck
- Installing from a GOG backup installer, and playing Recomp from the Flatpak
- **Start Fresh** on a Mac

If something goes wrong, [open an issue](https://github.com/coreydwillis/brain-tumbler/issues/new/choose).
