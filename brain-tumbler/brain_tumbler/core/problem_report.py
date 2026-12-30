"""A problem report without private details, for the player to attach to an issue. Nothing is sent.

problem-report.json lists what is left out. Windows (ProblemReport.cs) and macOS (ProblemReport.swift) read the
same file and do the same steps. tests/test_problem_report.py runs all three on the same made-up logs.
The game keeps players' names and chat out of its log (src/core/log_names.h). Logs from before it did are left out.
"""
from __future__ import annotations

import json
import platform
import re
from pathlib import Path
from typing import Any

from .recomp import recomp_save_dir
from .settings import display_settings_path

RULES: dict[str, Any] = json.loads(Path(__file__).with_name("problem-report.json").read_text(encoding="utf-8"))
_REMOVE = [(re.compile(r["find"], re.IGNORECASE), r["put"]) for r in RULES["remove"]]

INTRO = (
    "Brain Tumbler problem report\n"
    "\n"
    "Names, chat, addresses, room codes, invites and passwords were taken out. Read it through before you post it.\n"
    "Brain Tumbler hasn't sent it to anyone.\n"
)
LOG_LINES = 1500
MAX_BYTES = 2 * 1024 * 1024


def clean(text: str, home: str = "") -> str:
    lines = []
    for line in text.replace("\r", "").split("\n"):
        if len(home) > 3:
            line = re.sub(re.escape(home) + r"(?=[\\/\s'\":;,)]|$)", "(home)", line, flags=re.IGNORECASE)
        for find, put in _REMOVE:
            line = find.sub(lambda m, put=put: m.group(1) + put, line)
        lines.append(line)
    return "\n".join(lines)


def without_names(log: str) -> str:
    """The sessions of a multiplayer log that the game kept names out of."""
    kept: list[str] = []
    left_out = 0
    keep = False
    for line in log.replace("\r", "").split("\n"):
        if line.startswith(RULES["session"]):
            keep = line.endswith(RULES["session_without_names"])
            left_out += not keep
        if keep:
            kept.append(line)
    if left_out:
        kept.insert(0, f"({left_out} from an older version left out, because names are in them)")
    return "\n".join(kept)


def last_lines(text: str, count: int = LOG_LINES) -> str:
    lines = text.replace("\r", "").strip("\n").split("\n")
    return "\n".join(lines if len(lines) <= count else [f"({len(lines) - count} earlier lines left out)", *lines[-count:]])


def _shown(value: Any) -> str | None:
    """A setting as text. None for anything that could be more than a choice from a list."""
    if isinstance(value, bool):
        return "on" if value else "off"
    if isinstance(value, (int, float)):
        return f"{value:.2f}".rstrip("0").rstrip(".")
    return value if isinstance(value, str) and re.fullmatch(r"[a-z0-9_]{1,20}", value) else None


def changed_settings(config: dict[str, Any]) -> str:
    lines = []
    for part, normal in RULES["settings"].items():
        saved = config.get(part)
        for name in sorted(normal):
            value = _shown(saved.get(name)) if isinstance(saved, dict) else None
            if value is not None and value != _shown(normal[name]):
                lines.append(f"{part}.{name}: {value}")
    return "\n".join(lines) or "None"


def compose(facts: list[tuple[str, str]], sections: list[tuple[str, str]], home: str = "") -> str:
    text = INTRO + "\n" + "".join(f"{name}: {value}\n" for name, value in facts)
    for title, body in sections:
        text += f"\n== {title} ==\n{body.strip(chr(10)) or 'Empty'}\n"
    return clean(text, home)


def _end_of(path: Path) -> str | None:
    try:
        with path.open("rb") as file:
            file.seek(0, 2)
            file.seek(max(0, file.tell() - MAX_BYTES))
            return file.read().decode("utf-8", errors="replace")
    except OSError:
        return None


_PC_CD_UNPATCHED_EXE_SHA256 = "4226fa1cb2011dcecea77cf6f37238743d64b67e47aa577fe4f1caf0833de39a"
_PC_CD_104_EXE_SHA256 = "8909288f52714bc5aac19ac5a190c64dcbd2b159cff4db8d83a5e20680cfd3a5"


def _sha256_file(path: Path) -> str | None:
    import hashlib

    try:
        h = hashlib.sha256()
        with path.open("rb") as f:
            for chunk in iter(lambda: f.read(1024 * 1024), b""):
                h.update(chunk)
        return h.hexdigest()
    except OSError:
        return None


def store(game_dir: str) -> str:
    folder = Path(game_dir)
    if not game_dir or not folder.is_dir():
        return "Not found"
    if "steamapps" in (part.lower() for part in folder.parts):
        return "Steam"
    if "gog" in game_dir.lower() or any(folder.glob("goggame-*")):
        return "GOG"
    exe = folder / "Psychonauts.exe"
    if exe.is_file():
        digest = _sha256_file(exe)
        if digest == _PC_CD_UNPATCHED_EXE_SHA256:
            return "PC CD (unpatched)"
        if digest == _PC_CD_104_EXE_SHA256:
            return "PC CD (1.04)"
    return "Unknown store"


def _system() -> str:
    try:
        name = platform.freedesktop_os_release().get("PRETTY_NAME", "Linux")
    except OSError:
        name = "Linux"
    return f"{name}, {platform.release()}, {platform.machine()}"


def make(version: str, config: dict[str, Any], *, package: str = "") -> str:
    recomp = config.get("engine_mode") == "recomp"
    facts = [
        ("Brain Tumbler", version + (f" ({package})" if package else "")),
        ("System", _system()),
        ("Game", "Recomp" if recomp else store(str(config.get("game_dir") or ""))),
    ]
    sections = [("Settings that aren't on their default", changed_settings(config))]
    display = _end_of(display_settings_path())
    if display is not None:
        sections.append(("DisplaySettings.ini", last_lines(display, 40)))
    data = Path.home() / ".local/share"
    for title, path in (
        ("brain-tumbler.log", data / "brain-tumbler-multiplayer/brain-tumbler.log"),
        ("brain-tumbler.log from Recomp", recomp_save_dir() / "brain-tumbler.log"),
    ):
        if (log := _end_of(path)) is not None:
            sections.append((title, last_lines(without_names(log))))
    if (log := _end_of(data / "Psychonauts/psygraphics.log")) is not None:
        sections.append(("psygraphics.log", last_lines(log)))
    return compose(facts, sections, str(Path.home()))
