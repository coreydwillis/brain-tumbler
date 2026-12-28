# Contributing to Brain Tumbler

Bug reports, mods and pull requests are welcome.

## Clean-Room & No-Game-Assets Policy (Required)

Before submitting a pull request, make sure your changes follow both rules:

1. **No copyrighted game files:** Never commit `Psychonauts.exe`, `.pkg`, `.ppf`, `.lpf`, `.lub`, `.plb`, `.jan`, `.isb`, `.bik`, `.dds`, or raw decompiled copies of Double Fine's original Lua scripts.
2. **MIT clean-room compatibility:** [`DrDecki/psychonauts-decomp`](https://github.com/DrDecki/psychonauts-decomp) is licensed under GPLv3 (post-November 2026). Do not copy-paste GPLv3 source files into Brain Tumbler. Record factual findings (offsets, symbol names, Lua API signatures) and write clean MIT-licensed code in `src/adapter/`.

## Finding Your Way Around

Read [Working on Brain Tumbler Without the Game](docs/developer-guide.md) first. It shows where each feature is, how Brain Tumbler controls the game, and how to look up game functions, scripts, animations and sounds. [Psychonauts File Formats](docs/game-files.md) describes the game's files. Changes should cover Windows, Linux and macOS together.

## Running Tests Before Opening a PR

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

For the Linux starter:
```bash
python3 -m unittest discover -s tests -v
```

For the macOS starter (macOS only):
```bash
cd platforms/macos && swift test
```

## Making Your Own Version

You're welcome to copy Brain Tumbler and change it. Before you give a build to anyone:

1. Change [`brain-tumbler/platforms/shared/product.json`](brain-tumbler/platforms/shared/product.json):

   | Setting | What to put there |
   | :--- | :--- |
   | `repository` | Your repository. Updates, blocked names and the current server address come from there |
   | `server` | [Your own PsyNet server](https://github.com/coreydwillis/psynet-server/blob/main/CONTRIBUTING.md#run-your-own-server) |
   | `game` | A new ID, if your version is another game or can't play with ours. Keep `psychonauts` if it can |
   | `discordApp` | [Your own Discord application](docs/discord.md) |

2. Run `python scripts/sync_product.py`. It puts those into every launcher and the multiplayer library, and a check on GitHub fails if one is missed.
3. Change the name, the icons and the app ID, so both versions can be installed. Search for `Brain Tumbler` and `io.github.coreydwillis.brain-tumbler`. For Linux updates, also change `coreydwillis.github.io`.

**Until you do that,** your builds use our server, and rooms you open there aren't in the public list. Friends can still join them by code, and so can players of the official version. LAN games and other servers aren't affected. Only releases made by this repository are listed, so test builds from pull requests aren't either.

To try the list with a test build, set `BRAIN_TUMBLER_LIST_TEST_BUILD=1` before you start it:

| System | Command |
| :--- | :--- |
| Windows (PowerShell) | `$env:BRAIN_TUMBLER_LIST_TEST_BUILD=1`, then start `BrainTumblerMultiplayer.exe` from the same window |
| Linux | `BRAIN_TUMBLER_LIST_TEST_BUILD=1 brain-tumbler-multiplayer` |
| Linux, Flatpak | `flatpak run --env=BRAIN_TUMBLER_LIST_TEST_BUILD=1 --command=brain-tumbler-multiplayer io.github.coreydwillis.brain-tumbler` |
| macOS | `open --env BRAIN_TUMBLER_LIST_TEST_BUILD=1 "/Applications/Brain Tumbler.app/Contents/Helpers/BrainTumblerMultiplayer.app"` |

[Your Own Game or Version](https://github.com/coreydwillis/psynet-server/blob/main/CONTRIBUTING.md) in psynet-server covers the server's side, and giving your own releases a [key](docs/release-key.md).

## Bug Reports & Logs

When reporting an issue, attach a [problem report](docs/troubleshooting.md#reporting-a-bug): **Settings > Menu > Advanced > Make a Problem Report**. Don't post the logs themselves, because they can have addresses and folder names in them.

## Pull Requests

- Keep PRs focused on a single feature, fix, or documentation improvement.
- Add or update unit/integration tests under `tests/` when changing networking, sync tables, room codes, or gamemode logic.
- Fill out the pull request checklist when opening your PR.
