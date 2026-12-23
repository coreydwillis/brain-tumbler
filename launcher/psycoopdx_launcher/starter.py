"""What PsyCoopDX does when it's opened. There's no launcher window.

It installs a verified update if the player wants it, then starts the game on its own multiplayer
menu (docs/in-game-menu.md). Multiplayer settings live in the game; docs/launcher-to-game.md lists
where the old launcher's options went.
"""
from __future__ import annotations

import dataclasses
import os
import threading
import time
import urllib.request
from pathlib import Path

from . import TAG_VERSION
from .core import (
    LauncherConfig,
    find_game_copies,
    game_copy,
    is_flatpak,
    launch_psychonauts,
    load_launcher_prefs,
    psychonauts_launcher_game_dir,
    save_launcher_prefs,
)
from .network_helpers import parse_host_port
from .updater import (
    check_for_update,
    download_and_install_flatpak_update,
    has_flatpak_host_spawn,
    parse_semver_tuple,
    relaunch_after_update,
)

DEFAULT_PSYNET_DIRECTORY = "2.31.227.157:27779"


def settings_dir() -> Path:
    """The folder the game keeps in-game-menu.ini in (src/core/menu_settings.h)."""
    xdg = os.environ.get("XDG_CONFIG_HOME", "")
    return Path(xdg) / "psycoopdx" if xdg else Path.home() / ".config" / "psycoopdx"


def read_ini(path: Path) -> dict[str, str]:
    out: dict[str, str] = {}
    try:
        for raw in path.read_text(encoding="utf-8", errors="replace").splitlines():
            line = raw.strip()
            if not line or line.startswith("#") or "=" not in line:
                continue
            key, val = line.split("=", 1)
            out[key.strip()] = val.strip()
    except OSError:
        pass
    return out


def _clean(text: str) -> str:
    return "".join(ch for ch in (text or "") if ch >= " " and ch not in "=#")[:120].strip()


def write_status(current: str, latest: str, state: str, message: str = "") -> None:
    """The game shows what happened with updates from this file."""
    try:
        folder = settings_dir()
        folder.mkdir(parents=True, exist_ok=True)
        (folder / "update-status.ini").write_text(
            "# Written by PsyCoopDX when it starts the game\n"
            f"current = {_clean(current)}\nlatest = {_clean(latest)}\n"
            f"state = {_clean(state)}\nmessage = {_clean(message)}\n",
            encoding="utf-8",
        )
    except OSError:
        pass


def is_part_of_brain_tumbler() -> bool:
    """Whether this copy was installed with Brain Tumbler, in the folder beside it."""
    return (Path(__file__).resolve().parents[2] / "psychonauts-launcher" / "psychonauts_launcher").is_dir()


def forget_update_status() -> None:
    """The in-game menu would otherwise offer an update that an older, separate PsyCoopDX found."""
    try:
        (settings_dir() / "update-status.ini").unlink(missing_ok=True)
    except OSError:
        pass


def update_if_wanted() -> bool:
    """Checks for an update, and installs it only when the player asked for that version in the
    game. True when a new copy has been started, so this one should exit."""
    current = TAG_VERSION
    before = read_ini(settings_dir() / "update-status.ini")
    previous = before.get("current", "")
    just_updated = bool(previous) and parse_semver_tuple(previous) < parse_semver_tuple(current)
    choices = read_ini(settings_dir() / "in-game-menu.ini")
    asked = choices.get("install_update", "")

    try:
        upd = check_for_update(current_tag=current)
    except Exception:  # noqa: BLE001 - any failure only means no update this time
        write_status(current, "", "installed" if just_updated else "failed",
                     "" if just_updated else "Couldn't check for updates.")
        return False
    if upd is None:
        write_status(current, "", "installed" if just_updated else "up_to_date")
        return False
    can_install = is_flatpak() and bool(upd.asset_url) and has_flatpak_host_spawn()
    if not can_install:
        write_status(current, upd.tag, "available", "Update with your package manager, or from the Releases page.")
        return False
    if asked != upd.tag:
        write_status(current, upd.tag, "available")
        return False
    try:
        write_status(current, upd.tag, "installing")
        result = download_and_install_flatpak_update(upd)
    except Exception as exc:  # noqa: BLE001
        write_status(current, upd.tag, "failed", f"Couldn't install {upd.tag}: {exc}")
        return False
    if result.startswith("MANUAL_INSTALL|"):
        write_status(current, upd.tag, "available", "Downloaded. Finish the update in your software center.")
        return False
    return relaunch_after_update()


def discover_directory() -> str:
    spec = os.environ.get("PSYCOOP_DIRECTORY", "").strip()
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
    # The old Host page's Online or LAN choice, online unless the player picked LAN
    cfg.play_online = str(prefs.get("host_conn_mode", "relay")) not in ("lan", "direct")
    cfg.name = str(prefs.get("player_name") or cfg.name)
    cfg.room_code = ""
    cfg.lobby_password = ""
    cfg.dedicated_host = False
    cfg.dedicated_server = False
    relay = str(prefs.get("relay_server", "") or "").strip() or directory
    parsed = parse_host_port(relay, 27779) or parse_host_port(DEFAULT_PSYNET_DIRECTORY, 27779)
    cfg.relay_host, cfg.relay_port = parsed
    return cfg


def is_menu_link(link: str | None) -> bool:
    """psycoop://menu just opens the multiplayer menu. Psychonauts Launcher uses it from its Flatpak,
    which can open links but can't start other apps."""
    return (link or "").strip().rstrip("/").lower() == "psycoop://menu"


def known_game_dir(game_dir_arg: str | None) -> Path | None:
    """The game folder to start from without asking: the one given, the one chosen before, the one
    in Psychonauts Launcher, or the only copy on this computer. None when the player has to choose,
    because there's no copy PsyCoopDX can start or there are several."""
    for folder in (game_dir_arg, load_launcher_prefs().get("game_dir"), psychonauts_launcher_game_dir()):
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
    """The invite Discord hands over when a friend pressed Join and Discord started PsyCoopDX."""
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


def start_game(game_dir: Path, join: str | None = None) -> str | None:
    """Starts the game on its menu and waits for it, because a Flatpak sandbox ends with this
    process. `join` is a psycoop:// link or invite the game joins once its menu loads.
    Returns why it couldn't start, or None once the game has run."""
    try:
        cfg = menu_config(load_launcher_prefs(), discover_directory())
        cfg.join = (join or "").strip()
        proc = launch_psychonauts(game_dir, cfg)
    except Exception as exc:  # noqa: BLE001
        return str(exc)
    proc.wait()
    return None
