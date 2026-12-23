"""Finds, installs, updates and starts PsyCoopDX, the multiplayer mod, on Linux.

The launcher saves its settings first and PsyCoopDX reads them from the same config file, so the
display, camera and controller settings are the same with multiplayer on or off.
"""
from __future__ import annotations

import json
import re
import shutil
import subprocess
import urllib.request
import xml.etree.ElementTree as ET
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

from . import updater
from .updater import ReleaseUpdate, is_flatpak, parse_latest_release, parse_semver_tuple

MOD_NAME = "PsyCoopDX"
MOD_REPO = "coreydwillis/brain-tumbler"
MOD_APP_ID = "io.github.coreydwillis.PsyCoopDX"
MOD_COMMAND = "psycoopdx-launcher"
RELEASES_PAGE = f"https://github.com/{MOD_REPO}/releases/latest"

# The launcher's Flatpak can't start other apps, but it can open their links. PsyCoopDX opens its
# multiplayer menu for this one from the version below.
MENU_LINK = "psycoop://menu"
MENU_LINK_VERSION = "1.9.0"


@dataclass
class ModStatus:
    kind: str = ""  # "native", "flatpak" or "" when it isn't installed
    version: str = ""

    @property
    def installed(self) -> bool:
        return bool(self.kind)


def _metainfo_version(share: Path) -> str:
    """The newest release listed in the mod's AppStream file, which every package ships."""
    try:
        root = ET.fromstring((share / "metainfo" / f"{MOD_APP_ID}.metainfo.xml").read_bytes())
    except (OSError, ET.ParseError):
        return ""
    versions = [r.get("version", "") for r in root.iter("release")]
    return max(versions, key=parse_semver_tuple, default="")


def _flatpak_app_dirs() -> list[Path]:
    return [Path.home() / ".local/share/flatpak/app" / MOD_APP_ID, Path("/var/lib/flatpak/app") / MOD_APP_ID]


def mod_status(flatpak: bool | None = None) -> ModStatus:
    """Whether PsyCoopDX is installed, and which version. The launcher's Flatpak only sees Flatpaks."""
    in_flatpak = is_flatpak() if flatpak is None else flatpak
    if not in_flatpak:
        exe = shutil.which(MOD_COMMAND)
        if exe:
            return ModStatus("native", _metainfo_version(Path(exe).parent.parent / "share"))
    for app in _flatpak_app_dirs():
        if (app / "current").is_dir():
            files = app / "current" / "active" / "files"
            return ModStatus("flatpak", _metainfo_version(files / "share"))
    return ModStatus()


def is_outdated(status: ModStatus, latest: ReleaseUpdate | None) -> bool:
    return bool(status.installed and latest and status.version
                and parse_semver_tuple(latest.tag) > parse_semver_tuple(status.version))


def package_suffix(status: ModStatus, flatpak: bool | None = None) -> str:
    """The kind of PsyCoopDX package this system can install, or "" when there's none."""
    in_flatpak = is_flatpak() if flatpak is None else flatpak
    if in_flatpak or status.kind == "flatpak":
        return ".flatpak"
    if status.kind != "native" and shutil.which("flatpak"):
        return ".flatpak"
    return ".deb" if shutil.which("apt-get") else ""


def latest_mod_release(suffix: str) -> ReleaseUpdate | None:
    """The newest PsyCoopDX release, with the package to download when there is one."""
    req = urllib.request.Request(
        f"https://api.github.com/repos/{MOD_REPO}/releases?per_page=10",
        headers={"User-Agent": updater.USER_AGENT, "Accept": "application/vnd.github+json"},
    )
    with updater._trusted_opener().open(req, timeout=15) as resp:
        releases = json.loads(resp.read(2 * 1024 * 1024).decode("utf-8"))
    if not isinstance(releases, list):
        return None
    return parse_latest_release(
        releases, "", include_prereleases=False, asset_suffix=suffix or "\0none", asset_prefixes=("psycoopdx",),
        repo=MOD_REPO, app_name=MOD_NAME,
    )


def check_release_starts(release: ReleaseUpdate, flatpak: bool | None = None) -> None:
    """Refuses a release this launcher couldn't start, instead of installing it and asking again."""
    if needs_newer_mod(ModStatus("flatpak", release.tag), flatpak):
        raise RuntimeError(f"This launcher needs {MOD_NAME} {MENU_LINK_VERSION} or newer, which isn't out yet.")


def install_mod(release: ReleaseUpdate, on_progress: Callable[[str], None] | None = None) -> Path | None:
    """Downloads PsyCoopDX, checks it and installs it. Returns None once it's installed, or the
    downloaded package when the software center has to install it."""
    check_release_starts(release)
    if not release.asset_url or not release.sha256:
        raise RuntimeError(f"There's no {MOD_NAME} download for this system in {release.tag}.")
    stage = updater._update_stage_dir()
    for old in stage.glob(f"{MOD_NAME}_*"):  # packages this launcher downloaded before
        if old.suffix in (".flatpak", ".deb") and old.is_file():
            old.unlink(missing_ok=True)
    suffix = ".deb" if release.asset_name.lower().endswith(".deb") else ".flatpak"
    safe_tag = re.sub(r"[^A-Za-z0-9._-]", "", release.tag) or "latest"
    package = stage / updater.safe_asset_filename(release.asset_name, f"{MOD_NAME}_{safe_tag}{suffix}")
    try:
        updater._download_asset(release, package, on_progress=on_progress, app_name=MOD_NAME)
    except Exception:
        package.unlink(missing_ok=True)
        raise
    if suffix == ".deb" or is_flatpak():
        return package
    if on_progress:
        on_progress(f"Installing {MOD_NAME} {release.tag}…")
    proc = subprocess.run(
        ["flatpak", "install", "--user", "-y", "--noninteractive", "--reinstall", str(package)],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, check=False,
    )
    package.unlink(missing_ok=True)
    if proc.returncode != 0:
        lines = (proc.stdout or "").strip().splitlines()
        raise RuntimeError(lines[-1] if lines else f"flatpak exited {proc.returncode}")
    return None


def install_command(package: Path) -> str:
    """What to run in a terminal when the software center can't install the package."""
    if package.suffix == ".deb":
        return f'sudo apt install "{package}"'
    return f'flatpak install --user -y --reinstall "{package}"'


def needs_newer_mod(status: ModStatus, flatpak: bool | None = None) -> bool:
    """True when this launcher can only start PsyCoopDX by link and the installed one is too old for it."""
    in_flatpak = is_flatpak() if flatpak is None else flatpak
    return bool(in_flatpak and status.version
                and parse_semver_tuple(status.version) < parse_semver_tuple(MENU_LINK_VERSION))


def version_unknown(status: ModStatus, flatpak: bool | None = None) -> bool:
    """True when this launcher starts PsyCoopDX by link but can't tell whether it's new enough for that."""
    in_flatpak = is_flatpak() if flatpak is None else flatpak
    return bool(in_flatpak and status.installed and not status.version)


def mod_command(status: ModStatus, game_dir: str | Path) -> list[str]:
    game_dir = str(game_dir)
    if status.kind == "native":
        return [MOD_COMMAND, "--game-dir", game_dir]
    # The mod's Flatpak only sees the usual game folders, so let it see this one too
    return ["flatpak", "run", f"--filesystem={game_dir}", MOD_APP_ID, "--game-dir", game_dir]


def launch_mod(status: ModStatus, game_dir: str | Path) -> subprocess.Popen:
    """Starts Psychonauts on PsyCoopDX's multiplayer menu. Not for the launcher's Flatpak, which opens MENU_LINK."""
    return subprocess.Popen(
        mod_command(status, game_dir),
        stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True,
    )
