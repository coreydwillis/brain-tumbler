"""Discord "Join" and "Invite to Join" for multiplayer, like sm64coopdx.

The game itself tells Discord which room it is in (src/net/discord_presence.cpp). When a friend
presses Join on that activity, or on an invite in a Discord chat, Discord starts this launcher
(through the discord-<app id> link this module registers) and hands it the room's invite over
Discord's local IPC socket. The invite goes through the launcher's normal invite parser, so a
Discord join can do nothing a pasted braintumbler:// link couldn't.

No Discord SDK is shipped or loaded; this is Discord's documented local RPC socket.
"""

from __future__ import annotations

import json
import os
import shutil
import socket
import struct
import subprocess
import sys
import threading
from pathlib import Path
from typing import Callable

from .network_helpers import parse_online_invite

# The Discord application that shows as "Playing Brain Tumbler". Its ID is public, not a secret.
# Empty keeps Discord joins off. Keep in step with src/net/discord_presence.h and the Windows and
# macOS launchers (tests/test_launcher_security.py checks that they match).
DISCORD_APP_ID = "1584431679290875946"

OP_HANDSHAKE = 0
OP_FRAME = 1
OP_CLOSE = 2
OP_PING = 3
OP_PONG = 4

MAX_FRAME_BYTES = 64 * 1024
RECONNECT_SECONDS = 35  # Discord allows 2 connections a minute per app


def is_valid_app_id(app_id: str) -> bool:
    return bool(app_id) and app_id.isascii() and app_id.isdigit() and 17 <= len(app_id) <= 20


def is_discord_launch_arg(arg: str) -> bool:
    """True for what Discord passes when it starts us: our flag or a discord-<id>:// link."""
    a = (arg or "").strip().lower()
    return a == "--discord-join" or (a.startswith("discord-") and "://" in a)


def encode_frame(op: int, payload: dict | str) -> bytes:
    body = payload if isinstance(payload, str) else json.dumps(payload, separators=(",", ":"))
    data = body.encode("utf-8")
    return struct.pack("<II", op, len(data)) + data


def decode_frames(buf: bytearray) -> list[tuple[int, str]]:
    """Pops every whole frame off buf. Raises ValueError for a frame that can't be real."""
    out: list[tuple[int, str]] = []
    while len(buf) >= 8:
        op, n = struct.unpack_from("<II", buf, 0)
        if n > MAX_FRAME_BYTES or op > OP_PONG:
            raise ValueError("bad Discord frame")
        if len(buf) < 8 + n:
            break
        out.append((op, bytes(buf[8 : 8 + n]).decode("utf-8", "replace")))
        del buf[: 8 + n]
    return out


def join_secret_from_event(payload: str) -> str | None:
    """Returns the invite from an ACTIVITY_JOIN dispatch, only if it is a valid PsyNet invite."""
    try:
        msg = json.loads(payload)
    except (ValueError, TypeError):
        return None
    if not isinstance(msg, dict) or msg.get("cmd") != "DISPATCH" or msg.get("evt") != "ACTIVITY_JOIN":
        return None
    data = msg.get("data")
    secret = data.get("secret") if isinstance(data, dict) else None
    if not isinstance(secret, str) or not parse_online_invite(secret):
        return None
    return secret.strip()


def ipc_candidate_paths() -> list[str]:
    if sys.platform == "win32":
        return [rf"\\.\pipe\discord-ipc-{i}" for i in range(10)]
    bases: list[str] = []
    for var in ("XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP"):
        v = os.environ.get(var, "").rstrip("/")
        if v and v not in bases:
            bases.append(v)
    if "/tmp" not in bases:
        bases.append("/tmp")
    out: list[str] = []
    for sub in ("", "app/com.discordapp.Discord/", "snap.discord/", "app/dev.vencord.Vesktop/"):
        for b in bases:
            out.extend(f"{b}/{sub}discord-ipc-{i}" for i in range(10))
    return out


class _Conn:
    """One Discord IPC connection (Unix socket, or a named pipe on Windows)."""

    def __init__(self) -> None:
        self.sock: socket.socket | None = None
        self.pipe = None
        self.buf = bytearray()

    def open(self) -> bool:
        for path in ipc_candidate_paths():
            if sys.platform == "win32":
                try:
                    self.pipe = open(path, "r+b", buffering=0)  # noqa: SIM115
                    return True
                except OSError:
                    continue
            if not os.path.exists(path):
                continue
            s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            s.settimeout(2.0)
            try:
                s.connect(path)
            except OSError:
                s.close()
                continue
            self.sock = s
            return True
        return False

    def close(self) -> None:
        for h in (self.sock, self.pipe):
            try:
                if h is not None:
                    h.close()
            except OSError:
                pass
        self.sock = None
        self.pipe = None
        self.buf.clear()

    def send(self, op: int, payload: dict | str) -> None:
        data = encode_frame(op, payload)
        if self.sock is not None:
            self.sock.sendall(data)
        elif self.pipe is not None:
            self.pipe.write(data)
        else:
            raise OSError("not connected")

    def _read_exact(self, n: int) -> bytes:
        """Unbuffered pipe reads can return fewer bytes than asked for, so read until n arrive."""
        data = bytearray()
        while len(data) < n:
            part = self.pipe.read(n - len(data))
            if not part:
                raise OSError("Discord closed the connection")
            data.extend(part)
        return bytes(data)

    def recv(self, timeout: float) -> list[tuple[int, str]]:
        if self.sock is not None:
            self.sock.settimeout(timeout)
            try:
                chunk = self.sock.recv(4096)
            except socket.timeout:
                return []
            if not chunk:
                raise OSError("Discord closed the connection")
        elif self.pipe is not None:
            # Named pipe reads block; Discord sends READY and events promptly, and this runs on
            # its own daemon thread, so a blocking read is fine here.
            header = self._read_exact(8)
            _op, n = struct.unpack("<II", header)
            if n > MAX_FRAME_BYTES:
                raise OSError("bad Discord frame")
            chunk = header + (self._read_exact(n) if n else b"")
        else:
            raise OSError("not connected")
        self.buf.extend(chunk)
        return decode_frames(self.buf)


class DiscordJoinListener(threading.Thread):
    """Waits for Discord to hand over a room invite and calls on_invite(invite) with it.

    on_invite runs on this background thread; GUI code should hop to its main loop.
    """

    def __init__(self, app_id: str, on_invite: Callable[[str], None]) -> None:
        super().__init__(name="discord-join", daemon=True)
        self.app_id = app_id
        self.on_invite = on_invite
        self._stop_event = threading.Event()
        self._conn = _Conn()

    def stop(self) -> None:
        self._stop_event.set()
        self._conn.close()

    def run(self) -> None:
        if not is_valid_app_id(self.app_id):
            return
        while not self._stop_event.is_set():
            try:
                self._session()
            except (OSError, ValueError):
                pass
            self._conn.close()
            self._stop_event.wait(RECONNECT_SECONDS)

    def _session(self) -> None:
        c = self._conn
        if not c.open():
            return
        c.send(OP_HANDSHAKE, {"v": 1, "client_id": self.app_id})
        subscribed = False
        nonce = 0
        while not self._stop_event.is_set():
            for op, payload in c.recv(1.0):
                if op == OP_PING:
                    c.send(OP_PONG, payload)
                elif op == OP_CLOSE:
                    return
                elif op == OP_FRAME:
                    if not subscribed and '"READY"' in payload:
                        nonce += 1
                        c.send(OP_FRAME, {"cmd": "SUBSCRIBE", "evt": "ACTIVITY_JOIN", "nonce": str(nonce)})
                        subscribed = True
                        continue
                    invite = join_secret_from_event(payload)
                    if invite:
                        self.on_invite(invite)


def start_listener(on_invite: Callable[[str], None], app_id: str = DISCORD_APP_ID) -> DiscordJoinListener | None:
    if not is_valid_app_id(app_id):
        return None
    listener = DiscordJoinListener(app_id, on_invite)
    listener.start()
    return listener


def _launcher_command() -> list[str]:
    """How Discord should start this launcher when a friend presses Join."""
    exe = shutil.which("brain-tumbler-multiplayer")
    if exe:
        return [exe]
    if getattr(sys, "frozen", False):
        return [sys.executable]
    return [sys.executable, "-m", "brain_tumbler_multiplayer"]


def _desktop_exec(args: list[str]) -> str:
    def quote(a: str) -> str:
        if a and all(ch.isalnum() or ch in "/._-+=:," for ch in a):
            return a
        return '"' + a.replace("\\", "\\\\").replace('"', '\\"').replace("`", "\\`").replace("$", "\\$") + '"'

    return " ".join(quote(a) for a in args)


def register_launch_handler(app_id: str = DISCORD_APP_ID, home: Path | None = None) -> Path | None:
    """Registers the discord-<app id>:// link Discord opens to start the game (Linux, outside Flatpak).

    Inside Flatpak the app's own .desktop file declares the link instead, because the sandbox can't
    write the host's application list.
    """
    if not is_valid_app_id(app_id) or not sys.platform.startswith("linux") or os.environ.get("FLATPAK_ID"):
        return None
    base = home or Path.home()
    apps = base / ".local" / "share" / "applications"
    name = f"discord-{app_id}.desktop"
    path = apps / name
    content = (
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=Brain Tumbler (Discord join)\n"
        f"Exec={_desktop_exec(_launcher_command() + ['--discord-join'])} %u\n"
        "NoDisplay=true\n"
        "Terminal=false\n"
        f"MimeType=x-scheme-handler/discord-{app_id};\n"
        "Categories=Game;\n"
    )
    try:
        apps.mkdir(parents=True, exist_ok=True)
        if not path.is_file() or path.read_text(encoding="utf-8") != content:
            tmp = path.with_suffix(".tmp")
            tmp.write_text(content, encoding="utf-8")
            tmp.replace(path)
        if home is None and shutil.which("xdg-mime"):
            subprocess.run(
                ["xdg-mime", "default", name, f"x-scheme-handler/discord-{app_id}"],
                check=False,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                timeout=5,
            )
    except (OSError, subprocess.SubprocessError):
        return None
    return path
