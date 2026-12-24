#!/bin/bash
# Installs a built Flatpak from an update source like the website's, then updates and restarts it the way
# Update Now does:
#   dbus-run-session bash scripts/test_flatpak_repo.sh <file.flatpak>
# Uses a key and a source of its own. Needs flatpak, ostree, gpg, xdg-desktop-portal and the app's runtime.
set -euo pipefail
bundle=$(realpath "$1")
cd "$(dirname "$0")/../.."
id=$(cd psychonauts-launcher && python3 -c "import psychonauts_launcher; print(psychonauts_launcher.APP_ID)")
work=$(mktemp -d)
site=http://127.0.0.1:${PORT:-27799}
app="app/$id/x86_64"
trap 'kill $(jobs -p) 2>/dev/null; rm -rf "$work"' EXIT

mkdir -m 700 "$work/gpg" "$work/site"
export GNUPGHOME=$work/gpg
gpg --batch --quiet --passphrase '' --quick-gen-key test ed25519 sign never
FLATPAK_GPG_KEY=$(gpg --batch --armor --export-secret-keys)
export FLATPAK_GPG_KEY
key=$(gpg --batch --list-keys --with-colons | awk -F: '/^fpr/ { print $10; exit }')
publish() { rm -rf "$work/site/flatpak"; python3 scripts/flatpak_repo.py "$work/site/flatpak" --site "$site" --no-deltas "$@"; }
in_source() { ostree --repo="$work/site/flatpak/repo" rev-parse "$app/$1"; }
installed() { flatpak info --user --show-commit "$id//$1"; }
same() { [ "$1" = "$2" ] || { echo "FAILED: $3: $1 isn't $2"; exit 1; }; echo "OK: $3"; }
inside() {
    timeout 300 flatpak run --user --command=python3 "$id" -c "
import sys, time
sys.path.insert(0, '/app/share/psychonauts-launcher')
from psychonauts_launcher.core import flatpak
$1"
}

# The next version: the same files, one hour later
ostree init --mode=archive-z2 --repo="$work/next"
flatpak build-import-bundle "$work/next" "$bundle"
date=$(ostree --repo="$work/next" show "$app/stable" | sed -n 's/^Date: *//p')
flatpak build-commit-from --timestamp="$(date -u -d "$date + 1 hour" +%Y-%m-%dT%H:%M:%SZ)" --force --gpg-sign="$key" \
    --src-ref="$app/stable" "$work/next" "$app/stable"
gpg --batch --export "$key" > "$work/key.gpg"
file() { flatpak build-bundle "$1" "$2" "$id" stable --repo-url="$site/flatpak/repo/" --gpg-keys="$work/key.gpg" --gpg-sign="$key"; }
file "$work/next" "$work/next.flatpak"

python3 -m http.server --bind 127.0.0.1 --directory "$work/site" "${site##*:}" >/dev/null 2>&1 &
flatpak permission-set flatpak updates "$id" yes  # The answer to the desktop's one question

publish --stable "$bundle" --test "$bundle"
first=$(in_source stable) test=$(in_source beta)
publish --stable "$bundle" --test "$bundle"
same "$(in_source stable) $(in_source beta)" "$first $test" "Building the source again changes nothing"

flatpak uninstall --user -y --noninteractive "$id" 2>/dev/null || true
flatpak remote-delete --user --force brain-tumbler 2>/dev/null || true
flatpak install --user -y --noninteractive "$work/site/flatpak/brain-tumbler.flatpakref"
same "$(installed stable)" "$first" "The install button's file installs the official version"
same "$(inside 'print(flatpak.branch())')" stable "The app knows it's the official version"
same "$(inside '
try: flatpak.install_update()
except flatpak.NoUpdate: print("none")')" none "There's no update yet"

publish --stable "$work/next.flatpak" --test "$bundle"
echo "The next version is out. Updating and restarting from inside the app"
inside '
flatpak.install_update(lambda done: print(f"{done}%", flush=True))
flatpak.restart(["sh", "-c", "cat /.flatpak-info > ~/.local/share/psychonauts-launcher/restarted"])'
same "$(installed stable)" "$(in_source stable)" "The app updated itself"
restarted=$HOME/.local/share/psychonauts-launcher/restarted
for _ in $(seq 20); do [ -s "$restarted" ] && break; sleep 1; done
same "$(sed -n 's/^app-commit=//p' "$restarted")" "$(in_source stable)" "The new version is the one that started"
rm -f "$restarted"

flatpak install --user -y --noninteractive "$work/site/flatpak/brain-tumbler-test.flatpakref"
same "$(inside 'print(flatpak.branch())')" beta "The test version opens once it's installed"
flatpak uninstall --user -y --noninteractive "$id//beta"
same "$(inside 'print(flatpak.branch())')" stable "The official version is back after removing it"

flatpak uninstall --user -y --noninteractive "$id"
publish --stable "$bundle"
file_first=$work/first.flatpak
file "$work/site/flatpak/repo" "$file_first"
flatpak install --user -y --noninteractive "$file_first"
publish --stable "$work/next.flatpak"
flatpak update --user -y --noninteractive "$id"
same "$(installed stable)" "$(in_source stable)" "A copy installed from a downloaded file gets updates too"
