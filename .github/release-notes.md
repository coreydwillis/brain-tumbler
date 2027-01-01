**Update together when playing multiplayer.** Use the same Brain Tumbler version as the host. This release still uses protocol 13 and works with PsyNet 2.9.0.

## Changes since 2.1.12

- On native Windows, turning off **Auto-Center Camera Behind Raz** also disables the chase camera's automatic rotation check. This targets the report that the camera resists turning opposite Raz's movement.
- On native Windows, **Graphics > 4:3 Videos** adds an option to play prerendered videos at their original proportions.
- Remove installed mod packs from the launcher on Windows, macOS and Linux. The launcher keeps a backup beside the installed packs folder.

## Verification

Platform CI passed for the camera and video changes. Opposite-direction panning, scripted camera behavior and 4:3 playback still need in-game verification. See [the camera report](https://github.com/coreydwillis/brain-tumbler/issues/564) for the reproduction steps.

## Install

| System | File |
| :--- | :--- |
| Windows | `Brain_Tumbler_..._Windows_Setup.exe` |
| Mac | `Brain_Tumbler_..._macOS.dmg` |
| Steam Deck, Bazzite and other Flatpak systems | The [Linux page](https://coreydwillis.github.io/brain-tumbler/linux.html) |
| Ubuntu, Debian, Mint | `Brain_Tumbler_..._Linux_amd64.deb` |
| Arch | `brain-tumbler-...-x86_64.pkg.tar.zst` |

On Flatpak systems, use the Linux page instead of the `.flatpak` file here. The file only gets updates once a version is official.

The Windows files aren't signed yet, so your browser or Windows may warn about them. [What to do about it](https://coreydwillis.github.io/brain-tumbler/docs/troubleshooting.html#your-browser-or-windows-warns-about-the-download).

The `brain-tumbler-multiplayer-*.tar.gz` files are only for starting multiplayer from a terminal.

If something goes wrong, [open an issue](https://github.com/coreydwillis/brain-tumbler/issues/new/choose).
