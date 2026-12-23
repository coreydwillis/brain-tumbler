# Development Guide

How to build and test the multiplayer part of Brain Tumbler. To find where something is, see [Working on Brain Tumbler Without the Game](developer-guide.md).

## Building from Source

### Linux (64-bit Core Library & Tests)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### Linux (32-bit `libpsycoopdx.so` for Native GOG/Steam Psychonauts)
Requires 32-bit multilib (`g++-multilib` on Debian/Ubuntu or `glibc-devel.i686 libstdc++-devel.i686` on Fedora):
```bash
cmake -B build-linux32 -DCMAKE_BUILD_TYPE=Release -DPSYCOOPDX_BUILD_LINUX_PRELOAD=ON
cmake --build build-linux32 --parallel
ctest --test-dir build-linux32 --output-on-failure
```

### Building the App

Brain Tumbler's packages include multiplayer. See the launcher's [development guide](../psychonauts-launcher/docs/development.md).

### Windows (32-bit `dinput8.dll` Proxy)
```powershell
cmake -B build-win32 -A Win32
cmake --build build-win32 --config Release
ctest --test-dir build-win32 -C Release --output-on-failure
```

---

## Tracking `psychonauts-decomp`

`scripts/sync_decomp.py` checks [DrDecki/psychonauts-decomp](https://github.com/DrDecki/psychonauts-decomp) and [our fork](https://github.com/coreydwillis/psychonauts-decomp) against `upstream/decomp.lock.json` and highlights newly matched engine structs, functions, and animation/entity findings:

```bash
# Check for updates without modifying the lockfile
python3 scripts/sync_decomp.py --check

# Update lockfile and print full Markdown findings report
python3 scripts/sync_decomp.py --update-lock
```

This also runs automatically every Monday via `.github/workflows/watch-decomp.yml` and opens a PR when new findings land.
