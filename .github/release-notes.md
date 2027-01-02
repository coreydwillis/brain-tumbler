**Update together when playing multiplayer.** Use the same Brain Tumbler version as the host. This release still uses protocol 13 and works with PsyNet 2.9.0.

## Changes since 2.1.13

- Standardize the **Auto-Center Camera Behind Raz** and **Auto-Level Camera Pitch** toggle titles and On/Off descriptions across Windows, Linux and macOS (both Controls and Accessibility tabs).
- Add **Auto-Level Camera Pitch** to the Accessibility settings search catalog on all three platforms.
- Restore live PsyNet co-op join test coverage while keeping room codes redacted in diagnostic logs, and answer the PsyNet join challenge in `scripts/check_psynet.py`.

## Verification

Platform CI passed for both changes, and the live PsyNet workflow passed room listing on Windows, Linux and macOS plus a full Flatpak host/list/join check against v2.1.13 (`16 ms` ping, `6 of 6` joins answered from one connection, lobby connected with 2 players). See [the camera report](https://github.com/coreydwillis/brain-tumbler/issues/564) for ongoing camera feedback.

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
