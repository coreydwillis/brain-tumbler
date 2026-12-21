#!/bin/bash
set -euo pipefail
export GDK_BACKEND=x11 GSK_RENDERER=cairo GTK_A11Y=none
export HOME="$(mktemp -d)"
mkdir -p captures
python3 launcher/psycoopdx-launcher --launcher >captures/application.log 2>&1 &
pid=$!
trap 'kill "$pid" 2>/dev/null || true' EXIT
for attempt in {1..30}; do
    if ! kill -0 "$pid" 2>/dev/null; then
        cat captures/application.log
        exit 1
    fi
    window=$(xdotool search --onlyvisible --pid "$pid" 2>/dev/null | head -1 || true)
    if [[ -n "$window" ]]; then
        xdotool windowfocus --sync "$window"
        for page in join join-local host profile guide; do
            case "$page" in
                join) xdotool key ctrl+1 ctrl+Page_Up; expected="Join Game / Online" ;;
                join-local) xdotool key ctrl+Page_Down; expected="Join Game / Local" ;;
                host) xdotool key ctrl+2; expected="Host Game" ;;
                profile) xdotool key ctrl+3; expected="Your Profile" ;;
                guide) xdotool key ctrl+4; expected="Controls & Guide" ;;
            esac
            sleep 1
            title=$(xdotool getwindowname "$window")
            if [[ "$title" != *"$expected" ]]; then
                echo "Expected $expected, got $title"
                cat captures/application.log
                exit 1
            fi
            image="captures/launcher-$page-linux.png"
            import -window "$window" "$image"
            read -r width height colors < <(identify -format '%w %h %k\n' "$image")
            if (( width < 500 || height < 360 || colors < 32 )); then
                echo "Unexpected GTK window in $image"
                exit 1
            fi
        done
        if grep -q 'Traceback (most recent call last)' captures/application.log; then
            cat captures/application.log
            exit 1
        fi
        exit 0
    fi
    sleep 1
done
cat captures/application.log
exit 1
