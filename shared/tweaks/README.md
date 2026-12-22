# Shared Cheats, Tweaks and Fixes

The launcher (single player) and PsyCoopDX (multiplayer) have the same cheats, gameplay options and bug fixes. This folder is what keeps them the same. Both repositories have an identical copy.

| File | What it is |
| :--- | :--- |
| `options.json` | Every option, with its name and choices in both apps |
| `tweaks.lua` | The code that runs inside the game |

## The Rule

An option, cheat or fix goes into both apps. A repair to one goes here, so both get it.

1. Change `tweaks.lua` and `options.json` in [psychonauts-launcher](https://github.com/coreydwillis/psychonauts-launcher), and add the option to the launcher on Windows, Linux and macOS. The tests fail if one is missing.
2. Copy this folder into PsyCoopDX and run `python3 scripts/sync_tweaks.py` there.
3. Add the option to PsyCoopDX's host rules. Its tests fail until every option in `options.json` is there.

A new fix needs no new option in PsyCoopDX, because its **Fix Known Bugs** turns on all of them.

## options.json

- `launcher` is the name in `PSY_TWEAKS`, and `multiplayer` is the key in `psycoopdx.ini`.
- `choices` are percentages of the original game.
- `separate` says why PsyCoopDX has its own code for an option. A repair to one of these has to be made in both places.
- `multiplayer_only` lists the rules that the launcher doesn't have, and why.

Only put things here that both apps use. The folder has its own [MIT licence](LICENSE).
