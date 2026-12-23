#!/bin/bash
# Hosts a room on the real PsyNet server from the installed Flatpak, then finds it in the public list and joins it.
# A stand-in game (tests/menu_game.c) presses the menu's keys, so the real game isn't needed.
#
# scripts/test_public_server.sh <folder for the logs>
#
# It puts files in ~/Games, so run it on a test machine. .github/workflows/psynet.yml does.
set -eu
out=${1:?folder for the logs}
mkdir -p "$out"
out=$(cd "$out" && pwd)
cd "$(dirname "$0")/.."
app=io.github.coreydwillis.PsychonautsLauncher
game=$HOME/Games/PsyNetTest/game
mkdir -p "$game/WorkResource"
gcc -m32 -shared -fPIC -Wl,-soname,libmenugame.so -o "$game/libmenugame.so" tests/menu_game_sdl.c
# The real game loads at a fixed address too
gcc -m32 -no-pie -rdynamic -o "$game/Psychonauts" tests/menu_game.c -L"$game" -lmenugame

play() { # name door keys frames
    local home=$HOME/Games/PsyNetTest/$1
    mkdir -p "$home"
    timeout 120 flatpak run --user --env=DOOR="$2" --env=KEYS="$3" --env=FRAMES="$4" --env=HOME="$home" \
        --command=psycoopdx-launcher "$app" --game-dir "$game" > "$out/$1.txt" 2>&1 || echo "$1 stopped with an error"
    cat "$home/.local/share/psycoopdx/game-standby.log" >> "$out/$1.txt" || true
}
code_in() { sed -n "s/.*$2 \([A-Z0-9-]*\).*/\1/p" "$1" 2>/dev/null | head -1; }

play host 3 120:13 2400 &
code=
for _ in $(seq 30); do
    code=$(code_in "$HOME/Games/PsyNetTest/host/.local/share/psycoopdx/game-standby.log" "PsyNet online room ready:")
    [ -n "$code" ] && break
    sleep 1
done
if [ -n "$code" ]; then
    # Search the list for this room's code, so nobody else's room is ever joined:
    # down to Search, Enter, the code, Enter, then down past Show and Sort to the only room left
    keys=240:274,250:274,260:13
    at=280
    for ((i = 0; i < ${#code}; i++)); do
        char=${code:i:1}
        keys+=,$at:$(printf %d "'${char,,}")
        at=$((at + 10))
    done
    keys+=,$at:13,$((at + 20)):274,$((at + 30)):274,$((at + 40)):274,$((at + 60)):13
    play join 1 "$keys" 1200
fi
wait
touch "$out/join.txt"
for name in host join; do
    echo "== $name"
    cat "$out/$name.txt"
done
[ -n "$code" ] || { echo "FAILED: the host's room never opened"; exit 1; }
[ "$(code_in "$out/join.txt" "Joining PsyNet room")" = "$code" ] || { echo "FAILED: $code wasn't in the public list"; exit 1; }
grep -q "Connected to lobby" "$out/join.txt" || { echo "FAILED: the other player couldn't join $code"; exit 1; }
echo "ok: hosted, listed and joined $code through the real server"
