**Coming from 2.0.3 or older? Uninstall it first.** On Flatpak, run `flatpak uninstall io.github.coreydwillis.PsychonautsLauncher`. On Windows, uninstall Brain Tumbler, then run the new Setup. On a Mac, replace the app, and on Ubuntu, Debian, Mint or Arch install the new package. Settings start fresh, and co-op stories have to be [moved by hand](https://coreydwillis.github.io/brain-tumbler/docs/troubleshooting.html#two-copies-of-brain-tumbler-or-settings-that-are-gone).

**Everyone you play with needs 2.1.8.** Update together, because 2.1.7 and older can't play with it.

Much of this hasn't been tried in the real game yet. See [Not tried](#not-tried).

## New since 2.1.7

### Start Menu

- **Join**, **Profile** and **Host** open on the same brain, without reloading it, and it shows your chosen character.
- **Join a Game** in the launcher goes straight to that panel.
- You step up onto the **Join** door like the other doors, and it glows like them. You can't walk through the bacon. **Profile**, **Host** and the **Museum** are further from the doors.
- The New Game, Continue and Load doors say **Single Player**, and the prompts are in French or German when the game is.
- The camera follows you again after the opening walk.

### Settings

- An **Accessibility** page with keyboard and controller bindings, camera and controller options, subtitles, combat assistance and a **Narrative Combat** preset. **Camera shake** can be turned off.
- Volume controls for master, effects, music and voice.
- Frame rate limits.

### Multiplayer

- **Soundtrack radio:** the host picks and queues tracks, with shuffle, repeat and auto advance.
- **Play history:** an optional profile of your play time, rounds and wins, kept only on your computer.
- You can see more in the world: the Battle Royale safe zone, frozen runners, the Hot Potato holder, Hide and Seek seekers, team colors in Capture the Brain, and other players' levitation and shields.
- **Scavenger Hunt** has marker rules, hints and the option to reuse the last hunt's spots.
- The radar turns with the camera, game mode powers keep their slots after loading, and there are fewer on-screen messages.
- Several emotes have sounds and animations that fit better.

### Other

- **Original Meat Circus** also brings back the rising water and the climbing camera.
- Lua mods can show versions and requirements (`/mods`), and there's a tool to check and pack them.
- Recomp on a Mac keeps shadows at the original size, to avoid purple ground.

## Known problem

- A guest's game crashed once in Battle Royale after switching between the Boathouse and Campgrounds. [Follow it here](https://github.com/coreydwillis/brain-tumbler/issues/416).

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

- The Join door was tried in the real game on Windows. Most of what was added after it wasn't, including the radio, the new mode markers, play history, the Meat Circus water, Join a Game in the launcher, and the volume and subtitle controls
- Mac, Linux and Recomp in the real game

If something goes wrong, [open an issue](https://github.com/coreydwillis/brain-tumbler/issues/new/choose).
