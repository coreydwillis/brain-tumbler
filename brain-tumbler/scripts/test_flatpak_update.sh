#!/bin/bash
# Installs a Flatpak next to 2.0.0, which had another app ID, for the whole system. Checks that both can be
# installed, and that the new one works once the old one is gone:
#   scripts/test_flatpak_update.sh out/Brain_Tumbler_<version>_Linux.flatpak
# Only for GitHub's machines, because it changes the installed apps. Needs org.gnome.Platform and Flathub.
set -euo pipefail
new=$(realpath "$1")
id=io.github.coreydwillis.BrainTumbler
old_id=io.github.coreydwillis.PsychonautsLauncher
version=$(cd "$(dirname "$0")/.." && python3 -c "import brain_tumbler; print(brain_tumbler.VERSION)")
old=$(mktemp -d)/old.flatpak
curl -fsSL --retry 3 -o "$old" "https://github.com/coreydwillis/brain-tumbler/releases/download/v2.0.0/Brain_Tumbler_2.0.0_Linux.flatpak"

listed() { flatpak list --system --app --columns=application,version,branch | grep "^$1[[:space:]]"; }
expect() { [ "$(listed "$1")" = "$(printf '%s\t%s\tstable' "$1" "$2")" ] || { echo "Expected $1 $2, got:"; flatpak list --system --app; exit 1; }; }
sudo flatpak install --system -y --noninteractive --no-deps "$old"
expect "$old_id" 2.0.0
sudo flatpak install --system -y --noninteractive --no-deps "$new"
expect "$id" "$version"
expect "$old_id" 2.0.0
sudo flatpak uninstall --system -y --noninteractive "$old_id"
expect "$id" "$version"

inside() { flatpak run --command=python3 "$id" -c "import sys; sys.path.insert(0, '/app/share/brain-tumbler'); from brain_tumbler.core import flatpak; print($1)"; }
[ "$(inside 'flatpak.install_scope()')" = --system ]
[ "$(inside '__import__("brain_tumbler").VERSION')" = "$version" ]
# An app installed from a file doesn't bring the 32-bit parts, so the launcher has to notice
command=$(inside 'flatpak.install_command(flatpak.missing_parts())')
echo "The launcher asks for: $command"
[[ "$command" == *Compat.i386//25.08*GL32.default//25.08 ]]
${command/install/install --user -y --noninteractive}
[ "$(inside 'flatpak.missing_parts()')" = "[]" ]
sudo flatpak uninstall --system -y --noninteractive "$id"
