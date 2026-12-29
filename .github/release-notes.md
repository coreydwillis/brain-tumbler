**Coming from 2.0.3 or older? Uninstall it first.** On Flatpak, run `flatpak uninstall io.github.coreydwillis.PsychonautsLauncher`. On Windows, uninstall Brain Tumbler, then run the new Setup. On a Mac, replace the app, and on Ubuntu, Debian, Mint or Arch install the new package. Settings start fresh, and co-op stories have to be [moved by hand](https://coreydwillis.github.io/brain-tumbler/docs/troubleshooting.html#two-copies-of-brain-tumbler-or-settings-that-are-gone).

**Everyone you play with needs 2.1.8.** 2.1.7 and older can't play with it.

## New since 2.1.7

- **The start menu's multiplayer stays on the same brain.** **Join**, **Profile** and **Host** open without reloading it, and it shows your chosen character.
- **Start menu prompts** say **Single Player** on the New Game, Continue and Load doors, and follow the game's language in French and German.
- **Start menu layout.** You step up onto the Join door like the other doors, it glows like them, and can't walk through the bacon. **Profile**, **Host** and the **Museum** are further from the doors, and the duster sits higher.
- **Accessibility page** in the settings, with the keyboard and controller controls, combat assistance and the **Narrative Combat** preset in one place.
- **Camera shake** can be turned off.
- **Emotes** play the right sounds, and campers can wave.
- **Frame rate limits** can be selected.
- **The multiplayer radar** turns with the camera.
- **Game mode powers** keep their slots after loading.
- **Fewer on-screen messages** in multiplayer.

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

## Not tried

Not tried in the real game, in what's new since 2.1.7:

- The finished build. The new spots and prompts were tried with a changed start menu script on 2.1.7.
- The French and German prompts chosen by the game's language
- The step under the Join door with Raz as your character, and on a Mac, on Linux and in Recomp

If something goes wrong, [open an issue](https://github.com/coreydwillis/brain-tumbler/issues/new/choose).
