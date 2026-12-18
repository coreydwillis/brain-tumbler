from __future__ import annotations

import ipaddress
import socket
import time
from dataclasses import dataclass

DISCOVERY_PORT = 27778


@dataclass
class LanLobby:
    host_ip: str
    game_port: int
    player_count: int
    max_players: int
    gamemode: str
    host_level: str
    host_name: str
    last_seen: float


def encode_room_code(ip: str, port: int) -> str | None:
    try:
        addr = ipaddress.IPv4Address(ip.strip())
    except ValueError:
        return None
    if not (1 <= port <= 65535):
        return None
    b = addr.packed
    return f"PSY-{b[0]:02X}{b[1]:02X}-{b[2]:02X}{b[3]:02X}-{port:04X}"


def decode_room_code(text: str) -> tuple[str, int] | None:
    s = (text or "").strip()
    if not s:
        return None

    upper = s.upper()
    if upper.startswith("PSY-"):
        hx = upper[4:].replace("-", "").replace(" ", "")
        if len(hx) != 12:
            return None
        try:
            raw = bytes.fromhex(hx[:8])
            port = int(hx[8:12], 16)
            if not (1 <= port <= 65535):
                return None
            return f"{raw[0]}.{raw[1]}.{raw[2]}.{raw[3]}", port
        except ValueError:
            return None

    ip_part = s
    port = 27777
    if ":" in s:
        ip_part, port_s = s.rsplit(":", 1)
        try:
            port = int(port_s)
            if not (1 <= port <= 65535):
                return None
        except ValueError:
            return None

    try:
        ipaddress.IPv4Address(ip_part)
    except ValueError:
        return None
    return ip_part, port


def detect_lan_ip() -> str:
    """Best-effort detection of the host's primary LAN IPv4 address (zero network traffic)."""
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.connect(("192.0.2.1", 80))
            return s.getsockname()[0]
    except OSError:
        return "127.0.0.1"


class LanLobbyScanner:
    """Non-blocking UDP listener for PSYCOOP1 LAN lobby beacons."""

    def __init__(self, port: int = DISCOVERY_PORT):
        self.port = port
        self._sock: socket.socket | None = None
        self._lobbies: dict[tuple[str, int], LanLobby] = {}

    def start(self) -> bool:
        self.stop()
        try:
            s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            if hasattr(socket, "SO_REUSEPORT"):
                try:
                    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEPORT, 1)
                except OSError:
                    pass
            s.setblocking(False)
            s.bind(("", self.port))
            self._sock = s
            return True
        except OSError:
            return False

    def stop(self) -> None:
        if self._sock is not None:
            try:
                self._sock.close()
            except OSError:
                pass
            self._sock = None

    def poll(self, timeout_sec: float = 6.0) -> list[LanLobby]:
        now = time.monotonic()
        if self._sock is not None:
            while True:
                try:
                    data, addr = self._sock.recvfrom(512)
                except BlockingIOError:
                    break
                except OSError:
                    break
                self._parse(data.decode("utf-8", errors="ignore"), addr[0], now)

        # Prune expired lobbies
        self._lobbies = {
            k: v for k, v in self._lobbies.items() if (now - v.last_seen) <= timeout_sec
        }
        return sorted(self._lobbies.values(), key=lambda x: (x.host_name.lower(), x.host_ip))

    def _parse(self, payload: str, sender_ip: str, now: float) -> None:
        parts = payload.strip().split("|")
        if len(parts) < 7 or parts[0] != "PSYCOOP1":
            return
        try:
            game_port = int(parts[1])
            count = int(parts[2])
            max_p = int(parts[3])
        except ValueError:
            return
        lobby = LanLobby(
            host_ip=sender_ip,
            game_port=game_port,
            player_count=count,
            max_players=max_p,
            gamemode=parts[4],
            host_level=parts[5],
            host_name=parts[6],
            last_seen=now,
        )
        self._lobbies[(sender_ip, game_port)] = lobby
