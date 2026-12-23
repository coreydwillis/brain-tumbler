"""What the launcher can tell about its own Flatpak from inside the sandbox."""

from __future__ import annotations

import configparser
import shlex
from pathlib import Path

ROOT = Path("/")
COMPAT = "org.freedesktop.Platform.Compat.i386//25.08"


def is_flatpak(root: Path = ROOT) -> bool:
    return (root / ".flatpak-info").is_file()


def install_scope(root: Path = ROOT) -> str:
    """--system or --user, whichever this copy was installed with. Updating the other one would leave
    two copies, and the app menu could keep opening the old one."""
    info = configparser.ConfigParser(interpolation=None, strict=False)
    try:
        info.read_string((root / ".flatpak-info").read_text(encoding="utf-8"))
        app_path = info.get("Instance", "app-path", fallback="")
    except (OSError, UnicodeDecodeError, configparser.Error):
        return "--user"
    return "--system" if app_path.startswith("/var/lib/flatpak/") else "--user"


def update_command(bundle: str, root: Path = ROOT) -> str:
    return f"flatpak install {install_scope(root)} -y --reinstall {shlex.quote(bundle)}"


def _drivers(folder: Path) -> set[str]:
    try:
        return {d.name for d in folder.iterdir() if d.is_dir() and any(d.iterdir())}
    except OSError:
        return set()


def missing_parts(root: Path = ROOT) -> list[str]:
    """The parts from Flathub that the 32-bit game needs and that aren't installed.

    Flatpak only looks for an app's extensions where the app came from. This one comes from a file,
    so they're missing unless another app brought them.
    """
    if not is_flatpak(root):
        return []
    lib32 = root / "app/lib/i386-linux-gnu"
    missing = [] if (lib32 / "ld-linux.so.2").exists() else [COMPAT]
    wanted = _drivers(root / "usr/lib/x86_64-linux-gnu/GL")
    have = _drivers(lib32 / "GL")
    # NVIDIA's own driver has to match the 64-bit one that Flatpak already installed
    nvidia = sorted(name for name in wanted if name.startswith("nvidia-"))
    missing += [f"org.freedesktop.Platform.GL32.{name}//1.4" for name in nvidia if name not in have]
    if "default" not in have:
        missing.append("org.freedesktop.Platform.GL32.default//25.08")
    return missing


def install_command(parts: list[str]) -> str:
    return "flatpak install flathub " + " ".join(parts)
