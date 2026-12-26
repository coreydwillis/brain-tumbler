This release fixes multiplayer menu routing on fresh installs with no saved profiles, protects `savegameprefs.ini` on Windows, and fixes macOS multiplayer overlay input.

You need your own copy of Psychonauts from GOG or Steam.

## What's new

- **Fixed fresh-install Multiplayer Brain Menu routing (#274).** On fresh installs with no saved profiles (where the base game normally skips the Main Menu Brain and boots straight into the opening cutscene and Whispering Rock), Multiplayer now warps directly back to the Main Menu Brain so you can host or join immediately.
- **Protected `savegameprefs.ini` on Windows (#274).** Excluded `WorkResource\SAVEDGAMES\savegameprefs.ini` from Windows profile INI patching, matching Linux and macOS.
- **Fixed macOS multiplayer overlay input (#274).** Tracked macOS keyboard events and modifier flags directly from `NSEvent` in-process (no Input Monitoring permission needed) and activated the spawned `Psychonauts` process on launch so keyboard, mouse, and controller navigation all work reliably in the overlay.

## Install

| System | File |
| :--- | :--- |
| Windows | `Brain_Tumbler_..._Windows_Setup.exe` |
| Mac | `Brain_Tumbler_..._macOS.dmg` |
| Steam Deck, Bazzite and other Flatpak systems | **Install Test Version** on the [Linux page](https://coreydwillis.github.io/brain-tumbler/linux.html) |
| Ubuntu, Debian, Mint | `Brain_Tumbler_..._Linux_amd64.deb` |
| Arch | `brain-tumbler-...-x86_64.pkg.tar.zst` |

The Windows files aren't signed yet, so your browser or Windows may warn about them. [What to do about it](https://coreydwillis.github.io/brain-tumbler/docs/troubleshooting.html#your-browser-or-windows-warns-about-the-download).

If something goes wrong, [open an issue](https://github.com/coreydwillis/brain-tumbler/issues/new/choose).
