"""What multiplayer does when it's opened. There's no launcher window.

It starts the game on its own multiplayer menu (docs/in-game-menu.md). Multiplayer settings live in
the game; docs/launcher-to-game.md lists where the old launcher's options went. Brain Tumbler's own
updates include multiplayer, so nothing here looks for one.
"""
from __future__ import annotations

import dataclasses
import os
import threading
import time
import urllib.request
from pathlib import Path

from . import recomp
from .core import (
    LauncherConfig,
    find_game_copies,
    game_copy,
    launch_psychonauts,
    launch_recomp,
    load_launcher_prefs,
    brain_tumbler_game_dir,
    save_launcher_prefs,
)
from .launcher_sync import load_brain_tumbler_settings
from .network_helpers import parse_host_port

DEFAULT_PSYNET_DIRECTORY = "2.31.227.157:27779"


def settings_dir() -> Path:
    """The folder the game keeps in-game-menu.ini in (src/core/menu_settings.h)."""
    xdg = os.environ.get("XDG_CONFIG_HOME", "")
    return Path(xdg) / "brain-tumbler-multiplayer" if xdg else Path.home() / ".config" / "brain-tumbler-multiplayer"


def discover_directory() -> str:
    spec = os.environ.get("BRAIN_TUMBLER_DIRECTORY", "").strip()
    if not spec:
        try:
            url = "https://raw.githubusercontent.com/coreydwillis/brain-tumbler/main/deploy/psynet.txt"
            with urllib.request.urlopen(url, timeout=5) as response:
                spec = response.read(265).decode("ascii").strip()
        except (OSError, UnicodeError, ValueError):
            spec = ""
    for line in spec.splitlines():
        line = line.strip()
        if line and not line.startswith("#") and len(line) <= 260 and parse_host_port(line, 27779):
            return line
    return DEFAULT_PSYNET_DIRECTORY


def menu_config(prefs: dict, directory: str) -> LauncherConfig:
    """The launcher's saved settings, starting the game on its menu. The game's own saved choices
    win over these once the player has used the menu."""
    cfg = LauncherConfig(mode="menu")
    for field in dataclasses.fields(LauncherConfig):
        if field.name == "mode" or field.name not in prefs:
            continue
        value = prefs[field.name]
        default = getattr(cfg, field.name)
        try:
            if isinstance(default, bool):
                value = bool(value)
            elif isinstance(default, int):
                value = int(value)
            else:
                value = str(value)
        except (TypeError, ValueError):
            continue
        setattr(cfg, field.name, value)
    # Keep My IP Private is on unless the player turned it off, as in the old launcher
    cfg.relay_only = bool(prefs.get("relay_only", True))
    # The old launcher's own server and LAN choice aren't used: a forgotten one hides everyone's games.
    # The game menu has both, and its saved choices win.
    cfg.play_online = True
    cfg.name = str(prefs.get("player_name") or cfg.name)
    cfg.room_code = ""
    cfg.lobby_password = ""
    cfg.dedicated_host = False
    cfg.dedicated_server = False
    parsed = parse_host_port(directory, 27779) or parse_host_port(DEFAULT_PSYNET_DIRECTORY, 27779)
    cfg.relay_host, cfg.relay_port = parsed
    return cfg


def is_menu_link(link: str | None) -> bool:
    """braintumbler://menu just opens the multiplayer menu. Brain Tumbler uses it from its Flatpak,
    which can open links but can't start other apps."""
    return (link or "").strip().rstrip("/").lower() == "braintumbler://menu"


def known_game_dir(game_dir_arg: str | None) -> Path | None:
    """The game folder to start from without asking: the one given, the one chosen before, the one
    in Brain Tumbler, or the only copy on this computer. None when the player has to choose,
    because there's no copy multiplayer can start or there are several."""
    for folder in (game_dir_arg, load_launcher_prefs().get("game_dir"), brain_tumbler_game_dir()):
        if not folder:
            continue
        path = Path(str(folder)).expanduser()
        for place in (path, path / "game"):
            copy = game_copy(place)
            if copy and copy.playable:
                return place
    playable = [copy for copy in find_game_copies() if copy.playable]
    return playable[0].path if len(playable) == 1 else None


def remember_game_dir(path: Path) -> None:
    """Saves the folder the player chose, so they're asked only once."""
    prefs = load_launcher_prefs()
    prefs["game_dir"] = str(path)
    save_launcher_prefs(prefs)


def give_to_running_game(invite: str, timeout: float = 4.0) -> bool:
    """Gives an invite to the game when it's already running, instead of starting a second copy.
    The game takes the file and deletes it (src/core/menu_settings.h), so if it's still there after
    `timeout`, no game is running. A Flatpak can't see the game's process to check another way."""
    path = settings_dir() / "join-request.txt"
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        temp = path.with_suffix(".tmp")
        temp.write_text(invite.strip() + "\n", encoding="utf-8")
        temp.replace(path)
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if not path.exists():
                return True
            time.sleep(0.1)
        path.unlink()
    except FileNotFoundError:
        return True  # taken at the last moment
    except OSError:
        pass
    return False


def wait_for_discord_invite(timeout: float = 15.0) -> str | None:
    """The invite Discord hands over when a friend pressed Join and Discord started multiplayer."""
    from . import discord_join

    got: list[str] = []
    done = threading.Event()

    def on_invite(invite: str) -> None:
        got.append(invite)
        done.set()

    listener = discord_join.start_listener(on_invite)
    if listener is None:
        return None
    done.wait(timeout)
    listener.stop()
    return got[0] if got else None


def recomp_game_dir() -> Path | None:
    """The Windows copy to start in Recomp, when that's what Brain Tumbler is set to use."""
    settings = load_brain_tumbler_settings()
    return recomp.multiplayer_game_dir(settings.engine_mode, settings.recomp_source)


def start_game(game_dir: Path, join: str | None = None, in_recomp: bool = False) -> str | None:
    """Starts the game on its menu and waits for it, because a Flatpak sandbox ends with this
    process. `join` is a braintumbler:// link or invite the game joins once its menu loads.
    Returns why it couldn't start, or None once the game has run."""
    try:
        cfg = menu_config(load_launcher_prefs(), discover_directory())
        cfg.join = (join or "").strip()
        proc = (launch_recomp if in_recomp else launch_psychonauts)(game_dir, cfg)
    except Exception as exc:  # noqa: BLE001
        return str(exc)
    proc.wait()
    return None
