"""Works out a screen's real size in pixels on Linux.

GTK reports sizes after desktop scaling, rounded to whole numbers. A 3840 x 2160 screen at 145% is 2648 x 1490,
and scaling that back up gives 2161 lines. The kernel's list of screen modes has the exact size.
"""
from __future__ import annotations

import math
import os
import sys
from collections.abc import Iterable
from pathlib import Path

Size = tuple[int, int]


def resolution_sort_key(size: Size) -> tuple[int, int, int]:
    """Order resolutions by pixel count, then width and height."""
    width, height = size
    return width * height, width, height

def is_steam_deck() -> bool:
    """Detect the Deck on Linux without changing Steam or system settings."""
    if not sys.platform.startswith("linux"):
        return False
    if os.environ.get("SteamDeck") == "1":
        return True
    try:
        dmi = Path("/sys/class/dmi/id")
        vendor = (dmi / "board_vendor").read_text(encoding="ascii", errors="ignore").strip().lower()
        board = (dmi / "board_name").read_text(encoding="ascii", errors="ignore").strip().lower()
        return vendor == "valve" and board in ("jupiter", "galileo")
    except OSError:
        return False


COMMON_SIZES: tuple[Size, ...] = (
    (1280, 720), (1280, 800), (1366, 768), (1600, 900), (1920, 1080), (1920, 1200), (2560, 1080),
    (2560, 1440), (2560, 1600), (2880, 1800), (3440, 1440), (3840, 1600), (3840, 2160), (5120, 1440),
    (5120, 2160), (5120, 2880), (7680, 4320),
)


def read_screen_modes(drm: Path = Path("/sys/class/drm")) -> list[Size]:
    """Every mode of the connected screens, or an empty list where the kernel doesn't show them."""
    modes: set[Size] = set()
    for file in drm.glob("card*-*/modes"):
        try:
            lines = file.read_text(encoding="ascii", errors="ignore").splitlines()
        except OSError:
            continue
        for line in lines:
            width, _, height = line.strip().rstrip("i").partition("x")
            if width.isdigit() and height.isdigit():
                modes.add((int(width), int(height)))
    return sorted(modes)


def real_size(width: int, height: int, scale: float, modes: Iterable[Size] = ()) -> Size:
    """The screen's pixels, from its scaled size and exact scale."""
    guess = (width * scale, height * scale)
    # The scaled size can be off by one. When that's the short side, the scale makes the long side further off.
    allowed = math.ceil(scale * max(width / height, height / width))
    for sizes in (modes, COMMON_SIZES):
        close = [
            (abs(w - guess[0]) + abs(h - guess[1]), (w, h))
            for a, b in sizes
            for w, h in ((a, b), (b, a))  # a turned screen swaps the two
            if abs(w - guess[0]) <= allowed and abs(h - guess[1]) <= allowed
        ]
        if close:
            return min(close)[1]
    return round(guess[0]), round(guess[1])


def is_old_wrong_size(saved: Size, width: int, height: int, scale_factor: int) -> bool:
    """Whether a version up to 2.0.0-rc.3 picked this size. They used the scale rounded up to a whole number."""
    # The settings page cut sizes to 7680 x 4320. Desktops round the scaled size up or down.
    wrong = min(width * scale_factor, 7680), min(height * scale_factor, 4320)
    return all(abs(a - b) <= scale_factor for a, b in zip(saved, wrong))
