**Update together when playing multiplayer.** Use the same Brain Tumbler version as the host.

**Coming from 2.0.3 or older? Uninstall it first.** On Flatpak, run `flatpak uninstall io.github.coreydwillis.PsychonautsLauncher`. On Windows, uninstall Brain Tumbler, then run the new Setup. On a Mac, replace the app, and on Ubuntu, Debian, Mint or Arch install the new package. Settings start fresh, and co-op stories have to be [moved by hand](https://coreydwillis.github.io/brain-tumbler/docs/troubleshooting.html#two-copies-of-brain-tumbler-or-settings-that-are-gone).

## Highlights since the last stable release

### Launcher and game content

- Detect the original PC CD edition and support backing up and restoring the 1.04 patch.
- Restore the shared brain after single player and return from Museum exhibits to the lodge, including after quitting to title.
- Keep a separate punch key available in Web Busters while left click uses the duster.
- Improve Steam Deck controller prompts and preserve display settings on first launch.
- Prepare experimental local Xbox prototype levels and a larger Museum gallery from a user-selected prototype. Game files are supplied locally.

### Multiplayer and customization

- Reload the current map with a fresh game state when switching from Co-op to another mode.
- Improve PsyNet host authentication and room join proofs.
- Add camera shake intensity scaling and Narrative Combat damage tuning for accessibility.
- Improve host radio handling when a track is unavailable.
- Spread Battle Royale boundary updates across frames as the zone shrinks.
- Allow hosts to try Web Busters on additional worlds with host-checked floor placement and fallback to an established map.
- Improve Milla's matching emote cues.
- Add mod and game-mode starter projects, local staging, and recoverable pack updates.
- Prepare local Museum texture pack copies for custom screens while preserving original packs.

### Other improvements from 2.1.9

- Restore the original Meat Circus death-plane behavior and add video pillarboxing support.
- Add optional audio streaming troubleshooting and independent ambient volume controls.
- Improve original PC CD documentation and mod pack management.

## Verification

Automated platform checks cover the included changes. Experimental prototype levels, Museum screens, radio playback, Web Busters trial maps, and Steam Deck behavior still need live game or hardware testing. Prototype conversion requires a filesystem that supports hard links.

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

If something goes wrong, [open an issue](https://github.com/coreydwillis/brain-tumbler/issues/new/choose).
