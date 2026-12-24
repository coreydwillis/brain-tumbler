#!/usr/bin/env python3
"""Checks that a PsyNet server answers from this computer, the way the game asks it.

python3 scripts/check_psynet.py [host[:port]]

It lists the public rooms, which is what the game's Join menu does. It opens no room.
It also says whether the server can show other players in the menu and each room's ping, which
came together in psynet-server 2.3. Exits with 0 when the server answers and 1 when it doesn't.
"""
from __future__ import annotations

import socket
import sys
import time
from pathlib import Path

ASK = b"PSYRELAY1|LIST3|psychonauts"


def ask(address: tuple[str, int], wait: float = 3.0) -> tuple[bool, str]:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
        udp.settimeout(wait)
        try:
            started = time.monotonic()
            udp.sendto(ASK, address)
            reply = udp.recv(2048).decode("utf-8", "replace").split("|")
            took = round((time.monotonic() - started) * 1000)
            if reply[1] == "LIST_CHALLENGE":
                udp.sendto(ASK + b"|" + reply[2].encode(), address)
                while (reply := udp.recv(2048).decode("utf-8", "replace").split("|"))[1] != "LIST_END":
                    pass
                rooms = int(reply[2])  # rows can still arrive after the end marker, so use its count
                return True, f"answered in {took} ms, {rooms} public rooms"
            return False, f"answered with {reply[1]}"
        except (OSError, IndexError, ValueError) as error:
            return False, f"no answer ({error or type(error).__name__})"


def has_menu_players(address: tuple[str, int]) -> bool:
    """Asks to see the menu's players and stops at the server's challenge, so nobody is shown there."""
    for _ in range(3):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
            udp.settimeout(2)
            try:
                udp.sendto(b"PSYRELAY1|MENU|psychonauts|1|Check|", address)
                if udp.recv(2048).startswith(b"PSYRELAY1|LIST_CHALLENGE|"):
                    return True
            except OSError:
                pass
    return False


def main() -> int:
    default = Path(sys.argv[0]).resolve().parents[1] / "deploy" / "psynet.txt"
    spec = sys.argv[1] if len(sys.argv) > 1 else default.read_text(encoding="utf-8").strip()
    host, _, port = spec.partition(":")
    good = 0
    for attempt in range(1, 4):
        ok, text = ask((host, int(port or 27779)))
        good += ok
        print(f"{host}:{port or 27779}, try {attempt}: {text}", flush=True)
        time.sleep(1)
    if good:
        print("Other players in the menu and room pings: "
              + ("yes" if has_menu_players((host, int(port or 27779))) else "no, they need psynet-server 2.3 or later"))
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
