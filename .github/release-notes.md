This release updates the Linux and macOS Recomp builds to the latest `psychonauts-decomp` `recomp` branch with SDL3 gamepad support, rumble, background shader compilation, and launcher display and texture filtering hooks.

You need your own copy of Psychonauts from GOG or Steam.

## What's new

- **Updated Linux and macOS Recomp builds (#276).** Moved all launcher and CI pins from old pre-fork commits to the latest `coreydwillis/psychonauts-decomp` `recomp` branch (`52dd4253`), bringing async background shader and pipeline compilation plus prewarming in the SDL3 Metal and Vulkan renderer.
- **SDL3 gamepad and rumble support on Recomp (#198).** Wired `SDL_Gamepad` events and `SDL_RumbleGamepad` into the Recomp runtime's `XInputGetState` and `XInputSetState` shims.
- **Recomp display and texture filtering hooks (#198).** The Recomp runtime now honors Brain Tumbler's Fullscreen (`PSY_RECOMP_FULLSCREEN`), VSync (`PSY_RECOMP_VSYNC`), Anisotropic Filtering (`PSY_GFX_AF`), Trilinear Filtering (`PSY_GFX_TRILINEAR`), and Texture Sharpness (`PSY_GFX_MIP_BIAS`) settings.
- **Automated Recomp pin tracking (#276).** Updated `scripts/sync_decomp.py` and the weekly watcher to track `coreydwillis/psychonauts-decomp` on `recomp` and keep all Linux and macOS launcher pins in sync when `recomp/` changes.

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
