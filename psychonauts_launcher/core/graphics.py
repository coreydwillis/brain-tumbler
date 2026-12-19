"""Enhanced runtime graphics options for Psychonauts (draw distance, LOD, AF, MSAA, fog, FOV)."""
from __future__ import annotations

import os
import shutil
import sys
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Any

LOD_MODES: tuple[tuple[str, str], ...] = (
    ("default", "Default"),
    ("extended", "Extended (2x)"),
    ("ultra", "Ultra (4x)"),
    ("max", "Maximum (No Pop-In)"),
)
LOD_MODE_DESCRIPTIONS: dict[str, str] = {
    "default": "Original distance-based mesh pop-in.",
    "extended": "Pushes 3D mesh LOD transitions 2x farther out.",
    "ultra": "Pushes 3D mesh LOD transitions 4x farther out.",
    "max": "Forces highest polygon detail at all distances (zero pop-in).",
}
_VALID_LOD_MODES = {k for k, _ in LOD_MODES}

FOG_MODES: tuple[tuple[str, str], ...] = (
    ("default", "Default"),
    ("far", "2x Farther"),
    ("minimal", "4x Farther"),
    ("off", "Disabled"),
)
FOG_MODE_DESCRIPTIONS: dict[str, str] = {
    "default": "Uses the game's original horizon fog.",
    "far": "Pushes horizon fog 2x farther back so distant scenery stays visible.",
    "minimal": "Pushes horizon fog 4x farther back for a wide clear view.",
    "off": "Disables distance fog completely for a clear horizon.",
}
_VALID_FOG_MODES = {k for k, _ in FOG_MODES}

AF_LEVELS: tuple[tuple[int, str], ...] = (
    (0, "Default"),
    (2, "2x"),
    (4, "4x"),
    (8, "8x"),
    (16, "16x (Best)"),
)
_VALID_AF_LEVELS = {k for k, _ in AF_LEVELS}

MSAA_LEVELS: tuple[tuple[int, str], ...] = (
    (0, "Default (4x)"),
    (2, "2x MSAA"),
    (4, "4x MSAA"),
    (8, "8x MSAA"),
)
_VALID_MSAA_LEVELS = {k for k, _ in MSAA_LEVELS}

SHARPNESS_LEVELS: tuple[tuple[float, str], ...] = (
    (0.0, "Default (0.0)"),
    (-0.5, "Sharp (-0.5)"),
    (-1.0, "Extra Sharp (-1.0)"),
)
_VALID_SHARPNESS = {k for k, _ in SHARPNESS_LEVELS}

BLUR_QUALITY_LEVELS: tuple[int, ...] = (1, 2, 4, 8)
_VALID_BLUR_QUALITY = set(BLUR_QUALITY_LEVELS)


@dataclass
class EnhancedGraphicsSettings:
    """Optional runtime graphics enhancements applied via libpsygraphics on Linux."""

    lod_mode: str = "default"
    draw_distance_scale: float = 1.0
    fog_mode: str = "default"
    anisotropic_filtering: int = 0
    msaa_samples: int = 0
    texture_lod_bias: float = 0.0
    fov_override: int = 0
    hud_scale: float = 1.0
    hud_fix_aspect: bool = False
    blur_quality: int = 1

    def to_dict(self) -> dict[str, Any]:
        return asdict(self)

    def is_default(self) -> bool:
        """Return True when every enhanced setting is at the stock game default."""
        return (
            self.lod_mode == "default"
            and abs(self.draw_distance_scale - 1.0) < 0.01
            and self.fog_mode == "default"
            and self.anisotropic_filtering == 0
            and self.msaa_samples == 0
            and abs(self.texture_lod_bias) < 0.01
            and self.fov_override == 0
            and abs(self.hud_scale - 1.0) < 0.01
            and not self.hud_fix_aspect
            and self.blur_quality == 1
        )

    @classmethod
    def from_dict(cls, raw: dict[str, Any] | None) -> "EnhancedGraphicsSettings":
        if not isinstance(raw, dict):
            return cls()
        defaults = cls()

        lod = str(raw.get("lod_mode", defaults.lod_mode)).strip().lower()
        if lod not in _VALID_LOD_MODES:
            lod = defaults.lod_mode

        try:
            dd = float(raw.get("draw_distance_scale", defaults.draw_distance_scale))
            dd = round(max(1.0, min(4.0, dd)) * 2.0) / 2.0
        except (TypeError, ValueError):
            dd = defaults.draw_distance_scale

        fog = str(raw.get("fog_mode", defaults.fog_mode)).strip().lower()
        if fog not in _VALID_FOG_MODES:
            fog = defaults.fog_mode

        try:
            af = int(raw.get("anisotropic_filtering", defaults.anisotropic_filtering))
            if af not in _VALID_AF_LEVELS:
                af = defaults.anisotropic_filtering
        except (TypeError, ValueError):
            af = defaults.anisotropic_filtering

        try:
            msaa = int(raw.get("msaa_samples", defaults.msaa_samples))
            if msaa not in _VALID_MSAA_LEVELS:
                msaa = defaults.msaa_samples
        except (TypeError, ValueError):
            msaa = defaults.msaa_samples

        try:
            bias = float(raw.get("texture_lod_bias", defaults.texture_lod_bias))
            bias = min(_VALID_SHARPNESS, key=lambda x: abs(x - bias))
        except (TypeError, ValueError):
            bias = defaults.texture_lod_bias

        try:
            fov = int(raw.get("fov_override", defaults.fov_override))
            if fov != 0:
                fov = max(75, min(120, fov))
        except (TypeError, ValueError):
            fov = defaults.fov_override

        try:
            hs = float(raw.get("hud_scale", defaults.hud_scale))
            hs = round(max(0.50, min(1.00, hs)) * 20.0) / 20.0
        except (TypeError, ValueError):
            hs = defaults.hud_scale

        hud_aspect = bool(raw.get("hud_fix_aspect", defaults.hud_fix_aspect))

        try:
            bq = int(raw.get("blur_quality", defaults.blur_quality))
            if bq not in _VALID_BLUR_QUALITY:
                bq = min(_VALID_BLUR_QUALITY, key=lambda x: abs(x - bq))
        except (TypeError, ValueError):
            bq = defaults.blur_quality

        return cls(
            lod_mode=lod,
            draw_distance_scale=dd,
            fog_mode=fog,
            anisotropic_filtering=af,
            msaa_samples=msaa,
            texture_lod_bias=bias,
            fov_override=fov,
            hud_scale=hs,
            hud_fix_aspect=hud_aspect,
            blur_quality=bq,
        )


def load_enhanced_graphics(cfg: dict[str, Any]) -> EnhancedGraphicsSettings:
    raw = cfg.get("enhanced_graphics")
    return EnhancedGraphicsSettings.from_dict(raw if isinstance(raw, dict) else None)


def find_linux_graphics_library() -> Path | None:
    """Locate the bundled 32-bit libpsygraphics.so on Linux."""
    pkg_dir = Path(__file__).resolve().parent.parent
    candidates = (
        pkg_dir / "native" / "libpsygraphics.so",
        pkg_dir.parent / "native" / "linux" / "libpsygraphics.so",
        Path("/app/lib/psychonauts-launcher/libpsygraphics.so"),
    )
    for cand in candidates:
        if cand.is_file():
            return cand
    return None


def stage_linux_graphics_library(data_dir: Path | None = None) -> Path | None:
    """Copy libpsygraphics.so to a host-accessible path so Flatpak host launches can preload it."""
    src = find_linux_graphics_library()
    if src is None:
        return None
    if not Path("/.flatpak-info").exists():
        return src
    target_dir = data_dir or (Path.home() / ".local" / "share" / "Psychonauts")
    try:
        target_dir.mkdir(parents=True, exist_ok=True)
        dst = target_dir / "libpsygraphics.so"
        if not dst.exists() or dst.stat().st_size != src.stat().st_size or dst.stat().st_mtime < src.stat().st_mtime:
            shutil.copy2(src, dst)
        return dst
    except OSError:
        return src


def build_linux_graphics_env(
    enh: EnhancedGraphicsSettings | None,
    *,
    data_dir: Path | None = None,
    existing_ld_preload: str | None = None,
) -> dict[str, str]:
    """Build environment variables to activate libpsygraphics.so on Linux."""
    if not sys.platform.startswith("linux") or enh is None or enh.is_default():
        return {}
    so_path = stage_linux_graphics_library(data_dir=data_dir)
    if so_path is None:
        return {}

    env: dict[str, str] = {
        "PSY_GFX_LOD": enh.lod_mode,
        "PSY_GFX_DRAW_DIST": f"{enh.draw_distance_scale:.2f}",
        "PSY_GFX_FOG": enh.fog_mode,
        "PSY_GFX_AF": str(enh.anisotropic_filtering),
        "PSY_GFX_MSAA": str(enh.msaa_samples),
        "PSY_GFX_MIP_BIAS": f"{enh.texture_lod_bias:.2f}",
        "PSY_GFX_FOV": str(enh.fov_override),
        "PSY_GFX_HUD_SCALE": f"{enh.hud_scale:.2f}",
        "PSY_GFX_HUD_ASPECT": "1" if enh.hud_fix_aspect else "0",
        "PSY_GFX_BLUR_QUALITY": str(enh.blur_quality),
    }

    preload = str(so_path)
    existing = (existing_ld_preload if existing_ld_preload is not None else os.environ.get("LD_PRELOAD", "")).strip()
    if existing:
        parts = [p for p in existing.split(":") if p and p != preload]
        parts.insert(0, preload)
        env["LD_PRELOAD"] = ":".join(parts)
    else:
        env["LD_PRELOAD"] = preload
    return env
