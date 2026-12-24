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

## Bug Reports & Logs

When reporting an issue, attach the logs: `~/.local/share/brain-tumbler-multiplayer/*.log` on Linux, `~/Library/Logs/brain-tumbler-multiplayer*.log` on macOS, or `brain-tumbler.log` in the game folder on Windows.

## Pull Requests

- Keep PRs focused on a single feature, fix, or documentation improvement.
- Add or update unit/integration tests under `tests/` when changing networking, sync tables, room codes, or gamemode logic.
- Fill out the pull request checklist when opening your PR.
