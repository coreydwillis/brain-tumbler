"""Finds newer releases on GitHub. In a Flatpak it installs them too. Windows and macOS have their own updaters."""
from __future__ import annotations

import json
import re
import urllib.parse
import urllib.request
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Any, Callable

from .. import APP_NAME, VERSION
from . import flatpak as own_flatpak

LAUNCHER_REPO = "coreydwillis/brain-tumbler"
RELEASES_URL = f"https://api.github.com/repos/{LAUNCHER_REPO}/releases?per_page=10"
# A release that has files, but none that start like this, isn't the launcher's.
ASSET_PREFIX = "brain_tumbler_"
USER_AGENT = f"BrainTumbler/{VERSION}"

ALLOWED_UPDATE_HOSTS = frozenset(
    {
        "github.com",
        "api.github.com",
        "objects.githubusercontent.com",
        "release-assets.githubusercontent.com",
        "github-releases.githubusercontent.com",
    }
)


def is_flatpak() -> bool:
    return Path("/.flatpak-info").exists()


def is_trusted_github_url(url: str) -> bool:
    """Only permits https:// URLs pointing to official GitHub release hosts."""
    if not url:
        return False
    parsed = urllib.parse.urlparse(url)
    host = (parsed.hostname or "").lower()
    return parsed.scheme == "https" and host in ALLOWED_UPDATE_HOSTS


class _TrustedRedirectHandler(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        if not is_trusted_github_url(newurl):
            raise RuntimeError(f"Blocked untrusted redirect host: {newurl}")
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def _trusted_opener() -> urllib.request.OpenerDirector:
    return urllib.request.build_opener(_TrustedRedirectHandler())


@dataclass
class ReleaseUpdate:
    tag: str
    title: str
    notes: str
    html_url: str
    prerelease: bool = False

    def to_dict(self) -> dict[str, Any]:
        return asdict(self)


def parse_semver_tuple(tag: str) -> tuple[int, int, int, int, int]:
    """Parses tags like 'v0.3.0-alpha.1' or '0.3.0' into a sortable tuple.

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
) -> ReleaseUpdate | None:
    """Returns a ReleaseUpdate if a newer release exists in the GitHub API list."""
    best_update: ReleaseUpdate | None = None
    best_ver = parse_semver_tuple(current_tag)

    for rel in releases:
        if not isinstance(rel, dict) or rel.get("draft"):
            continue
        is_pre = bool(rel.get("prerelease"))
        if is_pre and not include_prereleases:
            continue
        tag = str(rel.get("tag_name") or "").strip()
        ver = parse_semver_tuple(tag)
        if not tag or ver <= best_ver:
            continue

        names = [str(a.get("name") or "").lower() for a in rel.get("assets") or [] if isinstance(a, dict)]
        if names and not any(n.startswith(ASSET_PREFIX) for n in names):
            continue

        html_url = str(rel.get("html_url") or "")
        best_ver = ver
        best_update = ReleaseUpdate(
            tag=tag,
            title=str(rel.get("name") or f"{APP_NAME} {tag}"),
            notes=str(rel.get("body") or "").strip(),
            html_url=html_url if is_trusted_github_url(html_url) else f"https://github.com/{LAUNCHER_REPO}/releases",
            prerelease=is_pre,
        )
    return best_update


def can_self_install() -> bool:
    """Flatpak downloads and checks the update itself. The .deb and Arch packages have nothing that could."""
    return is_flatpak()


def wants_test_versions(cfg: dict[str, Any], current: str = VERSION) -> bool:
    """The player's choice in the menu. Until they make one, only test versions are offered test versions.

    In a Flatpak it's the version that's installed, because test versions are installed separately there.
    """
    if is_flatpak():
        return own_flatpak.branch() == "beta"
    choice = cfg.get("test_versions")
    return choice if isinstance(choice, bool) else "-" in current


def describe_update(update: ReleaseUpdate) -> str:
    kind = " (test version)" if update.prerelease else ""
    return f"{APP_NAME} {update.tag}{kind} is available"


def check_for_update(
    current_tag: str = f"v{VERSION}",
    *,
    include_prereleases: bool | None = None,
) -> ReleaseUpdate | None:
    """Queries GitHub Releases for a newer version of Brain Tumbler."""
    if include_prereleases is None:
        include_prereleases = wants_test_versions({}, current_tag)
    req = urllib.request.Request(
        RELEASES_URL,
        headers={"User-Agent": USER_AGENT, "Accept": "application/vnd.github+json"},
    )
    with _trusted_opener().open(req, timeout=15) as resp:
        releases = json.loads(resp.read(2 * 1024 * 1024).decode("utf-8"))
    if not isinstance(releases, list):
        return None
    return parse_latest_release(releases, current_tag, include_prereleases=include_prereleases)


def install_update(update: ReleaseUpdate, on_progress: Callable[[str], None] | None = None) -> None:
    if not is_flatpak():
        raise RuntimeError("Only the Flatpak can update itself.")
    own_flatpak.install_update(
        lambda done: on_progress(f"Installing {APP_NAME} {update.tag}… {done}%") if on_progress else None)
