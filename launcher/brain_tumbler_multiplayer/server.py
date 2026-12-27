"""brain-tumbler-server: run a dedicated multiplayer server with no one at the keyboard.

The host is still the game (Psychonauts has to simulate the world), but in dedicated server mode
it isn't a player: no character, no slot in modes, nothing drawn for others. This tool starts it
with no window you need to look at (a virtual screen on Linux), restarts it if it crashes, prints
who's playing, and turns lines you type into host commands (/mode lava, /kick Bob, /playlist on)
or chat.

    brain-tumbler-server --config server.ini
    brain-tumbler-server --game-dir ~/GOG\\ Games/Psychonauts --name "Whispering Rock 24/7"

Everything here is the same host authority and security checks as a normal hosted game.
"""

from __future__ import annotations

import argparse
import configparser
import dataclasses
import json
import os
import re
import secrets
import shutil
import signal
import subprocess
import sys
import threading
import time
from pathlib import Path

try:
    import fcntl
except ImportError:  # Windows, where the server doesn't run
    fcntl = None

from .core import GAMEMODES, START_LEVELS, LauncherConfig, launch_psychonauts, resolve_game_dir
from .content_filter import valid_public_name
from .network_helpers import ROOM_CODE_PREFIXES, parse_host_port

# Same community PsyNet server the launcher uses (DEFAULT_PSYNET_DIRECTORY in __main__.py).
DEFAULT_DIRECTORY = "2.31.227.157:27779"
STATE_DIR = Path.home() / ".local" / "share" / "brain-tumbler-multiplayer" / "server"

_BOOL_TRUE = {"1", "true", "yes", "on"}
_BOOL_FALSE = {"0", "false", "no", "off"}
# Settings the server owns; server.ini can't change these through the generic rules section
# Set by [server] (or the server itself), so [rules] can't override them
_RESERVED = {"mode", "host", "dedicated_host", "dedicated_server", "server_console", "relay_only",
             "relay_host", "relay_port", "room_code"}


@dataclasses.dataclass
class ServerSettings:
    game_dir: str = ""
    name: str = "Brain Tumbler Dedicated Server"   # lobby name in the online list
    host_name: str = "Server"                  # what players see in the roster
    password: str = ""
    gamemode: str = "freeroam"
    public: bool = True
    directory: str = DEFAULT_DIRECTORY         # PsyNet server, host:port; empty = LAN / direct IP only
    room_code: str = ""                        # empty = make one and keep it across restarts
    port: int = 27777
    start_level: str = "CAMA"
    headless: str = "auto"                     # auto | yes | no
    restart: bool = True
    hosting: str = ""                          # a hosting setup exported from Brain Tumbler
    rules: dict = dataclasses.field(default_factory=dict)  # any other LauncherConfig setting
    setup: dict = dataclasses.field(default_factory=dict)  # what `hosting` has in it


def parse_bool(value: str, default: bool) -> bool:
    v = (value or "").strip().lower()
    if v in _BOOL_TRUE:
        return True
    if v in _BOOL_FALSE:
        return False
    return default


def make_room_code() -> str:
    """A room code that's hard to guess (the launcher's short codes are meant to be typed)."""
    alphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"
    while True:
        tail = "".join(secrets.choice(alphabet) for _ in range(8))
        if any(c.isdigit() for c in tail):  # the game tells our codes from words by it, and then takes them in lowercase too
            return f"{secrets.choice(ROOM_CODE_PREFIXES)}-{tail}"


def load_settings(path: Path | None, overrides: dict) -> ServerSettings:
    st = ServerSettings()
    fields = {f.name: f for f in dataclasses.fields(ServerSettings)}
    if path is not None:
        cp = configparser.ConfigParser(interpolation=None)
        with open(path, encoding="utf-8") as fh:
            cp.read_file(fh)
        sec = cp["server"] if cp.has_section("server") else {}
        for key, raw in sec.items():
            key = key.strip().lower()
            if key in fields and key not in ("rules", "setup"):
                _assign(st, key, raw)
        if cp.has_section("rules"):
            st.rules = {k.strip().lower(): v for k, v in cp["rules"].items()}
    if overrides.get("hosting"):
        use_hosting(st, Path(overrides["hosting"]).expanduser())
    elif st.hosting and path is not None:
        use_hosting(st, path.parent / Path(st.hosting).expanduser())
    for key, value in overrides.items():
        if value is not None and key in fields and key != "hosting":
            _assign(st, key, value)
    return st


def _assign(st: ServerSettings, key: str, raw) -> None:
    cur = getattr(st, key)
    if isinstance(cur, bool):
        setattr(st, key, raw if isinstance(raw, bool) else parse_bool(str(raw), cur))
    elif isinstance(cur, int):
        try:
            setattr(st, key, int(str(raw).strip()))
        except ValueError:
            raise SystemExit(f"server.ini: {key} must be a number")
    else:
        setattr(st, key, str(raw).strip())


def use_hosting(st: ServerSettings, file: Path) -> None:
    """Takes the room settings from a hosting setup. The game reads the rules itself, and checks everything
    again (src/ui/hosting_file.h)."""
    try:
        if file.stat().st_size > 64 * 1024:
            raise ValueError
        setup = json.loads(file.read_text(encoding="utf-8-sig"))
        if not isinstance(setup, dict) or setup.get("format") != "brain-tumbler-hosting":
            raise ValueError
    except OSError as exc:
        raise SystemExit(f"Couldn't open the hosting setup: {exc}")
    except (ValueError, RecursionError):
        raise SystemExit(f"'{file}' isn't a hosting setup.")
    if setup.get("version") != 1 or setup["version"] is True:
        raise SystemExit(f"'{file}' is from another version of Brain Tumbler.")
    st.setup = setup

    def text(key: str, valid=lambda value: True) -> str:
        value = setup.get(key)
        if value is None:
            return ""
        if isinstance(value, str) and key != "password":  # spaces around a password are part of it
            value = value.strip()
        if not isinstance(value, str) or not valid(value):
            print(f"brain-tumbler-server: the hosting setup's {key} can't be used, so it's left out", file=sys.stderr)
            return ""
        return value

    def short(limit: int, banned: str = ""):
        return lambda v: len(v.encode("utf-8", "replace")) <= limit and v.isprintable() and not any(c in v for c in banned)

    st.name = text("room_name", short(48, "=#;[]")) or st.name
    st.password = text("password", short(64)) or st.password
    st.gamemode = text("game_mode", lambda v: v in dict(GAMEMODES) or re.fullmatch(r"mod_[a-z0-9_-]{0,44}", v)) or st.gamemode
    st.start_level = text("start_level", lambda v: v in dict(START_LEVELS)) or st.start_level
    st.room_code = text("room_code", lambda v: not v or re.fullmatch(r"[A-Za-z0-9_-]{4,32}", v)) or st.room_code
    port = setup.get("port")
    if type(port) is int and 1024 <= port <= 65535:
        st.port = port
    who = text("who_can_join", lambda v: v in ("anyone", "friends", "network"))
    if who == "network":
        st.directory = ""
    elif who:
        st.public = who != "friends"


def write_hosting(st: ServerSettings, folder: Path) -> Path:
    """The setup the game gets: the file's rules, with the room as this server runs it. The password goes
    to the game on its own, so it isn't written here."""
    setup = {k: v for k, v in st.setup.items() if k != "password"}
    setup.update(room_name=st.name, game_mode=st.gamemode, start_level=st.start_level, room_code=st.room_code,
                 port=st.port, who_can_join=("anyone" if st.public else "friends") if st.directory else "network")
    folder.mkdir(parents=True, exist_ok=True)
    file = folder / "hosting.json"
    file.write_text(json.dumps(setup, indent=2) + "\n", encoding="utf-8")
    return file


def apply_rules(cfg: LauncherConfig, rules: dict) -> list[str]:
    """Copies [rules] into the game config, by LauncherConfig's own field types. Returns unknown keys."""
    unknown: list[str] = []
    types = {f.name: f.type for f in dataclasses.fields(LauncherConfig)}
    for key, raw in rules.items():
        if key not in types or key in _RESERVED:
            unknown.append(key)
            continue
        cur = getattr(cfg, key)
        if isinstance(cur, bool):
            setattr(cfg, key, parse_bool(raw, cur))
        elif isinstance(cur, int):
            try:
                setattr(cfg, key, int(raw))
            except ValueError:
                unknown.append(key)
        else:
            setattr(cfg, key, str(raw))
    return unknown


def build_config(st: ServerSettings, console_dir: Path) -> LauncherConfig:
    if not valid_public_name(st.name, 48) or not valid_public_name(st.host_name, 32):
        raise SystemExit("The server name or host name has characters that can't be shown.")
    cfg = LauncherConfig()
    apply_rules(cfg, st.rules)
    cfg.mode = "host"
    cfg.name = st.host_name or "Server"
    cfg.server_name = st.name
    cfg.lobby_password = st.password
    cfg.gamemode = st.gamemode or "freeroam"
    cfg.public_listing = st.public
    cfg.port = st.port if 1 <= st.port <= 65535 else 27777
    cfg.start_level = st.start_level or "CAMA"
    cfg.skip_intro = True
    cfg.dedicated_host = True
    cfg.dedicated_server = True
    cfg.server_console = str(console_dir)
    if st.directory:
        parsed = parse_host_port(st.directory, 27779)
        if not parsed:
            raise SystemExit(f"server.ini: directory '{st.directory}' isn't a host:port")
        cfg.relay_host, cfg.relay_port = parsed
        cfg.room_code = clean_room_code(st.room_code)
    else:
        # LAN / direct IP: no relay, whatever else is in the file
        cfg.relay_host, cfg.relay_port, cfg.room_code = "", 27779, ""
    return cfg


def clean_room_code(code: str) -> str:
    """The same cleanup write_ini() does, so the printed invite matches what the game uses."""
    return "".join(ch for ch in (code or "") if ch.isalnum() or ch in "-_")[:32]


def persistent_room_code(state_dir: Path, wanted: str) -> str:
    if wanted:
        code = clean_room_code(wanted)
        if code != wanted:
            raise SystemExit(f"Room code '{wanted}' can only use letters, digits, - and _ (32 at most).")
        return code
    path = state_dir / "room_code"
    try:
        code = path.read_text(encoding="utf-8").strip()
        if code:
            return code
    except OSError:
        pass
    code = make_room_code()
    state_dir.mkdir(parents=True, exist_ok=True)
    path.write_text(code + "\n", encoding="utf-8")
    return code


def wants_headless(setting: str, env: dict | None = None) -> bool:
    env = os.environ if env is None else env
    s = (setting or "auto").strip().lower()
    if s in _BOOL_TRUE:
        return True
    if s in _BOOL_FALSE:
        return False
    return sys.platform.startswith("linux") and not (env.get("DISPLAY") or env.get("WAYLAND_DISPLAY"))


class VirtualScreen:
    """An Xvfb display, so the game has a screen on a machine without one."""

    def __init__(self) -> None:
        self.proc: subprocess.Popen | None = None
        self.display = ""

    def start(self) -> str:
        xvfb = shutil.which("Xvfb")
        if not xvfb:
            raise SystemExit("Headless mode needs Xvfb (Debian/Ubuntu: apt install xvfb).")
        for n in range(90, 140):
            if Path(f"/tmp/.X11-unix/X{n}").exists() or Path(f"/tmp/.X{n}-lock").exists():
                continue
            proc = subprocess.Popen(
                [xvfb, f":{n}", "-screen", "0", "800x600x24", "-nolisten", "tcp", "-noreset"],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            for _ in range(50):
                if Path(f"/tmp/.X11-unix/X{n}").exists():
                    self.proc, self.display = proc, f":{n}"
                    return self.display
                if proc.poll() is not None:
                    break
                time.sleep(0.1)
            if proc.poll() is None:
                proc.terminate()
        raise SystemExit("Couldn't start a virtual screen (Xvfb).")

    def stop(self) -> None:
        if self.proc and self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(5)
            except subprocess.TimeoutExpired:
                self.proc.kill()
        self.proc = None


class Console:
    """Turns typed lines into spool files the game picks up (src/core/server_console.h)."""

    def __init__(self, folder: Path) -> None:
        self.folder = folder
        self._seq = 0
        self._lock = threading.Lock()
        self._locked_ns = 0  # when this server took the lock. File names start with the time they were sent.
        self._held = None  # server.pid, kept open and locked while this server runs

    def prepare(self) -> None:
        self.folder.mkdir(parents=True, exist_ok=True)
        os.chmod(self.folder, 0o700)
        # Clear what an earlier run left. Lines sent since this server took the lock are for it.
        for old in self.folder.glob("*.cmd"):
            sent = old.name.partition("-")[0]
            if self._held is None or not sent.isdecimal() or int(sent) < self._locked_ns:
                old.unlink(missing_ok=True)
        (self.folder / "status.json").unlink(missing_ok=True)

    def send(self, line: str) -> bool:
        text = "".join(ch for ch in line if ch == " " or (ord(ch) >= 0x20 and ord(ch) != 0x7F)).strip()[:256]
        if not text:
            return False
        with self._lock:
            self._seq += 1
            name = f"{time.time_ns():020d}-{self._seq:06d}"
        tmp = self.folder / f"{name}.tmp"
        tmp.write_text(text + "\n", encoding="utf-8")
        tmp.replace(self.folder / f"{name}.cmd")
        return True

    def mark_running(self, pid: int) -> bool:
        if not fcntl and self.is_live():
            return False
        self.folder.mkdir(mode=0o700, parents=True, exist_ok=True)
        handle = open(self.folder / "server.pid", "a+", encoding="utf-8")
        locked_ns = time.time_ns()  # before the lock, so no accepted line looks older
        try:
            if fcntl:
                fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
            handle.seek(0)
            handle.truncate()
            handle.write(f"{pid}\n")
            handle.flush()
        except BlockingIOError:
            handle.close()
            return False
        except BaseException:
            handle.close()
            raise
        self._locked_ns = locked_ns
        self._held = handle
        return True

    def mark_stopped(self) -> None:
        if self._held:
            try:
                (self.folder / "status.json").unlink(missing_ok=True)
                if not fcntl:
                    self._held.seek(0)
                    self._held.truncate()
            finally:
                # Keep the inode so competing launches always lock the same file.
                self._held.close()
                self._held = None

    def is_live(self) -> bool:
        """True only while a brain-tumbler-server process for this folder is running."""
        if fcntl:
            # The system drops the lock when the server ends, even after a crash, so this can't
            # mistake another program that was given the same process id for the server.
            try:
                with open(self.folder / "server.pid", encoding="utf-8") as f:
                    fcntl.flock(f, fcntl.LOCK_SH | fcntl.LOCK_NB)
            except BlockingIOError:
                return True
            except OSError:
                pass
            return False
        try:
            pid = int((self.folder / "server.pid").read_text(encoding="utf-8").strip())
            if pid <= 0:
                return False
            if os.name == "nt":
                return pid == os.getpid()
            os.kill(pid, 0)
        except (OSError, ValueError):
            return False
        return True

    def read_status(self) -> dict | None:
        try:
            data = json.loads((self.folder / "status.json").read_text(encoding="utf-8"))
        except (OSError, ValueError):
            return None
        return data if isinstance(data, dict) else None


def describe_status(st: dict) -> str:
    names = [str(n) for n in st.get("names", []) if isinstance(n, str)][:16]
    who = ", ".join(names) if names else "nobody yet"
    return f"{st.get('players', 0)}/{st.get('max_players', 15)} players ({who}), mode {st.get('mode') or '?'}"


GAME_LOG = Path.home() / ".local" / "share" / "brain-tumbler-multiplayer" / "game-host.log"


def follow_log(path: Path, stop: threading.Event) -> None:
    """Echoes the game's own notices (joins, leaves, command results) to the server's output."""
    pos = 0
    while not stop.is_set():
        try:
            size = path.stat().st_size
            if size < pos:
                pos = 0
            if size > pos:
                with open(path, encoding="utf-8", errors="replace") as fh:
                    fh.seek(pos)
                    chunk = fh.read(64 * 1024)
                    pos = fh.tell()
                for line in chunk.splitlines():
                    if line.startswith(("[multiplayer]", "[server]")):
                        print(line[:300], flush=True)
        except OSError:
            pass
        stop.wait(1.0)


class Supervisor:
    def __init__(self, st: ServerSettings, game_dir: Path, cfg: LauncherConfig, console: Console, headless: bool):
        self.st = st
        self.game_dir = game_dir
        self.cfg = cfg
        self.console = console
        self.headless = headless
        self.screen = VirtualScreen()
        self.proc: subprocess.Popen | None = None
        self.stopping = threading.Event()

    def _launch(self) -> subprocess.Popen:
        if self.headless:
            os.environ.pop("WAYLAND_DISPLAY", None)
            os.environ["DISPLAY"] = self.screen.display or self.screen.start()
        return launch_psychonauts(self.game_dir, self.cfg, headless=self.headless)

    def stop(self, *_args) -> None:
        self.stopping.set()
        if self.proc and self.proc.poll() is None:
            self.proc.terminate()

    def run(self) -> int:
        try:
            return self._run()
        finally:
            # Every way out, early failures included, takes the game and Xvfb down
            if self.proc and self.proc.poll() is None:
                self.proc.terminate()
                try:
                    self.proc.wait(15)
                except subprocess.TimeoutExpired:
                    self.proc.kill()
            self.screen.stop()

    def _run(self) -> int:
        backoff = 5
        last_status = ""
        while not self.stopping.is_set():
            started = time.monotonic()
            try:
                self.proc = self._launch()
            except (FileNotFoundError, ValueError) as exc:
                print(f"[server] Can't start the game: {exc}", flush=True)
                return 1
            print(f"[server] Game started (pid {self.proc.pid}).", flush=True)
            log_stop = threading.Event()
            threading.Thread(target=follow_log, args=(GAME_LOG, log_stop), daemon=True).start()
            while self.proc.poll() is None and not self.stopping.is_set():
                time.sleep(1)
                st = self.console.read_status()
                if st:
                    line = describe_status(st)
                    if line != last_status:
                        print(f"[server] {line}", flush=True)
                        last_status = line
            log_stop.set()
            if self.stopping.is_set():
                break
            code = self.proc.returncode
            if not self.st.restart:
                print(f"[server] Game exited with code {code}.", flush=True)
                return 0 if code == 0 else 1
            if time.monotonic() - started > 600:
                backoff = 5
            print(f"[server] Game exited with code {code}; restarting in {backoff}s.", flush=True)
            if self.stopping.wait(backoff):
                break
            backoff = min(backoff * 2, 120)
        print("[server] Stopped.", flush=True)
        return 0


def _read_console(console: Console, sup: Supervisor) -> None:
    for line in sys.stdin:
        cmd = line.strip()
        if cmd in ("/quit", "/stop", "/shutdown"):
            sup.stop()
            return
        if cmd in ("/status", "/players"):
            st = console.read_status()
            print(f"[server] {describe_status(st) if st else 'no status yet'}", flush=True)
            if cmd == "/status":
                continue
        console.send(cmd)


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(
        prog="brain-tumbler-server",
        description="Run a dedicated Brain Tumbler server: the host runs the world but isn't a player.",
    )
    p.add_argument("--config", type=Path, help="server.ini (see docs/dedicated-server.md)")
    p.add_argument("--hosting", metavar="FILE", help="Use a hosting setup exported from Brain Tumbler")
    p.add_argument("--game-dir", help="Psychonauts folder (native Linux build)")
    p.add_argument("--name", help="Lobby name in the online list")
    p.add_argument("--password", help="Lobby password")
    p.add_argument("--gamemode", help="Starting mode, e.g. coop, freeroam, hide_and_seek")
    p.add_argument("--directory", help="PsyNet server host:port, or '' for LAN / direct IP only")
    p.add_argument("--room-code", dest="room_code", help="Fixed room code (default: one made and kept)")
    p.add_argument("--port", type=int, help="Game UDP port (default 27777)")
    p.add_argument("--headless", choices=("auto", "yes", "no"), help="Use a virtual screen (default auto)")
    p.add_argument("--no-restart", dest="restart", action="store_false", default=None, help="Don't restart after a crash")
    p.add_argument("--print-config", action="store_true", help="Show the game settings and exit")
    p.add_argument("--send", metavar="LINE", help="Send a command or chat line to the running server and exit")
    p.add_argument("--status", action="store_true", help="Show the running server's players and exit")
    a = p.parse_args(argv)

    if a.send is not None or a.status:
        console = Console(STATE_DIR / "console")
        if not console.is_live():
            print("No server is running for this user.", file=sys.stderr)
            return 1
        if a.send is not None and not console.send(a.send):
            return 1
        st = console.read_status()
        if a.status:
            print(describe_status(st) if st else "No status yet.")
            if st and isinstance(st.get("invite"), str) and st["invite"]:
                print(f"Invite that also checks it's this server, until it restarts: {st['invite']}")
        return 0

    if not sys.platform.startswith("linux") and not a.print_config:
        print("brain-tumbler-server runs on Linux. On Windows or macOS, start the multiplayer "
              "starter with --server (docs/dedicated-server.md).", file=sys.stderr)
        return 2

    st = load_settings(a.config, {k: getattr(a, k) for k in
                                  ("hosting", "game_dir", "name", "password", "gamemode", "directory",
                                   "room_code", "port", "headless", "restart")})
    console = Console(STATE_DIR / "console")
    unknown = [k for k in st.rules if k not in {f.name for f in dataclasses.fields(LauncherConfig)} or k in _RESERVED]
    for key in unknown:
        print(f"[server] Ignoring unknown rule '{key}' in [rules].", file=sys.stderr)

    if a.print_config:
        if st.directory:
            st.room_code = persistent_room_code(STATE_DIR, st.room_code)
        cfg = build_config(st, console.folder)
        shown = dataclasses.asdict(cfg)
        shown["lobby_password"] = "(set)" if cfg.lobby_password else ""
        print(json.dumps(shown, indent=2, sort_keys=True))
        return 0

    if not console.mark_running(os.getpid()):
        print("[server] Another brain-tumbler-server is already running for this user. "
              "Stop it first, or use --send / --status to talk to it.", file=sys.stderr)
        return 1
    try:
        if st.directory:
            st.room_code = persistent_room_code(STATE_DIR, st.room_code)
        cfg = build_config(st, console.folder)
        game_dir = resolve_game_dir(st.game_dir or None)
        console.prepare()
        if st.setup:
            os.environ["BRAIN_TUMBLER_HOST_FILE"] = str(write_hosting(st, STATE_DIR))
        return run_server(st, game_dir, cfg, console)
    finally:
        console.mark_stopped()


def run_server(st: ServerSettings, game_dir: Path, cfg: LauncherConfig, console: Console) -> int:
    headless = wants_headless(st.headless)
    sup = Supervisor(st, game_dir, cfg, console, headless)
    signal.signal(signal.SIGTERM, sup.stop)
    signal.signal(signal.SIGINT, sup.stop)

    if cfg.relay_host:
        # The game makes a new key each time it starts, so an invite with its fingerprint would stop
        # working after a restart. --status shows that one.
        print(f"[server] Invite: {cfg.room_code}@{cfg.relay_host}:{cfg.relay_port}  "
              f"(braintumbler://{cfg.relay_host}:{cfg.relay_port}/{cfg.room_code})", flush=True)
    else:
        print(f"[server] LAN / direct IP on UDP {cfg.port}.", flush=True)
    print("[server] Type /commands like /mode lava or /kick Bob, plain text to chat, "
          "/status for players, /quit to stop. From another terminal: brain-tumbler-server --send '/mode lava'.",
          flush=True)
    if sys.stdin and sys.stdin.isatty() or os.environ.get("BRAIN_TUMBLER_SERVER_STDIN") == "1":
        threading.Thread(target=_read_console, args=(console, sup), daemon=True).start()
    return sup.run()


if __name__ == "__main__":
    raise SystemExit(main())
