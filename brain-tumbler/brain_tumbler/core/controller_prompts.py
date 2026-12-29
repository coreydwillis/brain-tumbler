"""Cross-platform controller UI button prompt pack manager and SDL mapping helper."""
from __future__ import annotations

import math
import re
import shutil
import struct
from pathlib import Path

from .screen import is_steam_deck

PROMPT_STYLES: tuple[tuple[str, str], ...] = (
    ("auto", "Auto (Match Your Controller)"),
    ("original", "Original (Game Default)"),
    ("xbox", "Xbox (A / B / X / Y)"),
    ("playstation", "PlayStation (Cross / Circle / Square / Triangle)"),
    ("switch", "Nintendo Switch (B / A / Y / X)"),
)
VALID_PROMPT_STYLES = frozenset(k for k, _ in PROMPT_STYLES)

BACKUP_DIR_NAME = ".psylauncher_orig_backup"
MANIFEST_NAME = ".psylauncher_prompts_manifest"

# Clean 5x7 bitmap glyphs for button labels
_FONT_5X7: dict[str, tuple[str, ...]] = {
    "A": ("01110", "10001", "10001", "11111", "10001", "10001", "10001"),
    "B": ("11110", "10001", "10001", "11110", "10001", "10001", "11110"),
    "X": ("10001", "10001", "01010", "00100", "01010", "10001", "10001"),
    "Y": ("10001", "10001", "01010", "00100", "00100", "00100", "00100"),
    "L": ("10000", "10000", "10000", "10000", "10000", "10000", "11111"),
    "R": ("11110", "10001", "10001", "11110", "10100", "10010", "10001"),
    "T": ("11111", "00100", "00100", "00100", "00100", "00100", "00100"),
    "Z": ("11111", "00001", "00010", "00100", "01000", "10000", "11111"),
    "1": ("00100", "01100", "00100", "00100", "00100", "00100", "01110"),
    "2": ("01110", "10001", "00001", "00110", "01000", "10000", "11111"),
}

# Mapping of UI_Icons filenames to logical button slots
_BUTTON_SLOTS: tuple[tuple[str, str], ...] = (
    ("button_a.tga", "south"),
    ("button_b.tga", "east"),
    ("button_x.tga", "west"),
    ("button_y.tga", "north"),
    ("button_lb.tga", "lb"),
    ("button_rb.tga", "rb"),
    ("button_white.tga", "lb"),
    ("button_black.tga", "rb"),
    ("button_lt.tga", "lt"),
    ("button_rt.tga", "rt"),
    ("button_l.tga", "lt"),
    ("button_r.tga", "rt"),
)

# Style definitions: slot -> (kind, label_or_shape, fill_rgb, fg_rgb)
_STYLE_SPECS: dict[str, dict[str, tuple[str, str, tuple[int, int, int], tuple[int, int, int]]]] = {
    "xbox": {
        "south": ("circle", "A", (16, 124, 16), (255, 255, 255)),
        "east": ("circle", "B", (216, 59, 1), (255, 255, 255)),
        "west": ("circle", "X", (0, 120, 212), (255, 255, 255)),
        "north": ("circle", "Y", (230, 165, 0), (20, 20, 20)),
        "lb": ("pill", "LB", (55, 65, 81), (255, 255, 255)),
        "rb": ("pill", "RB", (55, 65, 81), (255, 255, 255)),
        "lt": ("pill", "LT", (31, 41, 55), (255, 255, 255)),
        "rt": ("pill", "RT", (31, 41, 55), (255, 255, 255)),
    },
    "playstation": {
        "south": ("circle", "CROSS", (30, 41, 59), (94, 155, 255)),
        "east": ("circle", "CIRCLE", (30, 41, 59), (255, 102, 102)),
        "west": ("circle", "SQUARE", (30, 41, 59), (232, 121, 249)),
        "north": ("circle", "TRIANGLE", (30, 41, 59), (45, 212, 191)),
        "lb": ("pill", "L1", (45, 55, 72), (241, 245, 249)),
        "rb": ("pill", "R1", (45, 55, 72), (241, 245, 249)),
        "lt": ("pill", "L2", (30, 41, 59), (241, 245, 249)),
        "rt": ("pill", "R2", (30, 41, 59), (241, 245, 249)),
    },
    "switch": {
        "south": ("circle", "B", (220, 38, 38), (255, 255, 255)),
        "east": ("circle", "A", (220, 38, 38), (255, 255, 255)),
        "west": ("circle", "Y", (51, 65, 85), (255, 255, 255)),
        "north": ("circle", "X", (51, 65, 85), (255, 255, 255)),
        "lb": ("pill", "L", (51, 65, 85), (255, 255, 255)),
        "rb": ("pill", "R", (51, 65, 85), (255, 255, 255)),
        "lt": ("pill", "ZL", (30, 41, 59), (255, 255, 255)),
        "rt": ("pill", "ZR", (30, 41, 59), (255, 255, 255)),
    },
}


def detect_controller_style(devices: Path | str = "/proc/bus/input/devices") -> str:
    """Match a connected controller, using Xbox-style prompts for the Deck's built-in controls."""
    deck = is_steam_deck()
    fallback = "xbox" if deck else "original"
    try:
        text = Path(devices).read_text(encoding="utf-8", errors="replace")
    except OSError:
        return fallback
    for device in text.split("\n\n"):
        if not re.search(r"^H: Handlers=.*\bjs\d", device, re.MULTILINE):
            continue
        vendor = re.search(r"^I: .*\bVendor=([0-9a-fA-F]{4})", device, re.MULTILINE)
        style = {"054c": "playstation", "057e": "switch"}.get(vendor.group(1).lower() if vendor else "")
        # Built-in Deck controls or a Steam virtual pad can appear first.
        # Check for an identifiable external controller before using Xbox prompts.
        if style:
            return style
        if not deck:
            return "xbox"
    return fallback


def resolve_ui_icons_dir(game_dir: Path | str | None) -> Path | None:
    """Resolve <game_dir>/WorkResource/Textures/Icons/UI_Icons (handling Linux GOG game/ layout)."""
    if not game_dir:
        return None
    root = Path(game_dir)
    if not root.is_dir():
        return None
    rel = Path("WorkResource") / "Textures" / "Icons" / "UI_Icons"
    candidates = [
        root / rel,
        root / "game" / rel,
    ]
    for cand in candidates:
        if cand.is_dir():
            return cand
    # Prefer <game_dir>/game/... if game/ exists, else <game_dir>/...
    if (root / "game").is_dir():
        return root / "game" / rel
    return root / rel


def _render_button_tga(
    kind: str,
    symbol: str,
    fill_rgb: tuple[int, int, int],
    fg_rgb: tuple[int, int, int],
    size: int = 64,
) -> bytes:
    """Generate a crisp 64x64 32-bit uncompressed RGBA TGA button prompt icon."""
    buf = bytearray(size * size * 4)
    cx = (size - 1) * 0.5
    cy = (size - 1) * 0.5
    fr, fg, fb = fill_rgb
    tr, tg, tb = fg_rgb

    def set_px(x: int, y: int, r: int, g: int, b: int, a: int) -> None:
        if 0 <= x < size and 0 <= y < size:
            idx = (y * size + x) * 4
            buf[idx] = b
            buf[idx + 1] = g
            buf[idx + 2] = r
            buf[idx + 3] = a

    # Draw badge background + subtle border
    for y in range(size):
        for x in range(size):
            if kind == "circle":
                dist = math.hypot(x - cx, y - cy)
                outer = 27.5
                border = 24.5
                if dist <= outer + 0.5:
                    alpha = int(max(0.0, min(1.0, outer + 0.5 - dist)) * 255)
                    if dist >= border:
                        set_px(x, y, 235, 240, 245, alpha)
                    else:
                        set_px(x, y, fr, fg, fb, alpha)
            else:
                # Rounded pill badge
                rx, ry = 27.0, 17.0
                rad = 10.0
                dx = max(0.0, abs(x - cx) - (rx - rad))
                dy = max(0.0, abs(y - cy) - (ry - rad))
                dist = math.hypot(dx, dy)
                if dist <= rad + 0.5:
                    alpha = int(max(0.0, min(1.0, rad + 0.5 - dist)) * 255)
                    if dist >= rad - 2.5:
                        set_px(x, y, 225, 232, 240, alpha)
                    else:
                        set_px(x, y, fr, fg, fb, alpha)

    # Draw PlayStation geometric glyphs or crisp bitmap font label
    if symbol == "CROSS":
        for y in range(18, 46):
            for x in range(18, 46):
                d1 = abs((x - cx) - (y - cy)) / math.sqrt(2.0)
                d2 = abs((x - cx) + (y - cy)) / math.sqrt(2.0)
                if min(d1, d2) <= 2.8 and max(abs(x - cx), abs(y - cy)) <= 12.0:
                    set_px(x, y, tr, tg, tb, 255)
    elif symbol == "CIRCLE":
        for y in range(16, 48):
            for x in range(16, 48):
                d = math.hypot(x - cx, y - cy)
                if 9.5 <= d <= 14.0:
                    set_px(x, y, tr, tg, tb, 255)
    elif symbol == "SQUARE":
        for y in range(19, 45):
            for x in range(19, 45):
                dx = abs(x - cx)
                dy = abs(y - cy)
                if max(dx, dy) <= 12.5 and max(dx, dy) >= 8.5:
                    set_px(x, y, tr, tg, tb, 255)
    elif symbol == "TRIANGLE":
        # Equilateral-like triangle outline
        ax, ay = cx, 18.0
        bx, by = 19.0, 42.0
        px, py = 45.0, 42.0

        def seg_dist(x0: float, y0: float, x1: float, y1: float, x2: float, y2: float) -> float:
            vx, vy = x2 - x1, y2 - y1
            wx, wy = x0 - x1, y0 - y1
            denom = vx * vx + vy * vy
            t = max(0.0, min(1.0, (wx * vx + wy * vy) / denom)) if denom else 0.0
            return math.hypot(x0 - (x1 + t * vx), y0 - (y1 + t * vy))

        for y in range(15, 47):
            for x in range(15, 49):
                d = min(
                    seg_dist(x, y, ax, ay, bx, by),
                    seg_dist(x, y, bx, by, px, py),
                    seg_dist(x, y, px, py, ax, ay),
                )
                if d <= 2.4:
                    set_px(x, y, tr, tg, tb, 255)
    else:
        scale = 4 if len(symbol) == 1 else 3
        char_w = 5 * scale
        char_h = 7 * scale
        gap = scale if len(symbol) > 1 else 0
        total_w = len(symbol) * char_w + (len(symbol) - 1) * gap
        start_x = int(round(cx - total_w * 0.5))
        start_y = int(round(cy - char_h * 0.5))
        for ci, ch in enumerate(symbol):
            rows = _FONT_5X7.get(ch)
            if not rows:
                continue
            ox = start_x + ci * (char_w + gap)
            for ry_idx, row in enumerate(rows):
                for rx_idx, bit in enumerate(row):
                    if bit == "1":
                        for sy in range(scale):
                            for sx in range(scale):
                                set_px(ox + rx_idx * scale + sx, start_y + ry_idx * scale + sy, tr, tg, tb, 255)

    # 18-byte uncompressed 32-bit RGBA TGA header (top-left origin: descriptor 0x28)
    header = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, size, size, 32, 0x28)
    return header + bytes(buf)


def apply_controller_prompt_pack(game_dir: Path | str | None, style: str) -> tuple[bool, str]:
    """Install a controller UI prompt pack or restore the original game icons.

    Creates a one-time backup in <ui_icons_dir>/.psylauncher_orig_backup/ before
    overwriting any existing files, and restores originals cleanly when style == 'original'.
    """
    norm = (style or "original").strip().lower()
    if norm == "auto":
        norm = detect_controller_style()
    if norm not in VALID_PROMPT_STYLES:
        norm = "original"

    icons_dir = resolve_ui_icons_dir(game_dir)
    if icons_dir is None:
        return False, "No game directory configured."

    backup_dir = icons_dir / BACKUP_DIR_NAME
    manifest_path = icons_dir / MANIFEST_NAME

    if norm == "original":
        restored = 0
        if backup_dir.is_dir():
            for orig in backup_dir.glob("*.tga"):
                try:
                    shutil.copy2(orig, icons_dir / orig.name)
                    restored += 1
                except OSError:
                    pass
        if manifest_path.is_file():
            try:
                created_names = [
                    line.strip()
                    for line in manifest_path.read_text(encoding="utf-8").splitlines()
                    if line.strip()
                ]
                for fname in created_names:
                    # The list is in the game folder, so never follow a path out of the icons folder.
                    if not re.fullmatch(r"[A-Za-z0-9_.-]+\.tga", fname, re.IGNORECASE):
                        continue
                    target = icons_dir / fname
                    if target.is_file() and not (backup_dir / fname).is_file():
                        target.unlink()
                manifest_path.unlink()
            except OSError:
                pass
        return True, f"Restored original controller prompts ({restored} icon(s))."

    spec = _STYLE_SPECS[norm]
    try:
        icons_dir.mkdir(parents=True, exist_ok=True)
        backup_dir.mkdir(parents=True, exist_ok=True)
    except OSError as exc:
        return False, f"Could not access UI_Icons directory: {exc}"

    written: list[str] = []
    for fname, slot in _BUTTON_SLOTS:
        target = icons_dir / fname
        backup = backup_dir / fname
        # One-time backup of original file before any launcher modification
        if target.is_file() and not backup.is_file() and not manifest_path.is_file():
            try:
                shutil.copy2(target, backup)
            except OSError:
                pass
        kind, sym, fill_rgb, fg_rgb = spec[slot]
        tga_bytes = _render_button_tga(kind, sym, fill_rgb, fg_rgb)
        try:
            target.write_bytes(tga_bytes)
            written.append(fname)
        except OSError as exc:
            return False, f"Could not write {fname}: {exc}"

    try:
        manifest_path.write_text("\n".join(written) + "\n", encoding="utf-8")
    except OSError:
        pass
    return True, f"Applied {norm} controller prompts ({len(written)} icons)."


def build_sdl_gamecontroller_config(swap_abxy: bool = False) -> str:
    """Return curated SDL_GAMECONTROLLERCONFIG entries for DualShock 4, DualSense, Switch Pro, and Xbox."""
    sw_ab = "b:b1,a:b0" if swap_abxy else "a:b1,b:b0"
    sw_xy = "y:b3,x:b2" if swap_abxy else "x:b3,y:b2"
    mappings = (
        # Sony DualShock 4 (USB & Bluetooth)
        "030000004c050000c405000011010000,PS4 Controller,"
        "a:b0,b:b1,back:b8,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,dpup:h0.1,guide:b10,"
        "leftshoulder:b4,leftstick:b11,lefttrigger:a2,leftx:a0,lefty:a1,"
        "rightshoulder:b5,rightstick:b12,righttrigger:a5,rightx:a3,righty:a4,start:b9,x:b3,y:b2,",
        "030000004c050000cc09000011010000,PS4 Controller v2,"
        "a:b0,b:b1,back:b8,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,dpup:h0.1,guide:b10,"
        "leftshoulder:b4,leftstick:b11,lefttrigger:a2,leftx:a0,lefty:a1,"
        "rightshoulder:b5,rightstick:b12,righttrigger:a5,rightx:a3,righty:a4,start:b9,x:b3,y:b2,",
        # Sony DualSense (PS5)
        "030000004c050000e60c000011010000,PS5 DualSense,"
        "a:b0,b:b1,back:b8,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,dpup:h0.1,guide:b10,"
        "leftshoulder:b4,leftstick:b11,lefttrigger:a2,leftx:a0,lefty:a1,"
        "rightshoulder:b5,rightstick:b12,righttrigger:a5,rightx:a3,righty:a4,start:b9,x:b3,y:b2,",
        # Nintendo Switch Pro Controller
        f"030000007e0500000920000011010000,Nintendo Switch Pro Controller,"
        f"{sw_ab},{sw_xy},back:b8,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,dpup:h0.1,guide:b12,"
        "leftshoulder:b4,leftstick:b10,lefttrigger:b6,leftx:a0,lefty:a1,"
        "rightshoulder:b5,rightstick:b11,righttrigger:b7,rightx:a2,righty:a3,start:b9,",
        # Xbox One / Series X|S Controller
        "030000005e040000120b000005050000,Xbox Series Controller,"
        "a:b0,b:b1,back:b6,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,dpup:h0.1,guide:b8,"
        "leftshoulder:b4,leftstick:b9,lefttrigger:a2,leftx:a0,lefty:a1,"
        "rightshoulder:b5,rightstick:b10,righttrigger:a5,rightx:a3,righty:a4,start:b7,x:b2,y:b3,",
    )
    return "\n".join(mappings)
