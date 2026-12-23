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
codesign --force --sign - "$game"
}
make_game WorkResource
support="$HOME/Library/Application Support"
mkdir -p "$support/Psychonauts Launcher" "$support/Psychonauts"
printf '{"game_dir": "%s"}\n' "$game" > "$support/Psychonauts Launcher/config.json"

reports() { find "$work" "$support/psycoopdx" -name fake-game.txt 2>/dev/null || true; }

press() {
    reports | while IFS= read -r old; do rm -f "$old"; done
    "$app/Contents/MacOS/PsychonautsLauncher" >"$work/app.log" 2>&1 &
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
        find "$HOME/Library/Logs" "$support/psycoopdx" -name '*.log' -newer "$game/Contents/Info.plist" -exec tail -n 40 {} + || true
        echo "$1: the game didn't start, or stopped early"
        exit 1
    fi
}
has() { if grep -q -- "$1" "$report"; then echo "ok: $2"; else cat "$report"; echo "FAILED: $2"; exit 1; fi; }
hasnt() { if grep -q -- "$1" "$report"; then cat "$report"; echo "FAILED: $2"; exit 1; else echo "ok: $2"; fi; }

# The front page's player count, from a stand-in for the PsyNet server with 3 and 2 players in its games
python3 "$(dirname "$source")/../fake_psynet.py" 27790 3 2 &
server=$!
PSYCOOP_DIRECTORY=127.0.0.1:27790 "$app/Contents/MacOS/PsychonautsLauncher" >"$work/app.log" 2>&1 &
pid=$!
label=$(osascript - "$pid" <<'APPLESCRIPT'
on run {appID}
    set label to "no Multiplayer button"
    tell application "System Events"
        repeat 30 times
            delay 1
            try
                set target to item 1 of (every process whose unix id is (appID as integer))
                set frontmost of target to true
                set found to entire contents of window 1 of target
                repeat with n from 1 to count of found
                    set element to item n of found
                    try
                        if (value of attribute "AXIdentifier" of element) is "Multiplayer" then
                            set label to "Multiplayer button:"
                            try
                                set found_text to value of attribute "AXDescription" of element
                                set label to label & " AXDescription=" & (found_text as text)
                            on error problem
                                set label to label & " AXDescription: " & problem
                            end try
                            try
                                set found_text to value of attribute "AXTitle" of element
                                set label to label & " AXTitle=" & (found_text as text)
                            on error problem
                                set label to label & " AXTitle: " & problem
                            end try
                            try
                                set found_text to value of attribute "AXValue" of element
                                set label to label & " AXValue=" & (found_text as text)
                            on error problem
                                set label to label & " AXValue: " & problem
                            end try
                            try
                                set found_text to description of element
                                set label to label & " description=" & (found_text as text)
                            on error problem
                                set label to label & " description: " & problem
                            end try
                            if label contains "players online" then return label
                        end if
                    end try
                end repeat
            end try
        end repeat
    end tell
    return label
end run
APPLESCRIPT
)
kill "$pid" "$server" 2>/dev/null || true
wait "$pid" "$server" 2>/dev/null || true
case "$label" in
    *"5 players online"*) echo "ok: The front page shows 5 players online" ;;
    *) cat "$work/app.log"; echo "FAILED: The front page shows the player count ($label)"; exit 1 ;;
esac

press "Single Player"
has "folder .*/Psychonauts.app/Contents$" "Single Player starts in the game's data folder"
has "library .*libpsygraphics.dylib" "Single Player loads the graphics library"
hasnt "library .*libpsycoopdx.dylib" "Single Player leaves multiplayer out"
has "setting PSY_TWEAKS=.*fix" "Single Player has the bug fixes on"
report="$support/Psychonauts/psygraphics.log"
has "lua=1" "The bug fixes find the game's functions"

press "Multiplayer"
has "folder .*/Psychonauts.app/Contents$" "Multiplayer starts in the game's data folder"
has "library .*libpsycoopdx.dylib" "Multiplayer loads the mod"
has "library .*libpsygraphics.dylib" "Multiplayer loads the graphics library"
has "setting PSYCOOP_FIX_KNOWN_BUGS=1" "Multiplayer has the bug fixes on"
hasnt "setting PSY_TWEAKS=" "Multiplayer leaves the rules to the host"
hasnt "setting PSYCOOP_HOST_FILE=." "Multiplayer opens the menu without hosting"
report="$HOME/Library/Logs/psycoopdx.log"
has "Resolved gGameApp via Mach-O symtab" "The mod finds the game's functions"
hasnt "Resolved .* via slide" "The mod guesses no addresses"
pkill -f "$app/Contents/Helpers/PsyCoopDX.app" || true

press "Host a Game" "Start Hosting"
has "library .*libpsycoopdx.dylib" "Start Hosting loads the mod"
has "setting PSYCOOP_HOST_FILE=.*/hosting.json" "Start Hosting gives the game its setup"
report="$support/PsyCoopDX/hosting.json"
has '"brain-tumbler-hosting"' "The hosting setup is saved"
hasnt '"password"' "The hosting setup has no password"
pkill -f "$app/Contents/Helpers/PsyCoopDX.app" || true

press "Single Player"
hasnt "library .*libpsycoopdx.dylib" "Single Player works after Multiplayer"

# A dedicated server starts from the command line
start_server() {
    reports | while IFS= read -r old; do rm -f "$old"; done
    "$app/Contents/Helpers/PsyCoopDX.app/Contents/MacOS/PsyCoopDX" --server "$work/my server.ini" --game-dir "$game" >"$work/app.log" 2>&1 &
    pid=$!
    for _ in $(seq 120); do kill -0 "$pid" 2>/dev/null || break; sleep 0.5; done
    if kill "$pid" 2>/dev/null; then cat "$work/app.log"; echo "FAILED: The dedicated server stops when the game closes"; exit 1; fi
    report=$(reports | head -1)
    [ -n "$report" ] || { cat "$work/app.log"; echo "FAILED: The dedicated server starts the game"; exit 1; }
}
start_server
has "library .*libpsycoopdx.dylib" "The dedicated server loads the mod"
has "folder .*/Psychonauts.app/Contents$" "The dedicated server starts in the game's data folder"
has "setting PSYCOOP_DEDICATED_SERVER=1" "The dedicated server has no player"
has "setting PSYCOOP_SERVER_FILE=.*my server.ini" "The dedicated server gets its settings file"

# Some copies keep their data in Contents/Resources, as a package
make_game Resources Psychonautsdata2.pkg
press "Single Player"
has "folder .*/Psychonauts.app/Contents/Resources$" "Single Player finds data in Resources"
press "Multiplayer"
has "folder .*/Psychonauts.app/Contents/Resources$" "Multiplayer finds data in Resources"
pkill -f "$app/Contents/Helpers/PsyCoopDX.app" || true
start_server
has "folder .*/Psychonauts.app/Contents/Resources$" "The dedicated server finds data in Resources"
