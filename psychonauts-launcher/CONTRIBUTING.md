# Contributing

Thank you for helping improve Psychonauts Launcher.

## Report a Bug or Suggest a Feature

1. Search the [open issues](https://github.com/coreydwillis/psychonauts-launcher/issues) first.
2. Open a new issue with your OS, desktop environment, Psychonauts edition (GOG or Steam), and steps to reproduce.

## Submit a Pull Request

1. Fork the repository and create a branch from `main`.
2. Keep each pull request focused on one topic.
3. Run the tests and Flatpak validation before submitting:

   ```bash
   python3 -m unittest discover -s tests -v
   ./packaging/flatpak.sh
   ```

## Project Rules

- **No game content** - Never include copyrighted game files, textures, audio, or scripts.
- **Only talk to GitHub releases** - The launcher uses the network to check for, download, and verify updates and PsyCoopDX. Nothing else.
- **Same options in multiplayer** - Cheats, gameplay options, and game fixes go into both the launcher and PsyCoopDX. See [shared/tweaks](../shared/tweaks/README.md).
- **Clear documentation** - Write short, plain sentences. Use bold for buttons and settings. Avoid em or en dashes.
