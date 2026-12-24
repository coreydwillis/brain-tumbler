"""Counts the players in public multiplayer games, for the front page.

The PsyNet server lists each public room with its number of players (LIST3 in psynet-server's
docs/protocol.md). Rooms with a password are included. Unlisted rooms never leave the server.
OnlinePlayers.cs and OnlinePlayers.swift do the same on Windows and macOS.
"""
from __future__ import annotations

import os
import re
import socket
import time
import urllib.request

DEFAULT_SERVER = "2.31.227.157:27779"
SERVER_URL = "https://raw.githubusercontent.com/coreydwillis/brain-tumbler/main/deploy/psynet.txt"
REQUEST = "PSYRELAY1|LIST3|psychonauts"
ATTEMPTS = 3
ATTEMPT_SECONDS = 1.2

_found_server: tuple[str, int] | None = None


def parse_server(text: str) -> tuple[str, int] | None:
    """The first host:port in the text. Lines that start with # are comments."""
    for line in text.splitlines():
        match = re.fullmatch(r"([A-Za-z0-9.-]{1,253}):([0-9]{1,5})", line.strip())
        if match and 1 <= int(match[2]) <= 65535:
            return match[1], int(match[2])
    return None


def find_server() -> tuple[str, int]:
    """The server multiplayer uses by default. BRAIN_TUMBLER_DIRECTORY replaces it, as it does in the game."""
    global _found_server
    chosen = parse_server(os.environ.get("BRAIN_TUMBLER_DIRECTORY", ""))
    if chosen:
        return chosen
    if _found_server is None:
        try:
            with urllib.request.urlopen(SERVER_URL, timeout=5) as response:
                _found_server = parse_server(response.read(512).decode("ascii"))
        except (OSError, ValueError):
            pass
    return _found_server or parse_server(DEFAULT_SERVER)


def count_players(server: tuple[str, int]) -> int | None:
    """Players in all public rooms, or None when the server didn't give a complete list."""
    for _ in range(ATTEMPTS):
        try:
            total = _ask(server)
        except OSError:
            total = None
        if total is not None:
            return total
    return None


def _ask(server: tuple[str, int]) -> int | None:
    rooms: dict[str, int] = {}
    expected = None
    answered = False
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
        udp.settimeout(ATTEMPT_SECONDS)
        udp.connect(server)
        udp.send(REQUEST.encode())
        deadline = time.monotonic() + ATTEMPT_SECONDS
        while (left := deadline - time.monotonic()) > 0:
            udp.settimeout(left)
            parts = udp.recv(1024).decode("utf-8", "replace").split("|")
            if parts[0] != "PSYRELAY1" or len(parts) < 3:
                continue
            if parts[1] == "LIST_CHALLENGE" and not answered and re.fullmatch(r"[0-9]{1,20}-[0-9]{1,20}", parts[2]):
                udp.send(f"{REQUEST}|{parts[2]}".encode())
                answered = True
            elif parts[1] == "LOBBY" and len(parts) >= 13 and re.fullmatch(r"[0-9]{1,3}", parts[5]):
                rooms[parts[2]] = int(parts[5])
            elif parts[1] == "LIST_END" and re.fullmatch(r"[0-9]{1,4}", parts[2]):
                expected = int(parts[2])
            # The end marker can arrive before some of the rooms
            if expected is not None and len(rooms) >= expected:
                return sum(rooms.values())
    return None


def refresh_seconds(players: int | None) -> int:
    """How long to wait before asking again: less while nobody is online, so the first player shows up soon."""
    return 10 if players == 0 else 30


def label(players: int) -> str:
    if players == 0:
        return "No players online"
    return "1 player online" if players == 1 else f"{players} players online"
