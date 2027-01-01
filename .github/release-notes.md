**Update together when playing multiplayer.** Use the same Brain Tumbler version as the host.

**Multiplayer uses protocol 13.** This version remains compatible with the PsyNet 2.9.0 server.

## Changes since 2.1.11

### Launcher and mods

- Add native Mods pages on Windows, macOS and Linux for viewing and enabling installed packs.
- Improve Mod Studio editing, local pack management and Windows snapshot isolation.

### Multiplayer and controls

- Improve character emote voices and animation timing, remote melee animations and invisibility restoration.
- Show more game mode markers and distances, and improve the host radio queue.
- Keep successful Web Busters trials on the same map and improve Linux controller prompts.
- Add Camera Shake Intensity to the launchers.
- On native Windows, suppress pending camera hints when SmartCamera is off. The reported movement and panning conflict still needs an in-game check.

## Verification

Automated platform checks cover the changes. Live camera behavior, multiplayer appearance and emote timing still need play-testing. Issue #564 remains open for feedback.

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
