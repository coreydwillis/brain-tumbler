#!/bin/bash
# Hosts a room on the real PsyNet server from the installed Flatpak, then finds it in the public list and joins it.
# A stand-in game (tests/menu_game.c) presses the menu's keys, so the real game isn't needed.
#
# scripts/test_public_server.sh <folder for the logs>
#
# A test build isn't listed unless it's asked for, so this asks. When the server lists only official
# releases, this works only with one of those.
#
# It puts files in ~/Games, so run it on a test machine. .github/workflows/psynet.yml does.
set -eu
out=${1:?folder for the logs}
mkdir -p "$out"
out=$(cd "$out" && pwd)
cd "$(dirname "$0")/.."
app=io.github.coreydwillis.brain-tumbler
game=$HOME/Games/PsyNetTest/game
mkdir -p "$game/WorkResource"
gcc -m32 -shared -fPIC -Wl,-soname,libmenugame.so -o "$game/libmenugame.so" tests/menu_game_sdl.c
# The real game loads at a fixed address too
gcc -m32 -no-pie -rdynamic -o "$game/Psychonauts" tests/menu_game.c -L"$game" -lmenugame

play() { # name door keys frames
    local home=$HOME/Games/PsyNetTest/$1
    mkdir -p "$home"
    timeout 120 flatpak run --user --env=DOOR="$2" --env=KEYS="$3" --env=FRAMES="$4" --env=HOME="$home" --env=BRAIN_TUMBLER_LIST_TEST_BUILD=1 \
        --command=brain-tumbler-multiplayer "$app" --game-dir "$game" > "$out/$1.txt" 2>&1 || echo "$1 stopped with an error"
    cat "$home/.local/share/brain-tumbler-multiplayer/game-standby.log" >> "$out/$1.txt" || true
}

version=$(flatpak info --user "$app" | sed -n 's/^ *Version: *//p')
# Pick an ephemeral room code ourselves because diagnostic logs redact room codes.
# Pre-seeding in-game-menu.ini works on released Flatpaks too without changing redaction.
# Flatpak always sets XDG_CONFIG_HOME to the app's sandbox config dir under the real $HOME.
code=TEST-$(python3 -c 'import secrets; c="ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; print("2"+"".join(secrets.choice(c) for _ in range(7)))')
host_config=$HOME/.var/app/$app/config/brain-tumbler-multiplayer
menu_ini=$host_config/in-game-menu.ini
menu_backup=
mkdir -p "$host_config"
if [ -f "$menu_ini" ]; then
    menu_backup=$(mktemp)
    cp -p "$menu_ini" "$menu_backup"
fi
restore_menu_ini() {
    if [ -n "$menu_backup" ]; then
        mv -f "$menu_backup" "$menu_ini"
    else
        rm -f "$menu_ini"
    fi
}
trap restore_menu_ini EXIT
cat > "$menu_ini" <<EOF
play_online = 1
public_listing = 1
online_chosen = 1
room_code = $code
EOF

# Enter on Play Co-op. From 2.0.3 it lists the save slots, so a second Enter picks the first one.
host_keys=120:13,150:13
case $version in 2.0.[0-2]*) host_keys=120:13 ;; esac
play host 3 "$host_keys" 3600 &
features=1
ready=0
for _ in $(seq 30); do
    if grep -q "PsyNet online room ready:" "$HOME/Games/PsyNetTest/host/.local/share/brain-tumbler-multiplayer/game-standby.log" 2>/dev/null; then
        ready=1
        break
    fi
    sleep 1
done
if [ "$ready" = 1 ]; then
    python3 scripts/check_psynet.py --room "$code" || features=0
    # Search the list for this room's code, so nobody else's room is ever joined
    if [[ $version == 2.0.0* ]]; then
        # 2.0.0 has the games at the bottom: down to Search, then down past Show and Sort to the only room left
        keys=240:274,250:274
        to_room=(274 274 274)
    else
        # Up from the top row to Search, past Back, Help, Sort and Show, then up past Join by Code to the only room left
        keys=210:273,220:273,230:273,240:273,250:273
        to_room=(273 273)
    fi
    keys+=,260:13
    at=280
    for ((i = 0; i < ${#code}; i++)); do
        char=${code:i:1}
        keys+=,$at:$(printf %d "'${char,,}")
        at=$((at + 10))
    done
    keys+=,$at:13
    at=$((at + 20))
    for key in "${to_room[@]}"; do
        keys+=,$at:$key
        at=$((at + 10))
    done
    keys+=,$((at + 10)):13
    play join 1 "$keys" 1200
fi
wait
touch "$out/join.txt"
for name in host join; do
    echo "== $name"
    cat "$out/$name.txt"
done
[ "$ready" = 1 ] || { echo "FAILED: the host's room never opened"; exit 1; }
grep -q "Joining PsyNet room" "$out/join.txt" || { echo "FAILED: $code wasn't in the public list"; exit 1; }
grep -q "Connected to lobby" "$out/join.txt" || { echo "FAILED: the other player couldn't join $code"; exit 1; }
grep -q "joined the game!" "$out/host.txt" || { echo "FAILED: the host never saw the other player join $code"; exit 1; }
[ "$features" = 1 ] || { echo "FAILED: no room ping, players in the menu don't see each other, or too few can join from one connection"; exit 1; }
echo "ok: hosted, listed and joined $code through the real server"
