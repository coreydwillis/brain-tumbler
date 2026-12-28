# Development Guide

How to build and test the multiplayer part of Brain Tumbler. To find where something is, see [Working on Brain Tumbler Without the Game](developer-guide.md).

## Building from Source

### Linux (64-bit Core Library & Tests)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### Linux (32-bit `libbraintumbler.so` for Native GOG/Steam Psychonauts)
Requires 32-bit multilib (`g++-multilib` on Debian/Ubuntu or `glibc-devel.i686 libstdc++-devel.i686` on Fedora):
```bash
cmake -B build-linux32 -DCMAKE_BUILD_TYPE=Release -DBRAIN_TUMBLER_BUILD_LINUX_PRELOAD=ON
cmake --build build-linux32 --parallel
ctest --test-dir build-linux32 --output-on-failure
```

### Linux and macOS (64-bit Library for Recomp)
```bash
scripts/build_recomp_library.sh
```

### Building the App

Brain Tumbler's packages include multiplayer. See the launcher's [development guide](../brain-tumbler/docs/development.md).

### Windows (32-bit `dinput8.dll` Proxy)
```powershell
cmake -B build-win32 -A Win32
cmake --build build-win32 --config Release
ctest --test-dir build-win32 -C Release --output-on-failure
```

---

## Tracking `psychonauts-decomp`

`scripts/sync_decomp.py` checks `main` of [our psychonauts-decomp fork](https://github.com/coreydwillis/psychonauts-decomp) against `upstream/decomp.lock.json` and highlights newly matched engine structs, functions, animation/entity findings, and updates in `recomp/` and `fork/` (what our fork adds). The fork brings in [DrDecki's](https://github.com/DrDecki/psychonauts-decomp) new commits [by itself](https://github.com/coreydwillis/psychonauts-decomp/blob/main/docs/upstream-sync.md), so there is nothing to check there:

```bash
# Check for updates without modifying the lockfile or launcher pins
python3 scripts/sync_decomp.py --check

# Update the lockfile and bump launcher recomp pins when recomp/ changes
python3 scripts/sync_decomp.py --update-lock --update-recomp-pins

# Verify all Linux and macOS launcher recomp pins agree on the same commit
python3 scripts/sync_decomp.py --check-recomp-pins
```

If `recomp/` changed since the pinned commit, `--update-lock` requires `--update-recomp-pins` so the lockfile cannot advance ahead of the launcher pins.

This also runs automatically every Monday via `.github/workflows/watch-decomp.yml` and opens a PR when the fork has something new. The launcher only moves to a newer Recomp when that PR is merged.
