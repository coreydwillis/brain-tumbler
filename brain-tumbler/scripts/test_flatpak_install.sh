#!/bin/bash
# Installs a Flatpak for the whole system and checks that it works there:
#   scripts/test_flatpak_install.sh out/Brain_Tumbler_<version>_Linux.flatpak
# Only for GitHub's machines, because it changes the installed apps. Needs org.gnome.Platform and Flathub.
set -euo pipefail
new=$(realpath "$1")
id=io.github.coreydwillis.brain-tumbler
version=$(cd "$(dirname "$0")/.." && python3 -c "import brain_tumbler; print(brain_tumbler.VERSION)")

listed() { flatpak list --system --app --columns=application,version,branch | grep "^$1[[:space:]]"; }
expect() { [ "$(listed "$1")" = "$(printf '%s\t%s\tstable' "$1" "$2")" ] || { echo "Expected $1 $2, got:"; flatpak list --system --app; exit 1; }; }
sudo flatpak install --system -y --noninteractive --no-deps "$new"
expect "$id" "$version"

inside() { flatpak run --command=python3 "$id" -c "import sys; sys.path.insert(0, '/app/share/brain-tumbler'); from brain_tumbler.core import flatpak; print($1)"; }
[ "$(inside 'flatpak.branch()')" = stable ]
[ "$(inside '__import__("brain_tumbler").VERSION')" = "$version" ]
# An app that isn't from Flathub doesn't bring the 32-bit parts, so the launcher has to notice
command=$(inside 'flatpak.install_command(flatpak.missing_parts())')
echo "The launcher asks for: $command"
[[ "$command" == *Compat.i386//25.08*GL32.default//25.08 ]]
${command/install/install --user -y --noninteractive}
[ "$(inside 'flatpak.missing_parts()')" = "[]" ]
sudo flatpak uninstall --system -y --noninteractive "$id"
