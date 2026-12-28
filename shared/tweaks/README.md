# Shared Cheats, Tweaks and Fixes

The launcher (single player) and multiplayer have the same cheats, gameplay options and bug fixes. They both use this folder, which keeps them the same.

| File | What it is |
| :--- | :--- |
| `options.json` | Every option, with its name and choices in both apps |
| `tweaks.lua` | The code that runs inside the game |

## The Rule

An option, cheat or fix goes into both apps. A repair to one goes here, so both get it.

1. Change `tweaks.lua` and `options.json`.
2. Run `python3 scripts/sync_tweaks.py` and `python3 brain-tumbler/scripts/embed_tweaks.py`, which put the code into each app.
3. Add the option to the launcher on Windows, Linux and macOS. The tests fail if one is missing.
4. Add the option to multiplayer's host rules. The tests fail until every option in `options.json` is there.

Recomp runs the same `tweaks.lua` in single player, so it needs nothing more.

A new fix needs no new option in multiplayer, because its **Fix Known Bugs** turns on all of them.

## options.json

- `launcher` is the name in `PSY_TWEAKS`, and `multiplayer` is the key in `brain-tumbler.ini`.
- `choices` are percentages of the original game.
- `separate` says why multiplayer has its own code for an option. A repair to one of these has to be made in both places.
- `multiplayer_only` lists the rules that the launcher doesn't have, and why.

Only put things here that both apps use. The folder has its own [MIT licence](LICENSE).
