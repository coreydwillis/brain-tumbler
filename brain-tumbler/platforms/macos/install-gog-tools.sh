#!/bin/bash
# Installs innoextract and unar for both kinds of Mac, for build.sh to put in the app.
# Run it on an Apple Silicon Mac with Homebrew and Rosetta. It adds a second Homebrew in /usr/local.
set -euo pipefail
/opt/homebrew/bin/brew install innoextract unar dylibbundler
if [ ! -x /usr/local/bin/brew ]; then
    installer=$(mktemp)
    curl -fsSL --retry 3 https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh -o "$installer"
    NONINTERACTIVE=1 arch -x86_64 /bin/bash "$installer"
    rm -f "$installer"
fi
arch -x86_64 /usr/local/bin/brew install innoextract unar
