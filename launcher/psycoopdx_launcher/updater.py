"""GitHub Release update checker and Flatpak self-updater for psycoopdx (modeled on nebula-gog)."""
from __future__ import annotations

import hashlib
import json
import re
import shutil
import subprocess
import tempfile
import urllib.parse
import urllib.request
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

from . import VERSION
from .core import is_flatpak
from .release_signature import RELEASE_SIGNING_PUBLIC_KEY, signed_sha256

PSYCOOP_REPO = "coreydwillis/brain-tumbler"
RELEASES_URL = f"https://api.github.com/repos/{PSYCOOP_REPO}/releases?per_page=10"
USER_AGENT = f"BrainTumbler/{VERSION} (Linux)"
MAX_UPDATE_BYTES = 256 * 1024 * 1024  # 256 MiB hard cap against disk-exhaustion DoS

ALLOWED_UPDATE_HOSTS = frozenset(
    {
        "github.com",
        "api.github.com",
        "objects.githubusercontent.com",
        "release-assets.githubusercontent.com",
        "github-releases.githubusercontent.com",
    }
)


def is_trusted_github_url(url: str) -> bool:
    """Only permits https:// URLs pointing to official GitHub release hosts."""
    if not url:
        return False
    parsed = urllib.parse.urlparse(url)
    host = (parsed.hostname or "").lower()
    return parsed.scheme == "https" and host in ALLOWED_UPDATE_HOSTS


def safe_asset_filename(name: str, fallback: str) -> str:
    """Rejects path separators, traversal sequences, dotfiles, and non-safe characters."""
    raw = (name or "").strip()
    if not raw or "/" in raw or "\\" in raw or ".." in raw or raw.startswith("."):
        return fallback
    if not re.fullmatch(r"[A-Za-z0-9._-]+", raw):
        return fallback
    return raw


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
    asset_name: str = ""
    asset_url: str = ""
    prerelease: bool = False
    sha256: str = ""
    sums_url: str = ""  # SHA256SUMS, signed by the release workflow
    sig_url: str = ""   # SHA256SUMS.sig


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
    fallback_html = f"https://github.com/{PSYCOOP_REPO}/releases"
    best_rel: ReleaseUpdate | None = None
    best_ver = parse_semver_tuple(current_tag)
    for rel in releases:
        if not isinstance(rel, dict) or rel.get("draft"):
            continue
        is_pre = bool(rel.get("prerelease"))
        if is_pre and not include_prereleases:
            continue
        tag = str(rel.get("tag_name") or "").strip()
        if not tag:
            continue
        ver = parse_semver_tuple(tag)
        if ver <= best_ver:
            continue

        raw_html = str(rel.get("html_url") or "")
        html_url = raw_html if is_trusted_github_url(raw_html) else fallback_html

        # A release with files, but none of this app's, is the other app's.
        names = [str(a.get("name") or "").lower() for a in rel.get("assets") or [] if isinstance(a, dict)]
        if names and not any(n.startswith("psycoopdx") for n in names):
            continue

        asset_name = ""
        asset_url = ""
        asset_sha256 = ""
        sums_url = ""
        sig_url = ""
        for asset in rel.get("assets") or []:
            if not isinstance(asset, dict):
                continue
            name = safe_asset_filename(str(asset.get("name") or ""), "")
            dl = str(asset.get("browser_download_url") or "")
            if not is_trusted_github_url(dl):
                continue
            if name == "SHA256SUMS":
                sums_url = dl
            elif name == "SHA256SUMS.sig":
                sig_url = dl
            # The repository also holds Brain Tumbler's files, which aren't updates for this app.
            elif not asset_name and name.lower().startswith("psycoopdx") and name.lower().endswith(want_suffix):
                asset_name = name
                asset_url = dl
                digest = str(asset.get("digest") or "").strip()
                if digest.lower().startswith("sha256:"):
                    asset_sha256 = digest[7:].strip().lower()

        best_ver = ver
        best_rel = ReleaseUpdate(
            tag=tag,
            title=str(rel.get("name") or f"psycoopdx {tag}"),
            notes=str(rel.get("body") or "").strip(),
            html_url=html_url,
            asset_name=asset_name,
            asset_url=asset_url,
            prerelease=is_pre,
            sha256=asset_sha256,
            sums_url=sums_url,
            sig_url=sig_url,
        )
    return best_rel


def check_for_update(current_tag: str = f"v{VERSION}", include_prereleases: bool = False) -> ReleaseUpdate | None:
    req = urllib.request.Request(
        RELEASES_URL,
        headers={"User-Agent": USER_AGENT, "Accept": "application/vnd.github+json"},
    )
    with _trusted_opener().open(req, timeout=15) as resp:
        releases = json.loads(resp.read(2 * 1024 * 1024).decode("utf-8"))
    if not isinstance(releases, list):
        return None
    suffix = ".flatpak" if is_flatpak() else ".tar.gz"
    return parse_latest_release(releases, current_tag, include_prereleases=include_prereleases, asset_suffix=suffix)


def has_flatpak_host_spawn() -> bool:
    """Returns True when inside Flatpak AND org.freedesktop.Flatpak host-spawn is allowed."""
    if not is_flatpak() or not shutil.which("flatpak-spawn"):
        return False
    try:
        res = subprocess.run(
            ["flatpak-spawn", "--host", "true"],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            timeout=3,
            check=False,
        )
        return res.returncode == 0
    except (OSError, subprocess.SubprocessError):
        return False


def _open_bundle_via_portal(bundle_path: Path) -> bool:
    """Hands a downloaded .flatpak bundle to the desktop Software Center via XDG Desktop Portal (#9)."""
    for opener in ("gio", "xdg-open"):
        exe = shutil.which(opener)
        if not exe:
            continue
        cmd = [exe, "open", str(bundle_path)] if opener == "gio" else [exe, str(bundle_path)]
        try:
            res = subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=10, check=False)
            if res.returncode == 0:
                return True
        except (OSError, subprocess.SubprocessError):
            continue
    return False


def _fetch_small(url: str, limit: int = 64 * 1024) -> bytes:
    if not is_trusted_github_url(url):
        raise RuntimeError("Blocked untrusted update URL.")
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with _trusted_opener().open(req, timeout=30) as resp:
        data = resp.read(limit + 1)
    if len(data) > limit:
        raise RuntimeError("Release file list is too large.")
    return data


def expected_sha256(update: ReleaseUpdate, public_key_b64: str | None = None) -> str:
    """The hash a download must match. With a signing key, it comes from the release's signed
    SHA256SUMS, and an unsigned or wrongly signed release is refused."""
    key = RELEASE_SIGNING_PUBLIC_KEY if public_key_b64 is None else public_key_b64
    if not key:
        if not update.sha256:
            raise RuntimeError(f"{update.tag} has no checksum to verify the download, so it won't be installed.")
        return update.sha256
    if not update.sums_url or not update.sig_url:
        raise RuntimeError(f"{update.tag} has no signed file list, so it won't be installed.")
    try:
        return signed_sha256(_fetch_small(update.sums_url), _fetch_small(update.sig_url, 1024).decode("ascii", "replace"),
                             update.asset_name, key, update.tag)
    except ValueError as exc:
        raise RuntimeError(str(exc)) from exc


def _download_verified_asset(url: str, dst_path: Path, expected_sha256: str) -> None:
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    hasher = hashlib.sha256()
    total = 0
    try:
        with _trusted_opener().open(req, timeout=60) as resp, open(dst_path, "wb") as out:
            while True:
                chunk = resp.read(128 * 1024)
                if not chunk:
                    break
                total += len(chunk)
                if total > MAX_UPDATE_BYTES:
                    raise RuntimeError("Update download exceeded maximum allowed size.")
                hasher.update(chunk)
                out.write(chunk)
        if hasher.hexdigest().lower() != expected_sha256.strip().lower():
            raise RuntimeError("Downloaded update failed SHA-256 verification.")
    except Exception:
        try:
            dst_path.unlink(missing_ok=True)
        except OSError:
            pass
        raise


def download_and_install_flatpak_update(
    update: ReleaseUpdate,
    on_progress: Callable[[str], None] | None = None,
) -> str:
    if not update.asset_url or not is_trusted_github_url(update.asset_url):
        raise RuntimeError(f"No trusted downloadable Flatpak asset found for {update.tag}.")

    # Stage inside ~/.local/share/psycoopdx which is mounted :create on the host
    # in packaging/flatpak.sh so flatpak-spawn --host (or XDG Portal handoff) can read the bundle.
    stage_dir = Path.home() / ".local" / "share" / "psycoopdx"
    stage_dir.mkdir(parents=True, exist_ok=True)

    safe_tag = re.sub(r"[^A-Za-z0-9._-]", "", update.tag) or "latest"
    fname = safe_asset_filename(update.asset_name, f"PsyCoopDX_{safe_tag}.flatpak")

    use_portal_handoff = is_flatpak() and not has_flatpak_host_spawn()
    if use_portal_handoff:
        # Persist the bundle outside a TemporaryDirectory so Bazaar / GNOME Software can read it asynchronously
        bundle_path = stage_dir / fname
        if on_progress:
            on_progress(f"Downloading {update.tag}...")
        _download_verified_asset(update.asset_url, bundle_path, expected_sha256(update))
        if on_progress:
            on_progress(f"Downloaded {update.tag} Flatpak bundle.")
        # Single-file .flatpak bundles opened via xdg-open/Bazaar fail with "already installed"
        # when replacing an existing install; return the staged path so the UI can provide a
        # one-click --reinstall command (or Nebula update).
        return f"MANUAL_INSTALL|{update.tag}|{bundle_path}"

    with tempfile.TemporaryDirectory(prefix=".psycoopdx-update-", dir=str(stage_dir)) as tmp:
        bundle_path = Path(tmp) / fname
        if on_progress:
            on_progress(f"Downloading {update.tag}...")

        _download_verified_asset(update.asset_url, bundle_path, expected_sha256(update))

        if on_progress:
            on_progress(f"Installing {update.tag} Flatpak...")

        install_args = ["flatpak", "install", "--user", "-y", "--noninteractive", "--reinstall", str(bundle_path)]
        cmd = ["flatpak-spawn", "--host", *install_args] if is_flatpak() else install_args
        proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, check=False)
        if proc.returncode != 0:
            lines = (proc.stdout or "").strip().splitlines()
            raise RuntimeError(lines[-1] if lines else f"flatpak exited {proc.returncode}")

    return update.tag


def relaunch_after_update(app_id: str = "io.github.coreydwillis.PsyCoopDX") -> bool:
    """Spawns a host-detached relaunch of the updated Linux launcher.

    Returns True if a relaunch was scheduled (caller may quit cleanly), or False when
    running under a portal-only sandbox handoff where the user finishes installation
    in their Software Center and restarts manually.
    """
    if is_flatpak():
        if not has_flatpak_host_spawn():
            return False
        # Daemonize on the host via nohup & wait for flatpak-spawn to return before quitting the sandbox
        subprocess.run(
            [
                "flatpak-spawn",
                "--host",
                "sh",
                "-c",
                'nohup sh -c \'sleep 2 && exec flatpak run "$1"\' _ "$1" >/dev/null 2>&1 </dev/null &',
                "_",
                app_id,
            ],
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            check=False,
        )
        return True
    else:
        import os
        import sys

        env = os.environ.copy()
        pkg_root = str(Path(__file__).resolve().parent.parent)
        env["PYTHONPATH"] = f"{pkg_root}:{env['PYTHONPATH']}" if env.get("PYTHONPATH") else pkg_root
        subprocess.Popen(
            [sys.executable, "-m", "psycoopdx_launcher"],
            env=env,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            start_new_session=True,
        )
        return True
