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


def _subnet24(ip: str) -> str:
    parts = (ip or "").split(".")
    return ".".join(parts[:3]) if len(parts) == 4 else ""


@dataclass
class RelayLobby:
    room_code: str
    host_ip: str
    game_port: int
    player_count: int
    max_players: int
    gamemode: str
    host_level: str
    host_name: str
    has_password: bool = False
    server_name: str = ""


def parse_host_port(raw: str, default_port: int = 27779) -> tuple[str, int] | None:
    s = (raw or "").strip()
    if not s:
        return None
    if ":" in s:
        h, p = s.rsplit(":", 1)
        h = h.strip()
        if not h:
            return None
        try:
            port = int(p.strip())
            if not (1 <= port <= 65535):
                return None
            return h, port
        except ValueError:
            return None
    return s, default_port


def query_relay_lobbies(relay_host: str, relay_port: int = 27779, timeout_sec: float = 1.2) -> list[RelayLobby]:
    """Queries an open-source PsyNet (psycoop_relay) server via PSYRELAY1|LIST."""
    if not relay_host:
        return []
    found: dict[str, RelayLobby] = {}
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.settimeout(0.25)
            s.sendto(b"PSYRELAY1|LIST", (relay_host, relay_port))
            deadline = time.monotonic() + timeout_sec
            while time.monotonic() < deadline:
                try:
                    data, _ = s.recvfrom(1024)
                except socket.timeout:
                    if found:
                        break
                    continue
                line = data.decode("utf-8", errors="ignore").strip()
                parts = line.split("|")
                if len(parts) >= 10 and parts[0] == "PSYRELAY1" and parts[1] == "LOBBY":
                    try:
                        has_pw = (parts[10] == "1") if len(parts) >= 11 else False
                        sname = parts[11] if len(parts) >= 12 and parts[11].strip() else f"{parts[9]}'s Lobby"
                        found[parts[2]] = RelayLobby(
                            room_code=parts[2],
                            host_ip=parts[3],
                            game_port=int(parts[4]),
                            player_count=int(parts[5]),
                            max_players=int(parts[6]),
                            gamemode=parts[7],
                            host_level=parts[8],
                            host_name=parts[9],
                            has_password=has_pw,
                            server_name=sname,
                        )
                    except ValueError:
                        pass
    except OSError:
        return []
    return sorted(found.values(), key=lambda r: (r.host_name.lower(), r.room_code))


class LanLobbyScanner:
    """Non-blocking UDP listener for PSYCOOP1 LAN lobby beacons (deduplicated across multi-NIC hosts)."""

    def __init__(self, port: int = DISCOVERY_PORT):
        self.port = port
        self._sock: socket.socket | None = None
        self._lobbies: dict[tuple[str, int], LanLobby] = {}
        self._local_sub24 = _subnet24(detect_lan_ip())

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
        key = (parts[6].strip().lower(), game_port)
        existing = self._lobbies.get(key)
        chosen_ip = sender_ip
        if existing is not None and existing.host_ip != sender_ip:
            # Prefer the interface in our own /24 subnet; otherwise keep the existing IP while fresh
            ex_same = self._local_sub24 and (_subnet24(existing.host_ip) == self._local_sub24)
            new_same = self._local_sub24 and (_subnet24(sender_ip) == self._local_sub24)
            if ex_same and not new_same:
                chosen_ip = existing.host_ip
            elif not new_same and (now - existing.last_seen) < 3.0:
                chosen_ip = existing.host_ip
        lobby = LanLobby(
            host_ip=chosen_ip,
            game_port=game_port,
            player_count=count,
            max_players=max_p,
            gamemode=parts[4],
            host_level=parts[5],
            host_name=parts[6],
            last_seen=now,
        )
        self._lobbies[key] = lobby
