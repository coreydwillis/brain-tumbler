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
- **No network access in the Flatpak** - Keep Psychonauts Launcher offline-only.
- **Clear documentation** - Write short, plain sentences. Use bold for buttons and settings. Avoid em or en dashes.
