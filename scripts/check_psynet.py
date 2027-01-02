#!/usr/bin/env python3
"""Checks that a PsyNet server answers from this computer, the way the game asks it.

python3 scripts/check_psynet.py [host[:port]] [--room CODE]

It lists the public rooms, which is what the game's Join menu does. It opens no room.
It also says whether the server can show other players in the menu and each room's ping, which
came together in psynet-server 2.3. Exits with 0 when the server answers and 1 when it doesn't.

--room tries more for real, for tests: it waits for the ping of that open room, puts two players
whose names start with Check in the menu for a few seconds, and starts 6 joins of the room from this
computer without finishing them. Servers before 2.3.1 take 4.
"""
from __future__ import annotations

import secrets
import socket
import sys
import time
from pathlib import Path

ASK = b"PSYRELAY1|LIST3|psychonauts"


def room_ping(address: tuple[str, int], code: str) -> int | None:
    """The ping in one room's row, or None when the room isn't listed or its row has none."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
        udp.settimeout(2)
        try:
            udp.sendto(ASK, address)
            token = udp.recv(2048).decode("utf-8", "replace").split("|")[2]
            udp.sendto(ASK + b"|" + token.encode(), address)
            while True:
                row = udp.recv(2048).decode("utf-8", "replace").split("|")
                if row[1] == "LOBBY" and row[2] == code:
                    return int(row[13]) if len(row) > 13 and row[13].isdigit() else None
        except (OSError, IndexError):
            return None


def menu_players_meet(address: tuple[str, int]) -> bool:
    """Puts two players in the menu, under a version no game has, and checks that each is shown the other."""
    names = [f"Check{secrets.token_hex(3)}" for _ in range(2)]
    seen = [False, False]
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as one, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as two:
        tokens = [b"", b""]
        for udp in (one, two):
            udp.settimeout(0.5)
        for _ in range(12):
            for i, udp in enumerate((one, two)):
                try:
                    udp.sendto(f"PSYRELAY1|MENU|psychonauts|65535|{names[i]}|raz".encode() + tokens[i], address)
                    tokens[i] = b""
                    reply = udp.recv(2048).decode("utf-8", "replace").split("|")
                    if reply[1] == "LIST_CHALLENGE":
                        tokens[i] = b"|" + reply[2].encode()
                    elif reply[1] == "MENU" and names[1 - i] in reply[2:]:
                        seen[i] = True
                except (OSError, IndexError):
                    pass
            if all(seen):
                break
            time.sleep(0.25)
        for udp in (one, two):
            udp.sendto(b"PSYRELAY1|MENU_LEAVE", address)
    return all(seen)


def joins_answered(address: tuple[str, int], code: str, joins: int = 6) -> int:
    """How many players from this connection the room's host answers. It leaves 2 of the 8 places free."""
    head = b"PSY2%c" + bytes([len(code)]) + code.encode()
    challenge = b"PSYRELAY1|LIST_CHALLENGE|"
    players = [(socket.socket(socket.AF_INET, socket.SOCK_DGRAM), secrets.token_bytes(16)) for _ in range(joins)]
    tokens: dict[bytes, bytes] = {}
    answered = set()
    for _ in range(8):
        for udp, player in players:
            if player in answered:
                continue
            udp.settimeout(0.5)
            try:
                udp.sendto(head % b"Q" + player + tokens.get(player, b""), address)
                reply = udp.recv(2048)
                if reply.startswith(challenge):
                    tokens[player] = reply[len(challenge):]
                elif reply.startswith(head % b"K" + player):
                    answered.add(player)
            except OSError:
                pass
    for udp, _ in players:
        udp.close()
    return len(answered)


def check_room(address: tuple[str, int], code: str) -> int:
    ping = None
    for _ in range(15):
        ping = room_ping(address, code)
        if ping:
            break
        time.sleep(1)
    print(f"The list shows a ping for {code}: " + (f"{ping} ms" if ping else "no"), flush=True)
    meet = menu_players_meet(address)
    print("Two players in the menu see each other: " + ("yes" if meet else "no"), flush=True)
    joins = joins_answered(address, code)
    print(f"Players from one connection who can join: {joins} of 6", flush=True)
    return 0 if ping and meet and joins == 6 else 1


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
    args = sys.argv[1:]
    room = ""
    if "--room" in args:
        at = args.index("--room")
        room = args[at + 1]
        del args[at:at + 2]
    spec = args[0] if args else default.read_text(encoding="utf-8").strip()
    host, _, port = spec.partition(":")
    if room:
        return check_room((host, int(port or 27779)), room)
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
