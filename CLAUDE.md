# Working in This Repository

Read [docs/developer-guide.md](docs/developer-guide.md) first. It says where each feature is, the rules for code that runs inside the game, and what can be tested without it. [docs/game-files.md](docs/game-files.md) covers the game's files, and [docs/game-reference/](docs/game-reference/) lists its functions, scripts, animations, models and sounds.

This is Brain Tumbler, a launcher and multiplayer mod for Psychonauts. The launcher is in `brain-tumbler/`, and everything else is the multiplayer mod. Its C++ and Lua code still use `psycoop` in some names, from what it used to be called. The launcher's [development guide](brain-tumbler/docs/development.md) covers building and testing it. They are becoming one app.

- You don't need the game. If something isn't in the reference lists, ask someone who has it to run `scripts/game_files.py` and paste the result.
- Never commit game files, or pictures and text taken from them.
- Change Windows, Linux and macOS together.
- Cheats, gameplay options and fixes are the same in single player and multiplayer. They share [shared/tweaks](shared/tweaks/README.md), so a change there reaches both.
- Run the checks in [What You Can Check](docs/developer-guide.md#what-you-can-check).
- Say in the pull request what wasn't tried in the real game.
- Update the docs with the code. Write plainly and don't use em dashes.
