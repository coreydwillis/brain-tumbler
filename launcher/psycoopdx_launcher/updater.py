"""GitHub Release update checker and Flatpak self-updater for psycoopdx (modeled on nebula-gog)."""
from __future__ import annotations

import json
import re
import subprocess
import tempfile
import urllib.request
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

from . import VERSION
from .core import is_flatpak

PSYCOOP_REPO = "coreydwillis/psycoopdx"
RELEASES_URL = f"https://api.github.com/repos/{PSYCOOP_REPO}/releases?per_page=10"
USER_AGENT = f"psycoopdx/{VERSION} (Linux)"


@dataclass
class ReleaseUpdate:
    tag: str
    title: str
    notes: str
    html_url: str
    asset_name: str = ""
    asset_url: str = ""
    prerelease: bool = False


def parse_semver_tuple(tag: str) -> tuple[int, int, int, int, int]:
    """Parses tags like 'v0.6.0-alpha.1' or '0.6.0' into a sortable tuple.
    Stable releases sort higher than pre-releases with the same major.minor.patch.
    """
    clean = (tag or "").strip().lstrip("vV")
    m = re.match(r"^(\d+)\.(\d+)\.(\d+)(?:[-.]?(alpha|beta|rc)\.?(\d+)?)?", clean, re.IGNORECASE)
    if not m:
        return (0, 0, 0, 0, 0)
    major, minor, patch = int(m.group(1)), int(m.group(2)), int(m.group(3))
    pre_kind = (m.group(4) or "").lower()
    pre_num = int(m.group(5) or 0)
    rank_map = {"": 3, "rc": 2, "beta": 1, "alpha": 0}
    return (major, minor, patch, rank_map.get(pre_kind, 0), pre_num)


def is_version_outdated(current_tag: str, latest_tag: str) -> bool:
    return parse_semver_tuple(latest_tag) > parse_semver_tuple(current_tag)


def parse_latest_release(
    releases: list[dict],
    current_tag: str,
    *,
    include_prereleases: bool = True,
    asset_suffix: str = ".flatpak",
) -> ReleaseUpdate | None:
    want_suffix = asset_suffix.lower()
    for rel in releases:
        if not isinstance(rel, dict) or rel.get("draft"):
            continue
        is_pre = bool(rel.get("prerelease"))
        if is_pre and not include_prereleases:
            continue
        tag = str(rel.get("tag_name") or "").strip()
        if not tag or not is_version_outdated(current_tag, tag):
            return None

        asset_name = ""
        asset_url = ""
        for asset in rel.get("assets") or []:
            if not isinstance(asset, dict):
                continue
            name = str(asset.get("name") or "")
            dl = str(asset.get("browser_download_url") or "")
            if name.lower().endswith(want_suffix) and dl:
                asset_name = name
                asset_url = dl
                break

        return ReleaseUpdate(
            tag=tag,
            title=str(rel.get("name") or f"psycoopdx {tag}"),
            notes=str(rel.get("body") or "").strip(),
            html_url=str(rel.get("html_url") or f"https://github.com/{PSYCOOP_REPO}/releases"),
            asset_name=asset_name,
            asset_url=asset_url,
            prerelease=is_pre,
        )
    return None


def check_for_update(current_tag: str = f"v{VERSION}-alpha.1", include_prereleases: bool = True) -> ReleaseUpdate | None:
    req = urllib.request.Request(
        RELEASES_URL,
        headers={"User-Agent": USER_AGENT, "Accept": "application/vnd.github+json"},
    )
    with urllib.request.urlopen(req, timeout=15) as resp:
        releases = json.loads(resp.read().decode("utf-8"))
    if not isinstance(releases, list):
        return None
    suffix = ".flatpak" if is_flatpak() else ".tar.gz"
    return parse_latest_release(releases, current_tag, include_prereleases=include_prereleases, asset_suffix=suffix)


def download_and_install_flatpak_update(
    update: ReleaseUpdate,
    on_progress: Callable[[str], None] | None = None,
) -> str:
    if not update.asset_url:
        raise RuntimeError(f"No downloadable Flatpak asset found for {update.tag}.")

    # Stage inside ~/.local/share/psycoopdx which is mounted :create on the host
    # in packaging/flatpak.sh so flatpak-spawn --host can read the downloaded bundle.
    stage_dir = Path.home() / ".local" / "share" / "psycoopdx"
    stage_dir.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix=".psycoopdx-update-", dir=str(stage_dir)) as tmp:
        bundle_path = Path(tmp) / (update.asset_name or f"PsyCoopDX_{update.tag}.flatpak")
        if on_progress:
            on_progress(f"Downloading {update.tag}…")

        req = urllib.request.Request(update.asset_url, headers={"User-Agent": USER_AGENT})
        with urllib.request.urlopen(req, timeout=60) as resp, open(bundle_path, "wb") as out:
            while True:
                chunk = resp.read(128 * 1024)
                if not chunk:
                    break
                out.write(chunk)

        if on_progress:
            on_progress(f"Installing {update.tag} Flatpak…")

        install_args = ["flatpak", "install", "--user", "-y", "--noninteractive", "--reinstall", str(bundle_path)]
        cmd = ["flatpak-spawn", "--host", *install_args] if is_flatpak() else install_args
        proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, check=False)
        if proc.returncode != 0:
            lines = (proc.stdout or "").strip().splitlines()
            raise RuntimeError(lines[-1] if lines else f"flatpak exited {proc.returncode}")

    return update.tag
