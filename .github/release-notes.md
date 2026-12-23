Brain Tumbler is one app for playing Psychonauts alone or online. It replaces Psychonauts Launcher and PsyCoopDX. You need your own copy of the game from GOG or Steam.

This is a test version of 2.0. It passed the automatic checks, but nobody has played the real game with it yet.

## What's new

- The front page has two big buttons, **Single Player** and **Multiplayer**. Multiplayer is included, so there's nothing else to install.
- Bug fixes and better graphics are on from the start. Your screen size and controller prompts are set for you. Every option is still in **Settings**.
- Single player and multiplayer have the same cheats, gameplay options and fixes.
- Enhanced graphics and controller settings now work in multiplayer on Linux and Mac.
- On current versions of macOS, the app looked for some of the game's functions in the wrong file. It now looks in the game.
- The Ubuntu, Debian and Arch packages install a drawing library that the front page needs for its pictures.
- The Mac app opens on Intel Macs. The betas only opened on Apple Silicon.

## Download

| System | File |
| :--- | :--- |
| Windows | `Brain_Tumbler_..._Windows_Setup.exe` |
| Mac | `Brain_Tumbler_..._macOS.dmg` |
| Steam Deck and other Flatpak systems | `Brain_Tumbler_..._Linux.flatpak` |
| Ubuntu, Debian, Mint | `Brain_Tumbler_..._Linux_amd64.deb` |
| Arch | `psychonauts-launcher-...-x86_64.pkg.tar.zst` |

The `psycoopdx-*.tar.gz` files are only for starting multiplayer from a terminal.

## What was tested

GitHub's machines installed the app on Windows and Ubuntu and opened it on a Mac. They pressed both buttons and started a stand-in for the game. It got the right settings, the graphics library, and the multiplayer mod only for **Multiplayer**. On Windows, updating from the first beta and uninstalling were tested too. Hosting, joining and the game modes were tested without the game.

## Not tried in the real game

- Starting the real game from this version, alone or in multiplayer
- The bug fixes, cheats and gameplay options, and how the graphics look and run
- Leaving the map during a round, which should put you back
- The Mac version on a real Mac, Intel or Apple Silicon, and the Steam Deck
- Installing from a GOG backup installer, and building a Recomp version from the app
