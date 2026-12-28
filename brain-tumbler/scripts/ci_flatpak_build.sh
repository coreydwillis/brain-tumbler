#!/bin/sh
# Builds and installs the Flatpak on GitHub's machines, reusing what main already compiled. Run it from brain-tumbler/.
# The launcher workflow uses it for pull requests and caches.yml to fill the cache. Releases don't use it.
set -eu

sudo apt-get update
# Without the suggested extras, which are about 100 MB of video libraries that nothing here uses
sudo apt-get install -y --no-install-recommends flatpak flatpak-builder ostree xdg-desktop-portal dbus-x11 \
    elfutils desktop-file-utils librsvg2-common
flatpak remote-add --user --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo

# The same manifest, with CMake compiling through ccache. It sits beside the real one so its paths still work.
manifest=packaging/ci-manifest.json
python3 - packaging/io.github.coreydwillis.brain-tumbler.json "$manifest" <<'PY'
import json, sys

manifest = json.load(open(sys.argv[1]))
manifest["build-options"]["env"].update({
    "CMAKE_C_COMPILER_LAUNCHER": "ccache",
    "CMAKE_CXX_COMPILER_LAUNCHER": "ccache",
    "CCACHE_COMPILERCHECK": "content",
    "CCACHE_MAXSIZE": "400M",
})
json.dump(manifest, open(sys.argv[2], "w"), indent=2)
PY

flatpak-builder --user --install-deps-from=flathub --install --force-clean --ccache \
    --repo="$RUNNER_TEMP/repo" --state-dir="$RUNNER_TEMP/builder" "$RUNNER_TEMP/app" "$manifest"
rm "$manifest"

# How much came from the cache
flatpak run --user --command=ccache --filesystem="$RUNNER_TEMP/builder/ccache" \
    --env=CCACHE_DIR="$RUNNER_TEMP/builder/ccache" org.gnome.Sdk//50 --show-stats || true
