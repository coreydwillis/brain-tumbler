#!/bin/bash
# Hosts a room on the real PsyNet server from the installed Flatpak, then finds it in the public list and joins it.
# A stand-in game presses the menu's keys, so the real game isn't needed.
set -u
cd "$(dirname "$0")/.."
app=io.github.coreydwillis.PsychonautsLauncher
game=$HOME/Games/Psychonauts
out=${1:?folder for the logs}
mkdir -p "$game" "$out"
gcc -m32 -shared -fPIC -Wl,-soname,libmenugame.so -o "$game/libmenugame.so" tests/menu_game_sdl.c
gcc -m32 -no-pie -rdynamic -w -o "$game/Psychonauts" tests/menu_game.c -L"$game" -lmenugame
mkdir -p "$game/WorkResource"

play() { # name door keys frames
    mkdir -p "$HOME/Games/$1"
    timeout 120 flatpak run --user --env=DOOR="$2" --env=KEYS="$3" --env=FRAMES="$4" --env=HOME="$HOME/Games/$1" \
        --command=psycoopdx-launcher "$app" --game-dir "$game" > "$out/$1.txt" 2>&1
    cat "$HOME/Games/$1"/.local/share/psycoopdx/*.log >> "$out/$1.txt"
}
play host 3 120:13 2400 &
sleep 18
# Down five times to the first room, then Enter
play join 1 240:274,250:274,260:274,270:274,280:274,300:13 1200
wait
if [ ! -s "$out/host.txt" ]; then
    ls -la "$HOME"/Games/host/.local/share/psycoopdx "$game"
    flatpak run --user --env=FRAMES=5 --env=LD_DEBUG=libs,files --command=sh "$app" -c "cd $game; LD_PRELOAD=/app/share/psycoopdx/libpsycoopdx.so LD_LIBRARY_PATH=/app/share/psycoopdx/lib32:/app/lib/i386-linux-gnu:. ./Psychonauts; echo exit \$?" 2>&1 | tail -60
fi
for name in host join; do echo "== $name"; cat "$out/$name.txt"; done
grep -q "PsyNet online room ready" "$out/host.txt" && grep -q "Connected to lobby" "$out/join.txt"
