# Contributing to psycoopdx

Bug reports, mods and pull requests are welcome.

## Clean-Room & No-Game-Assets Policy (Required)

Before submitting a pull request, make sure your changes follow both rules:

1. **No copyrighted game files:** Never commit `Psychonauts.exe`, `.pkg`, `.ppf`, `.lpf`, `.lub`, `.plb`, `.jan`, `.isb`, `.bik`, `.dds`, or raw decompiled copies of Double Fine's original Lua scripts.
2. **MIT clean-room compatibility:** [`DrDecki/psychonauts-decomp`](https://github.com/DrDecki/psychonauts-decomp) is licensed under GPLv3 (post-November 2026). Do not copy-paste GPLv3 source files into `psycoopdx`. Record factual findings (offsets, symbol names, Lua API signatures) and write clean MIT-licensed code in `src/adapter/`.

## Finding Your Way Around

Read [Working on psycoopdx Without the Game](docs/developer-guide.md) first. It shows where each feature is, how psycoopdx controls the game, and how to look up game functions, scripts, animations and sounds. [Psychonauts File Formats](docs/game-files.md) describes the game's files. Changes should cover Windows, Linux and macOS together.

## Running Tests Before Opening a PR

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

For the Python GTK4 launcher:
```bash
python3 -m py_compile launcher/psycoopdx_launcher/*.py
```

For the native macOS SwiftUI launcher (`macOS` only):
```bash
cd platforms/macos && swift test
```

## Bug Reports & Logs

When reporting an issue, use the **Open Logs** button in the launcher (or attach `~/.local/share/psycoopdx/{psycoopdx.log,game.log}` on Linux, `~/Library/Logs/psycoopdx*.log` on macOS, or `psycoopdx.log` on Windows).

## Pull Requests

- Keep PRs focused on a single feature, fix, or documentation improvement.
- Add or update unit/integration tests under `tests/` when changing networking, sync tables, room codes, or gamemode logic.
- Fill out the pull request checklist when opening your PR.
