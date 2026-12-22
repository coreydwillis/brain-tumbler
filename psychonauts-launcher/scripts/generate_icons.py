#!/usr/bin/env python3
"""Generate all platform raster icons from packaging/io.github.coreydwillis.PsychonautsLauncher.svg."""
from __future__ import annotations

from pathlib import Path
import cairo
import gi

gi.require_version("Rsvg", "2.0")
from gi.repository import Rsvg  # noqa: E402
from PIL import Image  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
PKG = ROOT / "packaging"
SVG = PKG / "io.github.coreydwillis.PsychonautsLauncher.svg"
MACOS_PNG = ROOT / "platforms" / "macos" / "AppIcon.png"
WIN_ICO = ROOT / "platforms" / "windows" / "AppIcon.ico"


def render_svg(size: int) -> Image.Image:
    handle = Rsvg.Handle.new_from_file(str(SVG))
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, size, size)
    ctx = cairo.Context(surf)
    vp = Rsvg.Rectangle()
    vp.x = 0
    vp.y = 0
    vp.width = size
    vp.height = size
    handle.render_document(ctx, vp)
    buf = bytes(surf.get_data())
    return Image.frombuffer("RGBA", (size, size), buf, "raw", "BGRA", 0, 1).copy()


def main() -> None:
    png_1024 = render_svg(1024)
    png_1024.save(PKG / "io.github.coreydwillis.PsychonautsLauncher.png", optimize=True)
    png_1024.save(MACOS_PNG, optimize=True)

    png_256 = render_svg(256)
    png_256.save(PKG / "psychonauts-launcher-256.png", optimize=True)

    # Multi-resolution Windows .ico (taskbar, titlebar, Explorer, Alt-Tab)
    ico_sizes = [16, 24, 32, 48, 64, 128, 256]
    ico_imgs = [render_svg(s) for s in ico_sizes]
    ico_imgs[-1].save(
        WIN_ICO,
        format="ICO",
        sizes=[(s, s) for s in ico_sizes],
        append_images=ico_imgs[:-1],
    )

    print(f"Generated icons from {SVG.name}:")
    for p in (
        PKG / "io.github.coreydwillis.PsychonautsLauncher.png",
        PKG / "psychonauts-launcher-256.png",
        MACOS_PNG,
        WIN_ICO,
    ):
        print(f"  {p.relative_to(ROOT)} ({p.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
