# Platform parity

Multiplayer has no launcher window. On each system a small starter finds the game and starts it on its own multiplayer menu (docs/in-game-menu.md). Brain Tumbler's own updates include multiplayer. `parity/features.json` records what each starter does on Linux, macOS and Windows, with source evidence. Run `python scripts/check_parity.py` from the repository root. The checker fails when a platform or its evidence is missing, and publishes source locations in the GitHub Actions summary.

When you add something to a starter, add it to the contract for all three systems. Use more than one evidence entry when a feature has both a caller and a handler. Avoid evidence that is only a comment or documentation.

The parity workflow also compiles the Linux sources and runs their tests, and validates the Linux desktop and AppStream files. The CI Build workflow builds the macOS starter and runs its tests, and builds and installs the Windows starter. None of these start the game: try the builds on each system for real use.

docs/launcher-to-game.md lists every option the old launcher windows had and where it lives now.
