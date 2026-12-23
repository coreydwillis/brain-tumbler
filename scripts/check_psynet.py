#!/usr/bin/env python3
"""Checks that a PsyNet server answers from this computer, the way the game asks it.

python3 scripts/check_psynet.py [host[:port]]

It lists the public rooms, which is what the game's Join menu does. It opens no room.
Exits with 0 when the server answers and 1 when it doesn't.
"""
from __future__ import annotations

import socket
import sys
import time
from pathlib import Path

ASK = b"PSYRELAY1|LIST3|psychonauts"


def ask(address: tuple[str, int], source_port: int = 0, wait: float = 3.0) -> tuple[bool, str]:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
        udp.settimeout(wait)
        try:
            udp.bind(("0.0.0.0", source_port))
            started = time.monotonic()
            udp.sendto(ASK, address)
            reply = udp.recv(2048).decode("utf-8", "replace").split("|")
            took = round((time.monotonic() - started) * 1000)
            if reply[1] == "LIST_CHALLENGE":
                udp.sendto(ASK + b"|" + reply[2].encode(), address)
                rooms = 0
                while (reply := udp.recv(2048).decode("utf-8", "replace").split("|"))[1] != "LIST_END":
                    rooms += reply[1] == "LOBBY"
                return True, f"answered in {took} ms, {rooms} public rooms"
            return False, f"answered with {reply[1]}"
        except (OSError, IndexError) as error:
            return False, f"no answer ({error or type(error).__name__})"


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
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
