**Update together when playing multiplayer.** Use the same Brain Tumbler version as the host.

**Coming from 2.0.3 or older?** Uninstall the old Windows copy or Flatpak first. On macOS replace the app, and on Debian or Arch install the new package. Settings start fresh. To keep co-op stories, follow the [migration steps](https://coreydwillis.github.io/brain-tumbler/docs/troubleshooting.html#two-copies-of-brain-tumbler-or-settings-that-are-gone).

**Multiplayer requires protocol 13.** Version 2.1.11 cannot play with 2.1.10 or older. Server owners should update to [PsyNet 2.9.0](https://github.com/coreydwillis/psynet-server/releases/tag/v2.9.0) alongside the game.

## Changes since 2.1.10

### Launcher and game content

- Preserve standalone Steam Deck display defaults and improve Xbox prototype folder selection.
- Add a Windows source-checkout helper to verify the official PC CD 1.04 installer, back up original files and recover from a verified backup.
- Document the animation and sound inventories of the two Xbox prototypes.
- Record Museum TV channel IDs and validate texture limits before conversion.

### Multiplayer and accessibility

- Restore the host's Co-op story for late joiners and reconnects.
- Improve emote voice choices and animation timing for several characters, including Dogen, Milla and the dancers.
- Retarget Follow gestures for more character rigs.
- Show pulsing Hot Potato and frozen-player indicators, and preview the final Battle Royale safe zone.
- Clear old objective markers before drawing new ones and preserve radio playback observations across unavailable polls.
- Add the Holiday Dinner achievement toggle and improve macOS Recomp point sprites.

## Verification

Automated checks cover the changes. Live multiplayer appearance, emote timing, physical Steam Deck behavior, Museum playback and PC disc patch installation still need in-game or hardware verification. The PC disc helper requires a source checkout and a user-supplied official installer.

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
