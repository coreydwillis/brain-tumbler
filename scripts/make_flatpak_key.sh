#!/bin/sh
# Makes the key that signs the Linux app's updates. Only needed once:
#   sh scripts/make_flatpak_key.sh
# Paste all of the file into a repository secret named FLATPAK_GPG_KEY, then keep the file somewhere safe and
# private. If the key is lost, everyone has to install the Linux app again. Whoever has it can sign fake updates.
set -eu
out=${1:-$HOME/brain-tumbler-flatpak-key.asc}
[ ! -e "$out" ] || { echo "$out already exists. Move it first." >&2; exit 1; }
GNUPGHOME=$(mktemp -d)
export GNUPGHOME
trap 'gpgconf --kill all; rm -rf "$GNUPGHOME"' EXIT
gpg --batch --quiet --passphrase '' --quick-gen-key "Brain Tumbler Flatpak" rsa4096 sign never
(umask 077 && gpg --batch --armor --export-secret-keys > "$out")
echo "Saved $out"
echo "Paste all of it here, with the name FLATPAK_GPG_KEY:"
echo "https://github.com/coreydwillis/brain-tumbler/settings/secrets/actions/new"
