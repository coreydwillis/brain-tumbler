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
play host 3 120:13 2400 &
sleep 18
# Down five times to the first room, then Enter
play join 1 240:274,250:274,260:274,270:274,280:274,300:13 1200
wait
for name in host join; do
    echo "== $name"
    cat "$out/$name.txt"
done
grep -q "PsyNet online room ready" "$out/host.txt" || { echo "FAILED: the host's room never opened"; exit 1; }
grep -q "Connected to lobby" "$out/join.txt" || { echo "FAILED: the other player couldn't find or join the room"; exit 1; }
echo "ok: hosted, listed and joined through the real server"
