#!/bin/bash
# Starts the built Mac app, presses its main buttons, and checks what a stand-in game was given.
#   scripts/test_start_macos.sh "<path to>/Brain Tumbler.app"
# It saves settings for the current user, so it runs only on a build machine.
set -euo pipefail
[ -n "${CI:-}" ] || { echo "This would change your own Brain Tumbler settings. Run it on a build machine." >&2; exit 1; }
app=$(cd "$1" && pwd)
source=$(cd "$(dirname "$0")/.." && pwd)/tests/native/fake_game.c
work=$(mktemp -d)
game="$work/My Games/Psychonauts.app"
# Makes the stand-in game. Its data has to be there before it's signed.
make_game() {
rm -rf "$game"
mkdir -p "$game/Contents/MacOS"
clang -arch x86_64 -Wall -Wextra -o "$game/Contents/MacOS/Psychonauts" "$source"
cat > "$game/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>Psychonauts</string>
<key>CFBundleIdentifier</key><string>test.fake.psychonauts</string>
<key>CFBundlePackageType</key><string>APPL</string>
</dict></plist>
PLIST
mkdir -p "$game/Contents/$1"
[ -z "${2:-}" ] || : > "$game/Contents/$1/$2"
# A leftover level, with empty files in place of converted ones
packs="$game/Contents/WorkResource/PCLevelPackFiles"
if [ "$1" = WorkResource ]; then
    mkdir -p "$packs"
    for name in common.ppf ACTIONLAND.ppf ACTIONLAND.apf; do printf x > "$packs/$name"; done
    cp "$(dirname "$source")/cut-content.txt" "$packs/brain-tumbler-cut-content.txt"
fi
codesign --force --sign - "$game"
}
make_game WorkResource
support="$HOME/Library/Application Support"
mkdir -p "$support/BrainTumbler" "$support/Psychonauts"
printf '{"game_dir": "%s"}\n' "$game" > "$support/BrainTumbler/config.json"

# Single Player starts Recomp by default on Apple Silicon, and there's none here
defaults write io.github.coreydwillis.brain-tumbler braintumbler.engineKind original

reports() { find "$work" "$support/BrainTumblerMultiplayer" -name fake-game.txt 2>/dev/null || true; }

press() {
    reports | while IFS= read -r old; do rm -f "$old"; done
    "$app/Contents/MacOS/BrainTumbler" >"$work/app.log" 2>&1 &
    pid=$!
    for button in "$@"; do osascript - "$pid" "$button" <<'APPLESCRIPT'
on run {appID, wanted}
    tell application "System Events"
        repeat 30 times
            delay 1
            set targets to (every process whose unix id is (appID as integer))
            if targets is not {} then
                set target to item 1 of targets
                if (count of windows of target) > 0 then
                    set frontmost of target to true
                    set found to entire contents of window 1 of target
                    repeat with n from 1 to count of found
                        set element to item n of found
                        set label to ""
                        try
                            set label to value of attribute "AXIdentifier" of element
                        end try
                        if label is wanted then
                            perform action "AXPress" of element
                            return "pressed"
                        end if
                    end repeat
                end if
            end if
        end repeat
    end tell
    error "The " & wanted & " button didn't appear"
end run
APPLESCRIPT
    done
    for _ in $(seq 60); do
        report=$(reports | head -1)
        [ -z "$report" ] || break
        sleep 0.5
    done
    kill "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
    if [ -z "$report" ]; then
        cat "$work/app.log"
        find "$HOME/Library/Logs" "$support/BrainTumblerMultiplayer" -name '*.log' -newer "$game/Contents/Info.plist" -exec tail -n 40 {} + || true
        echo "$1: the game didn't start, or stopped early"
        exit 1
    fi
}
has() { if grep -q -- "$1" "$report"; then echo "ok: $2"; else cat "$report"; echo "FAILED: $2"; exit 1; fi; }
hasnt() { if grep -q -- "$1" "$report"; then cat "$report"; echo "FAILED: $2"; exit 1; else echo "ok: $2"; fi; }

press "Launch"
has "folder .*/Psychonauts.app/Contents$" "Launch starts in the game's data folder"
has "library .*libpsygraphics.dylib" "Launch loads the graphics library"
has "library .*libbraintumbler.dylib" "Launch loads the mod"
has "setting BRAIN_TUMBLER_MULTIPLAYER=asleep" "Launch starts on the shared brain"
has "setting PSY_TWEAKS=shared_brain,.*fix" "Launch enables the shared brain and bug fixes"
hasnt "setting BRAIN_TUMBLER_HOST_FILE=." "Launch opens the menu without hosting"
has "save written" "Launch can save"
report="$support/Psychonauts/psygraphics.log"
has "lua=1" "The bug fixes find the game's functions"
report="$HOME/Library/Logs/brain-tumbler.log"
has "Resolved gGameApp via Mach-O symtab" "The mod finds the game's functions"
hasnt "Resolved .* via slide" "The mod guesses no addresses"
pkill -f "$app/Contents/Helpers/BrainTumblerMultiplayer.app" || true

press "Host a Game" "Cut Content tab" "Play Level"
has "setting PSY_TWEAKS=cut_level_actionland," "Play Level starts the level"
has "save kept out" "A leftover level can't save"

press "Host a Game" "Cut Content tab" "Visit"
has "setting PSY_TWEAKS=cut_level_museum_doors," "Visit starts the museum"
has "save kept out" "The museum can't save"

press "Host a Game" "Start Hosting"
has "library .*libbraintumbler.dylib" "Start Hosting loads the mod"
hasnt "setting BRAIN_TUMBLER_MULTIPLAYER=asleep" "Start Hosting turns multiplayer on"
hasnt "setting PSY_TWEAKS=" "Start Hosting leaves the rules to the host"
has "setting BRAIN_TUMBLER_HOST_FILE=.*/hosting.json" "Start Hosting gives the game its setup"
report="$support/BrainTumblerMultiplayer/hosting.json"
has '"brain-tumbler-hosting"' "The hosting setup is saved"
hasnt '"password"' "The hosting setup has no password"
pkill -f "$app/Contents/Helpers/BrainTumblerMultiplayer.app" || true

press "Launch"
has "setting BRAIN_TUMBLER_MULTIPLAYER=asleep" "Launch goes back to the shared brain after hosting"
hasnt "cut_level" "Launch goes back to the story"
pkill -f "$app/Contents/Helpers/BrainTumblerMultiplayer.app" || true

# A dedicated server starts from the command line
start_server() {
    reports | while IFS= read -r old; do rm -f "$old"; done
    "$app/Contents/Helpers/BrainTumblerMultiplayer.app/Contents/MacOS/BrainTumblerMultiplayer" --server "$work/my server.ini" --game-dir "$game" >"$work/app.log" 2>&1 &
    pid=$!
    for _ in $(seq 120); do kill -0 "$pid" 2>/dev/null || break; sleep 0.5; done
    if kill "$pid" 2>/dev/null; then cat "$work/app.log"; echo "FAILED: The dedicated server stops when the game closes"; exit 1; fi
    report=$(reports | head -1)
    [ -n "$report" ] || { cat "$work/app.log"; echo "FAILED: The dedicated server starts the game"; exit 1; }
}
start_server
has "library .*libbraintumbler.dylib" "The dedicated server loads the mod"
has "folder .*/Psychonauts.app/Contents$" "The dedicated server starts in the game's data folder"
has "setting BRAIN_TUMBLER_DEDICATED_SERVER=1" "The dedicated server has no player"
has "setting BRAIN_TUMBLER_SERVER_FILE=.*my server.ini" "The dedicated server gets its settings file"

# Some copies keep their data in Contents/Resources, as a package
make_game Resources Psychonautsdata2.pkg
press "Launch"
has "folder .*/Psychonauts.app/Contents/Resources$" "Launch finds data in Resources"
pkill -f "$app/Contents/Helpers/BrainTumblerMultiplayer.app" || true
start_server
has "folder .*/Psychonauts.app/Contents/Resources$" "The dedicated server finds data in Resources"
