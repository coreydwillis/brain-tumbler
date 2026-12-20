#!/bin/bash
set -euo pipefail
export GDK_BACKEND=x11 GSK_RENDERER=cairo GTK_A11Y=none
export HOME="$(mktemp -d)"
mkdir -p captures
python3 launcher/psycoopdx-launcher >captures/application.log 2>&1 &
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
                join) xdotool key --window "$window" ctrl+1 ctrl+Page_Up ;;
                join-local) xdotool key --window "$window" ctrl+Page_Down ;;
                host) xdotool key --window "$window" ctrl+2 ;;
                profile) xdotool key --window "$window" ctrl+3 ;;
                guide) xdotool key --window "$window" ctrl+4 ;;
            esac
            sleep 1
            image="captures/launcher-$page-linux.png"
            import -window "$window" "$image"
            read -r width height colors < <(identify -format '%w %h %k\n' "$image")
            if (( width < 500 || height < 360 || colors < 32 )); then
                echo "Unexpected GTK window in $image"
                exit 1
            fi
        done
        # Compare rendered pixels so a failed navigation shortcut cannot produce five identical captures.
        for page in join-local host profile guide; do
            if compare -metric AE captures/launcher-join-linux.png "captures/launcher-$page-linux.png" null: 2>/dev/null; then
                echo "Navigation to $page did not change the rendered launcher"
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
