"""GitHub Releases update checker and cross-platform self-updater for Psychonauts Launcher."""
from __future__ import annotations

import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.parse
import urllib.request
import zipfile
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Any, Callable

from .. import APP_ID, APP_NAME, VERSION
from .settings import current_os

LAUNCHER_REPO = "coreydwillis/brain-tumbler"
RELEASES_URL = f"https://api.github.com/repos/{LAUNCHER_REPO}/releases?per_page=10"
# The repository also holds PsyCoopDX's releases, so only files with these names are updates.
ASSET_PREFIXES = ("brain_tumbler_", "psychonauts_launcher_")
USER_AGENT = f"PsychonautsLauncher/{VERSION}"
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


def is_flatpak() -> bool:
    return Path("/.flatpak-info").exists()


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


def desired_asset_suffix(os_name: str | None = None) -> str:
    plat = os_name or current_os()
    if plat == "macos":
        return ".dmg"
    if plat == "windows":
        return "_windows_setup.exe"
    return ".flatpak"


def parse_latest_release(
    releases: list[dict],
    current_tag: str,
    *,
    include_prereleases: bool = True,
    asset_suffix: str | None = None,
    asset_prefixes: tuple[str, ...] = ASSET_PREFIXES,
    repo: str = LAUNCHER_REPO,
    app_name: str = APP_NAME,
) -> ReleaseUpdate | None:
    """Returns a ReleaseUpdate if a newer release exists in the GitHub API list."""
    want_suffix = (asset_suffix or desired_asset_suffix()).lower()
    fallback_html = f"https://github.com/{repo}/releases"

    best_update: ReleaseUpdate | None = None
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
        if names and not any(n.startswith(asset_prefixes) for n in names):
            continue

        asset_name = ""
        asset_url = ""
        sha256 = ""
        for asset in rel.get("assets") or []:
            if not isinstance(asset, dict):
                continue
            name = safe_asset_filename(str(asset.get("name") or ""), "")
            dl = str(asset.get("browser_download_url") or "")
            if name and name.lower().endswith(want_suffix) and name.lower().startswith(asset_prefixes) and is_trusted_github_url(dl):
                asset_name = name
                asset_url = dl
                digest = re.fullmatch(r"sha256:([0-9a-fA-F]{64})", str(asset.get("digest") or ""))
                sha256 = digest.group(1).lower() if digest else ""
                break

        best_ver = ver
        best_update = ReleaseUpdate(
            tag=tag,
            title=str(rel.get("name") or f"{app_name} {tag}"),
            notes=str(rel.get("body") or "").strip(),
            html_url=html_url,
            asset_name=asset_name,
            asset_url=asset_url,
            prerelease=is_pre,
            sha256=sha256,
        )
    return best_update


def can_self_install(update: ReleaseUpdate, *, os_name: str | None = None, flatpak: bool | None = None) -> bool:
    if not update.asset_url or not is_trusted_github_url(update.asset_url):
        return False
    if not re.fullmatch(r"[0-9a-fA-F]{64}", update.sha256):
        return False
    lower = update.asset_name.lower()
    plat = os_name or current_os()
    in_fp = is_flatpak() if flatpak is None else flatpak
    if plat == "linux":
        return in_fp and lower.endswith(".flatpak")
    if plat == "macos":
        return lower.endswith(".dmg")
    if plat == "windows":
        return lower.endswith(".exe") or lower.endswith(".zip")
    return False


def wants_test_versions(cfg: dict[str, Any], current: str = VERSION) -> bool:
    """The player's choice in the menu. Until they make one, only test versions are offered test versions."""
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


def _safe_extract_zip(zf: zipfile.ZipFile, dest: Path) -> None:
    """Extracts a ZipFile into dest while blocking Zip Slip path traversal."""
    dest_resolved = dest.resolve()
    dest_resolved.mkdir(parents=True, exist_ok=True)
    if sum(info.file_size for info in zf.infolist()) > MAX_UPDATE_BYTES:
        raise RuntimeError("The update is larger than the maximum allowed size when unpacked.")
    for info in zf.infolist():
        target = (dest_resolved / info.filename).resolve()
        if target != dest_resolved and dest_resolved not in target.parents:
            raise RuntimeError(f"Blocked unsafe zip entry path: {info.filename}")
    zf.extractall(dest_resolved)


def _ps_single_quote(value: str) -> str:
    return "'" + value.replace("'", "''") + "'"


def _build_windows_updater_script(extract_root: Path, app_dir: Path) -> str:
    src = _ps_single_quote(str(extract_root))
    dst = _ps_single_quote(str(app_dir))
    exe = _ps_single_quote(str(app_dir / "PsychonautsLauncher.exe"))
    return (
        f"Start-Sleep -Seconds 2; "
        f"Get-ChildItem -LiteralPath {src} -Force | Copy-Item -Destination {dst} -Recurse -Force; "
        f"Start-Process -FilePath {exe}"
    )


def _update_stage_dir() -> Path:
    plat = current_os()
    if plat == "windows":
        base = Path(os.environ.get("LOCALAPPDATA") or Path.home() / "AppData" / "Local")
        d = base / "Psychonauts Launcher" / "updates"
    elif plat == "macos":
        d = Path.home() / "Library" / "Caches" / "Psychonauts Launcher" / "updates"
    else:
        # Mounted :create on host in packaging/flatpak.sh so the Software Center portal can read it
        d = Path.home() / ".local" / "share" / "psychonauts-launcher"
    d.mkdir(parents=True, exist_ok=True)
    return d


def _download_asset(
    update: ReleaseUpdate,
    dest: Path,
    on_progress: Callable[[str], None] | None = None,
    app_name: str = APP_NAME,
) -> None:
    if not update.asset_url or not is_trusted_github_url(update.asset_url):
        raise RuntimeError(f"No trusted downloadable update asset found for {update.tag}.")
    if not re.fullmatch(r"[0-9a-fA-F]{64}", update.sha256):
        raise RuntimeError(f"{update.tag} has no checksum to verify the download, so it won't be installed.")
    if on_progress:
        on_progress(f"Downloading {app_name} {update.tag}…")
    req = urllib.request.Request(update.asset_url, headers={"User-Agent": USER_AGENT})
    total = 0
    digest = hashlib.sha256()
    with _trusted_opener().open(req, timeout=60) as resp, open(dest, "wb") as out:
        while True:
            chunk = resp.read(128 * 1024)
            if not chunk:
                break
            total += len(chunk)
            if total > MAX_UPDATE_BYTES:
                raise RuntimeError("Update download exceeded maximum allowed size.")
            digest.update(chunk)
            out.write(chunk)
    if digest.hexdigest() != update.sha256.lower():
        dest.unlink(missing_ok=True)
        raise RuntimeError("The download doesn't match the file GitHub published, so it wasn't installed.")


def install_update(
    update: ReleaseUpdate,
    on_progress: Callable[[str], None] | None = None,
) -> str:
    """Downloads and installs an update (Linux Flatpak, macOS DMG, or Windows ZIP)."""
    if not update.asset_url or not is_trusted_github_url(update.asset_url):
        raise RuntimeError(f"No trusted downloadable asset found for {update.tag}.")

    stage_dir = _update_stage_dir()
    safe_tag = re.sub(r"[^A-Za-z0-9._-]", "", update.tag) or "latest"
    plat = current_os()
    fallback_name = f"Brain_Tumbler_{safe_tag}{desired_asset_suffix(plat)}"
    fname = safe_asset_filename(update.asset_name, fallback_name)

    with tempfile.TemporaryDirectory(prefix=".psychonauts-launcher-update-", dir=str(stage_dir)) as tmp:
        bundle_path = Path(tmp) / fname
        _download_asset(update, bundle_path, on_progress=on_progress)

        if plat == "linux" and fname.lower().endswith(".flatpak"):
            if is_flatpak():
                # Sandboxed Flatpak: stage the .flatpak bundle and let the UI offer a one-click
                # --reinstall command (Software Centers reject single-file bundles when already installed).
                dest = stage_dir / fname
                shutil.copy2(bundle_path, dest)
                if on_progress:
                    on_progress(f"Downloaded {update.tag} Flatpak bundle.")
                return f"MANUAL_INSTALL|{update.tag}|{dest}"
            if on_progress:
                on_progress(f"Installing {update.tag} Flatpak…")
            install_args = [
                "flatpak",
                "install",
                "--user",
                "-y",
                "--noninteractive",
                "--reinstall",
                str(bundle_path),
            ]
            proc = subprocess.run(install_args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, check=False)
            if proc.returncode != 0:
                lines = (proc.stdout or "").strip().splitlines()
                raise RuntimeError(lines[-1] if lines else f"flatpak exited {proc.returncode}")
            return f"Updated to {APP_NAME} {update.tag}."

        if plat == "macos" and fname.lower().endswith(".dmg"):
            if on_progress:
                on_progress(f"Installing {update.tag}…")
            mnt = Path(tmp) / "mnt"
            mnt.mkdir(parents=True, exist_ok=True)
            attach = subprocess.run(
                ["hdiutil", "attach", "-nobrowse", "-quiet", "-mountpoint", str(mnt), str(bundle_path)],
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
                check=False,
            )
            if attach.returncode != 0:
                raise RuntimeError(f"Could not mount update DMG: {(attach.stdout or '').strip()}")
            try:
                src_app = mnt / f"{APP_NAME}.app"
                if not src_app.is_dir():
                    apps = list(mnt.glob("*.app"))
                    if not apps:
                        raise RuntimeError(f"Update DMG did not contain {APP_NAME}.app.")
                    src_app = apps[0]
                target_app = Path(
                    os.environ.get("PSYCHONAUTS_LAUNCHER_APP_BUNDLE") or f"/Applications/{APP_NAME}.app"
                )
                staged_app = target_app.parent / f".{target_app.name}.new"
                if staged_app.exists():
                    shutil.rmtree(staged_app, ignore_errors=True)
                cp = subprocess.run(
                    ["ditto", str(src_app), str(staged_app)],
                    stdout=subprocess.PIPE,
                    stderr=subprocess.STDOUT,
                    text=True,
                    check=False,
                )
                if cp.returncode != 0:
                    raise RuntimeError(f"Could not copy updated app: {(cp.stdout or '').strip()}")
                backup_app = target_app.parent / f".{target_app.name}.old"
                if backup_app.exists():
                    shutil.rmtree(backup_app, ignore_errors=True)
                moved_old = False
                if target_app.exists():
                    target_app.rename(backup_app)
                    moved_old = True
                try:
                    staged_app.rename(target_app)
                except OSError:
                    if moved_old and backup_app.exists() and not target_app.exists():
                        try:
                            backup_app.rename(target_app)
                        except OSError:
                            pass
                    raise
                if backup_app.exists():
                    shutil.rmtree(backup_app, ignore_errors=True)
            finally:
                subprocess.run(["hdiutil", "detach", "-quiet", str(mnt)], check=False)
            return f"Updated to {APP_NAME} {update.tag}. Restarting…"

        if plat == "windows" and fname.lower().endswith(".exe"):
            dest_exe = stage_dir / fname
            shutil.copy2(bundle_path, dest_exe)
            app_dir = os.environ.get("PSYCHONAUTS_LAUNCHER_APP_DIR", "").strip()
            cmd = [str(dest_exe), "/install", "/open", "/keepshortcuts", f"/waitpid={os.getpid()}"]
            if app_dir and Path(app_dir).is_dir():
                cmd.append(f'/dir={app_dir}')
            subprocess.Popen(cmd, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            return f"Updating to {APP_NAME} {update.tag}. Restarting..."

        if plat == "windows" and fname.lower().endswith(".zip"):
            if on_progress:
                on_progress(f"Extracting {update.tag}…")
            extract_root = stage_dir / f"PsychonautsLauncher-Update-{safe_tag}"
            if extract_root.exists():
                shutil.rmtree(extract_root, ignore_errors=True)
            with zipfile.ZipFile(bundle_path, "r") as zf:
                _safe_extract_zip(zf, extract_root)
            app_dir = os.environ.get("PSYCHONAUTS_LAUNCHER_APP_DIR", "").strip()
            if app_dir and Path(app_dir).is_dir():
                ps_script = _build_windows_updater_script(extract_root, Path(app_dir))
                subprocess.Popen(
                    ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", ps_script],
                    creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
                )
                return f"Updating to {APP_NAME} {update.tag}. Restarting…"
            return f"Extracted {APP_NAME} {update.tag} to {extract_root}."

    raise RuntimeError("Automatic self-update is not supported for this install type.")


def relaunch_after_update(app_id: str = APP_ID) -> bool:
    """Spawns a detached relaunch of the updated Linux launcher when not sandboxed in Flatpak."""
    if is_flatpak():
        # Sandboxed Flatpak hands updates to the desktop Software Center via XDG Portal; do not force-quit
        return False
    subprocess.Popen(
        [sys.executable, "-m", "psychonauts_launcher"],
        stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        start_new_session=True,
    )
    return True
