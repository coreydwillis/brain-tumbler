#!/bin/bash
# Installs a Flatpak over 2.0.0-rc.1, for the whole system, and checks that only the new one is left:
#   scripts/test_flatpak_update.sh out/Brain_Tumbler_<version>_Linux.flatpak
# Only for GitHub's machines, because it changes the installed apps. Needs org.gnome.Platform and Flathub.
set -euo pipefail
new=$(realpath "$1")
id=io.github.coreydwillis.PsychonautsLauncher
version=$(cd "$(dirname "$0")/.." && python3 -c "import psychonauts_launcher; print(psychonauts_launcher.VERSION)")
old=$(mktemp -d)/old.flatpak
curl -fsSL --retry 3 -o "$old" "https://github.com/coreydwillis/brain-tumbler/releases/download/v2.0.0-rc.1/Brain_Tumbler_2.0.0-rc.1_Linux.flatpak"

listed() { flatpak list --system --app --columns=application,version,branch | grep "^$id"; }
expect() { [ "$(listed)" = "$(printf '%s\t%s\tstable' "$id" "$1")" ] || { echo "Expected only $1, got:"; listed; exit 1; }; }
sudo flatpak install --system -y --noninteractive --no-deps "$old"
expect 2.0.0-rc.1
sudo flatpak install --system -y --noninteractive --no-deps "$new"
expect "$version"

inside() { flatpak run --command=python3 "$id" -c "import sys; sys.path.insert(0, '/app/share/psychonauts-launcher'); from psychonauts_launcher.core import flatpak; print($1)"; }
[ "$(inside 'flatpak.install_scope()')" = --system ]
[ "$(inside '__import__("psychonauts_launcher").VERSION')" = "$version" ]
# An app installed from a file doesn't bring the 32-bit parts, so the launcher has to notice
command=$(inside 'flatpak.install_command(flatpak.missing_parts())')
echo "The launcher asks for: $command"
[[ "$command" == *Compat.i386//25.08*GL32.default//25.08 ]]
${command/install/install --user -y --noninteractive}
[ "$(inside 'flatpak.missing_parts()')" = "[]" ]
sudo flatpak uninstall --system -y --noninteractive "$id"
