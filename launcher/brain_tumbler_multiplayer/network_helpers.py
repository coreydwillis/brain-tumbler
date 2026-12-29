from __future__ import annotations

import ipaddress
import re
import socket
import time
from dataclasses import dataclass

from .content_filter import valid_public_name

DISCOVERY_PORT = 27778
ROOM_CODE_PREFIXES: tuple[str, ...] = (
    "CAMP",
    "MIND",
    "VELV",
    "MILK",
    "PSI",
    "BRAIN",
    "ROCK",
    "LUNG",
    "CUBE",
    "VAULT",
)
_HOSTNAME_RE = re.compile(
    r"^[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?(?:\.[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?)*$"
)
_ROOM_CODE_RE = re.compile(r"^[A-Za-z0-9_-]{2,32}$")
# Windows and Mac servers up to 2.1.3 made room codes that start like a direct invite
_OLD_SERVER_CODE_RE = re.compile(r"^PSY-[A-HJ-NP-Z2-9]{8}$")
# The host key fingerprint the game shows in its invite (CODE@relay:port#FINGERPRINT).
_FINGERPRINT_ALPHABET = set("23456789ABCDEFGHJKLMNPQRSTUVWXYZ")


def split_host_fingerprint(raw: str) -> tuple[str, str]:
    """Splits '#FINGERPRINT' off an invite. Returns (rest, fingerprint); fingerprint is '' if absent or malformed."""
    s = (raw or "").strip()
    if "#" not in s:
        return s, ""
    rest, _, tail = s.rpartition("#")
    fp = tail.replace("-", "").replace(" ", "").upper()
    if len(fp) != 16 or any(ch not in _FINGERPRINT_ALPHABET for ch in fp):
        return rest.strip(), ""
    return rest.strip(), fp


# PsyNet servers list several games. This is ours, with kProtocolVersion from src/net/packet.h.
PSYNET_GAME = "psychonauts"
PROTOCOL_VERSION = 11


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
    has_password: bool = False
    server_name: str = ""
    version: int = PROTOCOL_VERSION

    @property
    def joinable(self) -> bool:
        return self.version == PROTOCOL_VERSION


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
    version: int = PROTOCOL_VERSION

    @property
    def joinable(self) -> bool:
        return self.version == PROTOCOL_VERSION


@dataclass
class RelayPingResult:
    reachable: bool
    latency_ms: int
    public_rooms: int
    total_rooms: int
    message: str


@dataclass
class RelayQueryResult:
    reachable: bool
    latency_ms: int
    lobbies: list[RelayLobby]
    message: str


@dataclass
class JoinTargetInfo:
    kind: str  # empty | invite_code | direct_ip | room_code | invalid_invite | invalid
    summary: str
    ready: bool
    host: str = ""
    port: int = 27777
    room_code: str = ""
    host_fingerprint: str = ""


def _is_valid_host(host: str) -> bool:
    if not host or len(host) > 253 or host.isdigit():
        return False
    try:
        ipaddress.IPv4Address(host)
        return True
    except ValueError:
        pass
    return bool(_HOSTNAME_RE.match(host))


def explain_relay_error(raw: str) -> str:
    s = (raw or "").strip()
    if not s:
        return "Enter a PsyNet relay server address (e.g. relay.example.com:27779)."
    if s.isdigit():
        return f"'{s}' is a port number, not a server address. Include the hostname or IP (e.g. myserver.com:{s})."
    return "Invalid relay address. Use hostname:port or IP:port (e.g. relay.example.com:27779)."


def parse_host_port(raw: str, default_port: int = 27779) -> tuple[str, int] | None:
    s = (raw or "").strip()
    if not s:
        return None
    if s.lower().startswith("udp://"):
        s = s[6:].strip()
    if "://" in s or "/" in s or any(ch.isspace() for ch in s):
        return None
    if ":" in s:
        h, p = s.rsplit(":", 1)
        h = h.strip()
        if not _is_valid_host(h):
            return None
        try:
            port = int(p.strip())
            if not (1 <= port <= 65535):
                return None
            return h, port
        except ValueError:
            return None
    if not _is_valid_host(s):
        return None
    return s, default_port


def format_online_invite(room_code: str, relay_spec: str) -> str:
    """Formats a single-string online invite (e.g. CAMP-482@relay.example.com:27779)."""
    code = (room_code or "").strip() or "CAMP-101"
    parsed = parse_host_port(relay_spec, 27779)
    if not parsed:
        return code
    return f"{code}@{parsed[0]}:{parsed[1]}"


def record_recent_relay(recent: list[str] | None, relay_spec: str, limit: int = 6) -> list[str]:
    """Prepends a normalized host:port relay address to the recent relay list (deduplicated)."""
    parsed = parse_host_port(relay_spec, 27779)
    existing = [str(x).strip() for x in (recent or []) if parse_host_port(str(x), 27779)]
    if not parsed:
        return existing[:limit]
    norm = f"{parsed[0]}:{parsed[1]}"
    out = [norm]
    seen = {norm.lower()}
    for item in existing:
        p = parse_host_port(item, 27779)
        if not p:
            continue
        k = f"{p[0]}:{p[1]}"
        if k.lower() not in seen:
            seen.add(k.lower())
            out.append(k)
            if len(out) >= limit:
                break
    return out


# Room, server, host fingerprint and a 64-byte password in base64 all fit
MAX_INVITE = 400


def without_invite_password(invite: str) -> str:
    """An invite can end in #FINGERPRINT.PASSWORD. This drops the password, for text saved to a file."""
    rest, mark, last = (invite or "").rpartition("#")
    if not mark or "." not in last:
        return invite or ""
    fingerprint = last.split(".", 1)[0]
    return f"{rest}#{fingerprint}" if fingerprint else rest


def parse_online_invite(raw_input: str) -> tuple[str, str, int] | None:
    """Parses ROOM@host[:port] or braintumbler://host[:port]/ROOM into (room_code, relay_host, relay_port)."""
    s = (raw_input or "").strip()
    if not s or len(s) > MAX_INVITE or any(ord(ch) < 32 or ord(ch) == 127 for ch in s):
        return None
    # A "#FINGERPRINT" suffix pins the host's key; classify_join_target reads it.
    s, _ = split_host_fingerprint(s)
    low = s.lower()
    if low.startswith("braintumbler://"):
        rest = s[15:].strip()
        if "/" in rest:
            host_part, room_part = rest.split("/", 1)
            room_part = room_part.strip().strip("/")
            parsed = parse_host_port(host_part, 27779)
            if parsed and _ROOM_CODE_RE.match(room_part) and not room_part.isdigit():
                return room_part, parsed[0], parsed[1]
        return None
    if "@" in s:
        room_part, host_part = s.split("@", 1)
        room_part = room_part.strip()
        parsed = parse_host_port(host_part, 27779)
        if parsed and _ROOM_CODE_RE.match(room_part) and not room_part.isdigit():
            return room_part, parsed[0], parsed[1]
    return None


def classify_join_target(raw_input: str, relay_spec: str = "") -> JoinTargetInfo:
    s = (raw_input or "").strip()
    if not s:
        return JoinTargetInfo(
            kind="empty",
            summary="Paste an Online Invite (CAMP-482@host:27779), Invite Code (PSY-...), IP:Port, or Room Code.",
            ready=False,
        )
    s = s.removeprefix("Join my Brain Tumbler room. Paste this in Join Game: ").strip()
    s, fingerprint = split_host_fingerprint(s)
    online_bundle = parse_online_invite(s)
    if online_bundle:
        rcode, rhost, rport = online_bundle
        checked = " (host checked)" if fingerprint else ""
        return JoinTargetInfo(
            kind="room_code",
            summary=f"Online Invite -> Room '{rcode}' on {rhost}:{rport}{checked}",
            ready=True,
            host=rhost,
            port=rport,
            room_code=rcode,
            host_fingerprint=fingerprint,
        )
    upper = s.upper()
    if _OLD_SERVER_CODE_RE.match(upper):
        s = upper
    elif upper.startswith("PSY-"):
        decoded = decode_room_code(s)
        if decoded:
            return JoinTargetInfo(
                kind="invite_code",
                summary=f"Direct Invite Code -> {decoded[0]}:{decoded[1]}",
                ready=True,
                host=decoded[0],
                port=decoded[1],
            )
        # Allow custom PSY-... room codes only when they don't look like a broken hex invite code,
        # otherwise warn the user about the expected PSY-XXXX-XXXX-XXXX format.
        return JoinTargetInfo(
            kind="invalid_invite",
            summary="Incomplete Invite Code. Expected PSY-XXXX-XXXX-XXXX (or use a Room Code like CAMP-482).",
            ready=False,
        )

    decoded = decode_room_code(s)
    if decoded:
        return JoinTargetInfo(
            kind="direct_ip",
            summary=f"Direct IP -> {decoded[0]}:{decoded[1]}",
            ready=True,
            host=decoded[0],
            port=decoded[1],
        )

    if _ROOM_CODE_RE.match(s) and not s.isdigit():
        parsed_relay = parse_host_port(relay_spec, 27779)
        if parsed_relay:
            return JoinTargetInfo(
                kind="room_code",
                summary=f"Online Room Code '{s}' via {parsed_relay[0]}:{parsed_relay[1]}",
                ready=True,
                host=parsed_relay[0],
                port=parsed_relay[1],
                room_code=s,
            )
        return JoinTargetInfo(
            kind="room_code",
            summary=f"Online Room Code '{s}' - enter a PsyNet Relay Server below to join.",
            ready=False,
            room_code=s,
        )

    return JoinTargetInfo(
        kind="invalid",
        summary="Enter a valid Invite Code (PSY-...), IP:Port, or Room Code (letters, numbers, - or _).",
        ready=False,
    )


def ping_relay_server(relay_host: str, relay_port: int = 27779, timeout_sec: float = 1.2) -> RelayPingResult:
    """Sends PSYRELAY1|PING|psychonauts to verify reachability and round-trip latency."""
    parsed = parse_host_port(f"{relay_host}:{relay_port}", relay_port) if relay_host else None
    if not parsed:
        return RelayPingResult(False, 0, 0, 0, explain_relay_error(relay_host))
    host, port = parsed
    t0 = time.monotonic()
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.settimeout(timeout_sec)
            s.connect((host, port))
            s.send(f"PSYRELAY1|PING|{PSYNET_GAME}".encode("ascii"))
            data, _ = s.recvfrom(512)
            latency_ms = max(1, int((time.monotonic() - t0) * 1000))
            parts = data.decode("utf-8", errors="ignore").strip().split("|")
            if parts[:2] == ["PSYRELAY1", "UNSUPPORTED_GAME"]:
                return RelayPingResult(False, 0, 0, 0, f"{host}:{port} doesn't host Psychonauts rooms.")
            if len(parts) >= 2 and parts[0] == "PSYRELAY1" and parts[1] == "PONG":
                pub = int(parts[2]) if len(parts) >= 3 and parts[2].isdigit() else 0
                tot = int(parts[3]) if len(parts) >= 4 and parts[3].isdigit() else pub
                label = parts[4].strip() if len(parts) >= 5 and parts[4].strip() else ""
                motd = parts[5].strip() if len(parts) >= 6 and parts[5].strip() else ""
                noun = "public server" if pub == 1 else "public servers"
                prefix = f"{label} - " if label else ""
                suffix = f" | {motd}" if motd else ""
                return RelayPingResult(True, latency_ms, pub, tot, f"{prefix}Online ({latency_ms} ms) - {pub} {noun}{suffix}")
    except socket.gaierror:
        return RelayPingResult(False, 0, 0, 0, f"Could not resolve hostname '{host}'.")
    except socket.timeout:
        return RelayPingResult(
            False, 0, 0, 0, f"No response from {host}:{port} (is brain_tumbler_relay running on UDP {port}?)."
        )
    except OSError as exc:
        return RelayPingResult(False, 0, 0, 0, f"Connection error for {host}:{port}: {exc}")
    return RelayPingResult(False, 0, 0, 0, f"Unexpected response from {host}:{port}.")


def query_relay_lobbies_ex(relay_host: str, relay_port: int = 27779, timeout_sec: float = 1.2) -> RelayQueryResult:
    """Asks a PsyNet server for its public Psychonauts rooms, with reachability info."""
    if not relay_host or not _is_valid_host(relay_host):
        return RelayQueryResult(False, 0, [], explain_relay_error(relay_host))
    found: dict[str, RelayLobby] = {}
    reachable = False
    t0 = time.monotonic()
    latency_ms = 0
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.settimeout(0.25)
            s.connect((relay_host, relay_port))
            s.send(f"PSYRELAY1|LIST3|{PSYNET_GAME}".encode("ascii"))
            answered_challenge = False
            deadline = time.monotonic() + timeout_sec
            while time.monotonic() < deadline:
                try:
                    data, _ = s.recvfrom(1024)
                except socket.timeout:
                    if found:
                        break
                    continue
                if latency_ms == 0:
                    latency_ms = max(1, int((time.monotonic() - t0) * 1000))
                try:
                    line = data.decode("utf-8")
                except UnicodeDecodeError:
                    continue
                parts = line.split("|")
                if not answered_challenge and len(parts) == 3 and parts[:2] == ["PSYRELAY1", "LIST_CHALLENGE"]:
                    if re.fullmatch(r"[0-9]{1,20}-[0-9]{1,20}", parts[2]):
                        s.send(f"PSYRELAY1|LIST3|{PSYNET_GAME}|{parts[2]}".encode("ascii"))
                        answered_challenge = True
                    continue
                if parts[:2] == ["PSYRELAY1", "UNSUPPORTED_GAME"]:
                    return RelayQueryResult(False, 0, [], f"{relay_host}:{relay_port} doesn't host Psychonauts rooms.")
                if len(parts) >= 2 and parts[0] == "PSYRELAY1" and parts[1] == "LIST_END":
                    reachable = True
                    break
                if len(parts) >= 13 and parts[0] == "PSYRELAY1" and parts[1] == "LOBBY":
                    reachable = True
                    try:
                        gport = int(parts[4])
                        pcount = int(parts[5])
                        pmax = int(parts[6])
                        version = int(parts[12])
                        if not (1 <= gport <= 65535 and 0 <= pcount <= 255 and 1 <= pmax <= 255):
                            continue
                        clean_rc = "".join(c for c in parts[2].strip() if 0x20 <= ord(c) < 0x7F)[:32]
                        clean_ip = "".join(c for c in parts[3].strip() if 0x20 <= ord(c) < 0x7F)[:64]
                        clean_gm = "".join(c for c in parts[7].strip() if 0x20 <= ord(c) < 0x7F)[:32]
                        clean_lv = "".join(c for c in parts[8].strip() if 0x20 <= ord(c) < 0x7F)[:16]
                        raw_hn = parts[9]
                        raw_sn = parts[11]
                        if not valid_public_name(raw_hn, 32) or not valid_public_name(raw_sn, 48):
                            continue
                        clean_hn = raw_hn.strip()
                        if not _ROOM_CODE_RE.fullmatch(clean_rc) or clean_rc.isdigit():
                            continue
                        has_pw = parts[10].strip() == "1"
                        clean_sn = raw_sn.strip()
                        sname = clean_sn if clean_sn else f"{clean_hn or 'Host'}'s Lobby"
                        found[clean_rc] = RelayLobby(
                            room_code=clean_rc,
                            host_ip=clean_ip,
                            game_port=gport,
                            player_count=pcount,
                            max_players=pmax,
                            gamemode=clean_gm,
                            host_level=clean_lv,
                            host_name=clean_hn,
                            has_password=has_pw,
                            server_name=sname,
                            version=version,
                        )
                    except ValueError:
                        pass
    except socket.gaierror:
        return RelayQueryResult(False, 0, [], f"Could not resolve hostname '{relay_host}'.")
    except OSError as exc:
        return RelayQueryResult(False, 0, [], f"Could not reach {relay_host}:{relay_port} ({exc}).")

    lobbies = sorted(found.values(), key=lambda r: (r.host_name.lower(), r.room_code))
    if reachable:
        noun = "public server" if len(lobbies) == 1 else "public servers"
        return RelayQueryResult(True, latency_ms, lobbies, f"Online ({latency_ms} ms) - {len(lobbies)} {noun}")
    return RelayQueryResult(
        False,
        0,
        [],
        f"No response from {relay_host}:{relay_port}. Check the server address or start brain_tumbler_relay.",
    )


def query_relay_lobbies(relay_host: str, relay_port: int = 27779, timeout_sec: float = 1.2) -> list[RelayLobby]:
    """Asks a PsyNet server for its public Psychonauts rooms."""
    return query_relay_lobbies_ex(relay_host, relay_port, timeout_sec).lobbies


class LanLobbyScanner:
    """Non-blocking UDP listener for BRAINTUMBLER1 LAN lobby beacons (deduplicated across multi-NIC hosts)."""

    _MAX_BEACONS_PER_POLL = 128
    _MAX_LOBBIES = 256

    def __init__(self, port: int = DISCOVERY_PORT):
        self.port = port
        self._sock: socket.socket | None = None
        self._lobbies: dict[tuple[str, int], LanLobby] = {}
        self._local_sub24 = _subnet24(detect_lan_ip())

    def start(self) -> bool:
        self.stop()
        s = None
        try:
            s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            if hasattr(socket, "SO_REUSEPORT"):
                try:
                    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEPORT, 1)
                except OSError:
                    pass
            s.setblocking(False)
            # Listen on all interfaces to receive broadcast beacons from each LAN adapter.
            s.bind(("", self.port))
            self._sock = s
            return True
        except OSError:
            if s is not None:
                s.close()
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
        self._lobbies = {
            k: v for k, v in self._lobbies.items() if (now - v.last_seen) <= timeout_sec
        }
        if self._sock is not None:
            for _ in range(self._MAX_BEACONS_PER_POLL):
                try:
                    data, addr = self._sock.recvfrom(512)
                except BlockingIOError:
                    break
                except OSError:
                    break
                self._parse(data.decode("utf-8", errors="ignore"), addr[0], now)

        return sorted(self._lobbies.values(), key=lambda x: (x.host_name.lower(), x.host_ip))

    def _parse(self, payload: str, sender_ip: str, now: float) -> None:
        parts = payload.strip().split("|")
        if len(parts) < 7 or parts[0] != "BRAINTUMBLER1":
            return
        try:
            game_port = int(parts[1])
            count = int(parts[2])
            max_p = int(parts[3])
            # Versions up to 2.0 don't send it, and use version 1.
            version = int(parts[9]) if len(parts) >= 10 else 1
        except ValueError:
            return
        if not (1 <= game_port <= 65535 and 0 <= version <= 65535 and 0 <= count <= 255 and 1 <= max_p <= 255):
            return
        clean_gm = "".join(c for c in parts[4].strip() if 0x20 <= ord(c) < 0x7F)[:32]
        clean_lv = "".join(c for c in parts[5].strip() if 0x20 <= ord(c) < 0x7F)[:16]
        clean_hn = "".join(c for c in parts[6].strip() if 0x20 <= ord(c) < 0x7F)[:32]
        key = (clean_hn.lower(), game_port)
        existing = self._lobbies.get(key)
        if existing is None and len(self._lobbies) >= self._MAX_LOBBIES:
            return
        chosen_ip = sender_ip
        if existing is not None and existing.host_ip != sender_ip:
            # Prefer the interface in our own /24 subnet; otherwise keep the existing IP while fresh
            ex_same = self._local_sub24 and (_subnet24(existing.host_ip) == self._local_sub24)
            new_same = self._local_sub24 and (_subnet24(sender_ip) == self._local_sub24)
            if ex_same and not new_same:
                chosen_ip = existing.host_ip
            elif not new_same and (now - existing.last_seen) < 3.0:
                chosen_ip = existing.host_ip
        has_pw = (parts[7].strip() == "1") if len(parts) >= 8 else False
        raw_sn = parts[8].strip() if len(parts) >= 9 else ""
        sname = "".join(c for c in raw_sn if 0x20 <= ord(c) < 0x7F)[:48]
        lobby = LanLobby(
            host_ip=chosen_ip,
            game_port=game_port,
            player_count=count,
            max_players=max_p,
            gamemode=clean_gm,
            host_level=clean_lv,
            host_name=clean_hn,
            last_seen=now,
            has_password=has_pw,
            server_name=sname,
            version=version,
        )
        self._lobbies[key] = lobby
