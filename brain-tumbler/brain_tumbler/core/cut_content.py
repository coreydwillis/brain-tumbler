"""Leftover levels from the player's own disc image, through the cut-levels program (native/levels)."""
from __future__ import annotations

import subprocess
from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path


class CutContentError(Exception):
    """Something to tell the player."""


@dataclass(frozen=True)
class CutLevel:
    name: str
    title: str
    about: str


def game_running(proc: Path = Path("/proc")) -> bool:
    """Include Steam and other launches visible to this Linux process."""
    for entry in proc.glob("[0-9]*/comm"):
        try:
            if entry.read_bytes().strip().lower() in (b"psychonauts", b"psychonauts.exe"):
                return True
        except OSError:
            continue  # process exited or is inaccessible
    return False


def find_tool() -> Path | None:
    tool = Path(__file__).resolve().parent.parent / "native" / "cut-levels"
    return tool if tool.is_file() else None


def _run(*args: str | Path, on_line: Callable[[list[str]], None] = lambda line: None) -> list[list[str]]:
    tool = find_tool()
    if tool is None:
        raise CutContentError("The converter is missing. Install Brain Tumbler again to put it back.")
    lines = []
    try:
        with subprocess.Popen([str(tool), *map(str, args)], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                              text=True, encoding="utf-8", errors="replace") as program:
            assert program.stdout is not None
            for line in program.stdout:
                words = line.rstrip("\r\n").split("\t")
                lines.append(words)
                on_line(words)
    except OSError as exc:
        raise CutContentError(f"The converter didn't start: {exc.strerror}") from exc
    if program.returncode:
        raise CutContentError(next((words[1] for words in lines if words[0] == "error"), "The converter stopped early"))
    return lines


def levels(game_dir: Path | str) -> list[CutLevel]:
    """The levels that are ready to play."""
    return [CutLevel(*words[1:4]) for words in _run("list", game_dir) if words[0] == "level"]


def museum(ready: list[CutLevel]) -> str:
    """What to start for the museum. Its door to ActionLand is open when that level is ready."""
    return "museum_doors" if any(level.name == "actionland" for level in ready) else "museum"


def add(image: Path | str, game_dir: Path | str, progress: Callable[[str, float | None], None]) -> None:
    """Converts every level on the disc image and puts them in the game folder.

    `progress` gets what's happening and how much is done, or None while that isn't known."""
    def show(words: list[str]) -> None:
        if words[0] == "step":
            progress(f"{words[1]}…", None)
        elif words[0] == "converting":
            progress(f"Converting {words[1]} of {words[2]}: {words[3]}", (int(words[1]) - 0.5) / int(words[2]))

    _run("add", image, game_dir, on_line=show)


def remove(game_dir: Path | str) -> None:
    _run("remove", game_dir)


def scan_prototype(folder: Path | str) -> list[CutLevel]:
    return [CutLevel(*words[1:4]) for words in _run("prototype-scan", folder) if words[0] == "prototype"]


def add_prototype(folder: Path | str, game_dir: Path | str, level: str) -> None:
    _run("prototype-add", folder, game_dir, level)
