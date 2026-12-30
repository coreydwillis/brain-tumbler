"""Helpers for working with a user's own 2005 retail PC CD install of Psychonauts.

No game files, patches, or copy-protection bypasses are bundled or downloaded.
"""
from __future__ import annotations

import json
import shutil
import stat
import subprocess
import sys
import tempfile
from pathlib import Path

from . import core

MAJESCO_LOGO_RELPATH = "WorkResource/cutscenes/prerendered/MajescoLogo.bik"
MAJESCO_LOGO_SIZE = 3_113_892
DEFAULT_BACKUP_DIR_NAME = "brain_tumbler_backup_unpatched"

# Exact 38 files updated when applying official Psychonauts-v104-comprehensive.exe
# over the unpatched 2005 PC CD install (verified in docs/pc-cd-comparison.md).
PATCH_104_FILES: tuple[str, ...] = (
    "Psychonauts.exe",
    "ReadMe.txt",
    "WorkResource/Fonts/RazNotebook_lin.dff",
    "WorkResource/Fonts/RazNotebook_swz.dff",
    "WorkResource/Fonts/Tahoma_lin.dff",
    "WorkResource/Fonts/Tahoma_swz.dff",
    "WorkResource/Fonts/bagel_lin.dff",
    "WorkResource/Fonts/bagel_swz.dff",
    "WorkResource/Localization/English/AS_StringTable.lub",
    "WorkResource/Localization/English/AS_StringTablePC.lub",
    "WorkResource/Localization/English/BB_StringTable.lub",
    "WorkResource/Localization/English/BB_StringTablePC.lub",
    "WorkResource/Localization/English/BV_StringTable.lub",
    "WorkResource/Localization/English/BV_StringTablePC.lub",
    "WorkResource/Localization/English/CA_StringTable.lub",
    "WorkResource/Localization/English/CA_StringTablePC.lub",
    "WorkResource/Localization/English/GLOBAL_StringTable.lub",
    "WorkResource/Localization/English/GLOBAL_StringTablePC.lub",
    "WorkResource/Localization/English/LL_StringTable.lub",
    "WorkResource/Localization/English/LL_StringTablePC.lub",
    "WorkResource/Localization/English/LO_StringTable.lub",
    "WorkResource/Localization/English/LO_StringTablePC.lub",
    "WorkResource/Localization/English/MC_StringTable.lub",
    "WorkResource/Localization/English/MC_StringTablePC.lub",
    "WorkResource/Localization/English/MI_StringTable.lub",
    "WorkResource/Localization/English/MI_StringTablePC.lub",
    "WorkResource/Localization/English/MM_StringTable.lub",
    "WorkResource/Localization/English/MM_StringTablePC.lub",
    "WorkResource/Localization/English/NI_StringTable.lub",
    "WorkResource/Localization/English/NI_StringTablePC.lub",
    "WorkResource/Localization/English/SA_StringTable.lub",
    "WorkResource/Localization/English/SA_StringTablePC.lub",
    "WorkResource/Localization/English/TH_StringTable.lub",
    "WorkResource/Localization/English/TH_StringTablePC.lub",
    "WorkResource/Localization/English/WW_StringTable.lub",
    "WorkResource/Localization/English/WW_StringTablePC.lub",
    "WorkResource/Scripts/packfile/common.lpf",
    "WorkResource/Textures/Icons/UI_Icons/IconPrefsPC.ini",
)


def _is_link_or_reparse(path: Path) -> bool:
    """Detect links and Windows reparse points, including directory junctions."""
    try:
        info = path.lstat()
    except FileNotFoundError:
        return False
    return (stat.S_ISLNK(info.st_mode)
            or bool(getattr(info, "st_file_attributes", 0)
                    & getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0)))


def _reject_link_components(path: Path) -> None:
    absolute = path.absolute()
    for component in (*reversed(absolute.parents), absolute):
        if _is_link_or_reparse(component):
            raise ValueError(f"Refusing to follow symlink or reparse point: {component}")


def _safe_child(root: Path, rel: str) -> Path:
    """Resolve rel inside root and reject absolute, escaping, or symlinked paths."""
    _reject_link_components(root)
    rel_path = Path(rel)
    if rel_path.is_absolute():
        raise ValueError(f"Path must be relative: {rel}")
    resolved_root = root.resolve()
    cur = root
    for part in rel_path.parts:
        if part in ("", "."):
            continue
        if part == "..":
            raise ValueError(f"Path escapes target directory: {rel}")
        cur = cur / part
        if _is_link_or_reparse(cur):
            raise ValueError(f"Refusing to follow symlink or reparse point: {cur}")
    candidate = cur.resolve()
    if resolved_root not in candidate.parents:
        raise ValueError(f"Path escapes target directory: {rel}")
    return candidate


def _require_writable_file(path: Path) -> None:
    """Reject existing destinations that could redirect a copy via a hard link."""
    try:
        info = path.lstat()
    except FileNotFoundError:
        return
    if not stat.S_ISREG(info.st_mode) or info.st_nlink > 1:
        raise ValueError(f"Restore destination must be a regular, unlinked file: {path}")


def _find_case_insensitive(base: Path, rel: str) -> Path | None:
    """Find a relative path inside base matching case-insensitively, rejecting symlinks."""
    resolved_base = base.resolve()
    cur = base
    for part in Path(rel).parts:
        if not cur.is_dir() or _is_link_or_reparse(cur):
            return None
        match = next((p for p in cur.iterdir() if p.name.lower() == part.lower()), None)
        if match is None:
            return None
        if _is_link_or_reparse(match):
            raise ValueError(f"Refusing to follow symlink or reparse point: {match}")
        cur = match
    if not cur.is_file():
        return None
    if resolved_base not in cur.resolve().parents:
        raise ValueError(f"Path escapes target directory: {rel}")
    return cur


def _case_insensitive_child(root: Path, rel: str) -> Path:
    """Resolve existing spelling for a destination, including missing files."""
    _safe_child(root, rel)
    cur = root
    for part in Path(rel).parts:
        if cur.exists():
            if not cur.is_dir():
                raise ValueError(f"Expected a directory: {cur}")
            matches = [p for p in cur.iterdir() if p.name.casefold() == part.casefold()]
            if len(matches) > 1:
                raise ValueError(f"Ambiguous path component {part} in {cur}")
            cur = matches[0] if matches else cur / part
        else:
            cur = cur / part
        if _is_link_or_reparse(cur):
            raise ValueError(f"Refusing to follow symlink or reparse point: {cur}")
    return _safe_child(root, str(cur.relative_to(root)))


def backup_for_patch_104(
    game_dir: Path,
    patch_installer: Path,
    backup_dir: Path | None = None,
) -> Path:
    """Verify an unpatched CD install and official 1.04 installer, then back up affected files.

    Refuses to overwrite an existing non-empty backup directory so the original clean
    files cannot be lost by running the backup twice after patching.
    """
    if core.detect_windows_exe_variant(game_dir) != "cd_unpatched":
        raise ValueError("Expected an unpatched 2005 PC CD Psychonauts.exe in game_dir.")
    if not core.is_official_patch_104(patch_installer):
        raise ValueError("patch_installer does not match the verified official v1.04 patch SHA-256.")

    dest_root = backup_dir if backup_dir is not None else (game_dir / DEFAULT_BACKUP_DIR_NAME)
    if dest_root.exists() and any(dest_root.iterdir()):
        raise FileExistsError(f"Backup directory is not empty: {dest_root}")

    sources: list[tuple[str, Path]] = []
    for rel in PATCH_104_FILES:
        src = _find_case_insensitive(game_dir, rel)
        if src is None:
            raise FileNotFoundError(f"Expected patch 1.04 target missing from game_dir: {rel}")
        sources.append((rel, src))

    _reject_link_components(dest_root)
    dest_root.mkdir(parents=True, exist_ok=True)
    manifest: dict[str, str] = {}
    for rel, src in sources:
        dst = _safe_child(dest_root, rel)
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
        digest = core._sha256_file(dst)
        if digest is None:
            raise OSError(f"Failed to hash backed-up file: {dst}")
        manifest[rel] = digest

    (dest_root / "manifest.json").write_text(
        json.dumps(
            {
                "source_exe_sha256": core.PC_CD_UNPATCHED_EXE_SHA256,
                "patch_installer_sha256": core.OFFICIAL_PATCH_104_SHA256,
                "files": manifest,
            },
            indent=2,
            sort_keys=True,
        )
        + "\n",
        encoding="utf-8",
    )
    return dest_root


def apply_patch_104(
    game_dir: Path,
    patch_installer: Path,
    backup_dir: Path | None = None,
) -> Path:
    """Back up the CD files and run the verified official Windows patch wizard.

    The wizard controls its destination. Select game_dir in the wizard.
    A failed or cancelled installation leaves the backup available for recovery.
    """
    if sys.platform != "win32":
        raise ValueError("The official patch installer requires Windows.")
    game_dir = game_dir.resolve()
    patch_installer = patch_installer.absolute()
    backup = backup_for_patch_104(game_dir, patch_installer, backup_dir)
    # Verify the private copy that will actually be executed.
    with tempfile.TemporaryDirectory(prefix="brain-tumbler-patch-") as temp:
        executable = Path(temp) / patch_installer.name
        shutil.copyfile(patch_installer, executable)
        if not core.is_official_patch_104(executable):
            raise ValueError(f"Patch verification failed. Backup is at {backup}.")
        print(f"Backup created: {backup}", flush=True)
        print(f"Select this game directory in the patch wizard: {game_dir}", flush=True)
        result = subprocess.run([str(executable)], cwd=game_dir, check=False)
    if result.returncode != 0:
        raise ValueError(f"Patch installer exited with code {result.returncode}. Backup is at {backup}.")
    if core.detect_windows_exe_variant(game_dir) != "cd_104":
        raise ValueError(f"Patch 1.04 was not detected in the selected game directory. Backup is at {backup}.")
    return backup


def restore_unpatched_backup(game_dir: Path, backup_dir: Path, *, allow_damaged: bool = False) -> list[str]:
    """Verify backup manifest hashes and restore backed-up files into game_dir."""
    _reject_link_components(game_dir)
    _reject_link_components(backup_dir)
    if not game_dir.is_dir():
        raise FileNotFoundError(f"Missing game directory: {game_dir}")
    if game_dir.resolve() == backup_dir.resolve():
        raise ValueError("Game and backup directories must differ.")
    manifest_path = _safe_child(backup_dir, "manifest.json")
    if not manifest_path.is_file():
        raise FileNotFoundError(f"Missing backup manifest: {manifest_path}")
    data = json.loads(manifest_path.read_text(encoding="utf-8"))
    if not isinstance(data, dict):
        raise ValueError("Invalid backup manifest.")
    if (data.get("source_exe_sha256") != core.PC_CD_UNPATCHED_EXE_SHA256
            or data.get("patch_installer_sha256") != core.OFFICIAL_PATCH_104_SHA256):
        raise ValueError("Backup manifest does not identify the verified PC CD and patch.")
    files = data.get("files")
    if not isinstance(files, dict) or set(files) != set(PATCH_104_FILES):
        raise ValueError("Backup manifest must contain exactly the patch 1.04 file set.")
    if files["Psychonauts.exe"] != core.PC_CD_UNPATCHED_EXE_SHA256:
        raise ValueError("Backup manifest has an unexpected executable hash.")
    variant = core.detect_windows_exe_variant(game_dir)
    if variant not in ("cd_104", "cd_unpatched"):
        if (not allow_damaged or variant
                or _find_case_insensitive(game_dir, "steam_api.dll") is not None
                or _find_case_insensitive(game_dir, "WorkResource/Scripts/packfile/common.lpf") is None):
            raise ValueError("Restore requires a verified PC CD installation or an explicitly selected damaged install.")

    # Verify every file before modifying game_dir.
    verified: list[tuple[str, Path, Path]] = []
    for rel, expected_sha in files.items():
        if (not isinstance(expected_sha, str) or len(expected_sha) != 64
                or any(c not in "0123456789abcdef" for c in expected_sha)):
            raise ValueError("Invalid entry in backup manifest.")
        src = _safe_child(backup_dir, rel)
        dst = _case_insensitive_child(game_dir, rel)
        _require_writable_file(dst)
        if not src.is_file():
            raise FileNotFoundError(f"Backed-up file missing: {src}")
        if core._sha256_file(src) != expected_sha:
            raise ValueError(f"Backup hash mismatch for {rel}")
        verified.append((rel, src, dst))

    restored: list[str] = []
    for rel, src, dst in verified:
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
        restored.append(rel)
    return restored


def install_majesco_logo(cd_dir: Path, target_dir: Path) -> Path:
    """Copy MajescoLogo.bik from a user's owned PC CD install into target_dir."""
    src = _find_case_insensitive(cd_dir, MAJESCO_LOGO_RELPATH)
    if src is None:
        raise FileNotFoundError(f"Could not find {MAJESCO_LOGO_RELPATH} in {cd_dir}")
    with src.open("rb") as f:
        magic = f.read(4)
    if magic != b"BIKi":
        raise ValueError("Source MajescoLogo.bik is not a valid Bink 1 (BIKi) video file.")

    dst = _safe_child(target_dir, MAJESCO_LOGO_RELPATH)
    _require_writable_file(dst)
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)
    return dst


def remove_majesco_logo(target_dir: Path) -> bool:
    """Remove an optionally copied MajescoLogo.bik from target_dir."""
    found = _find_case_insensitive(target_dir, MAJESCO_LOGO_RELPATH)
    if found is None:
        return False
    _safe_child(target_dir, str(found.relative_to(target_dir)))
    found.unlink()
    return True


def status_summary(game_dir: Path) -> dict[str, object]:
    """Return a structured read-only summary for a Psychonauts install folder."""
    edition = core.detect_install_edition(game_dir)
    variant = core.detect_windows_exe_variant(game_dir)
    backup_manifest = game_dir / DEFAULT_BACKUP_DIR_NAME / "manifest.json"
    return {
        "edition": edition,
        "variant": variant,
        "needs_patch_104": variant == "cd_unpatched",
        "has_majesco_logo": _find_case_insensitive(game_dir, MAJESCO_LOGO_RELPATH) is not None,
        "has_backup": backup_manifest.is_file(),
    }


def main(argv: list[str] | None = None) -> int:
    """CLI helper for checking a 2005 PC CD install, backups, and optional extras."""
    import argparse

    ap = argparse.ArgumentParser(
        prog="python -m brain_tumbler_multiplayer.pc_cd",
        description="Manage a user's own 2005 PC CD Psychonauts install (read-only checks, patch 1.04 backup/restore, MajescoLogo.bik).",
    )
    sub = ap.add_subparsers(dest="cmd", required=True)

    p_check = sub.add_parser("check", help="Identify a Psychonauts install and PC CD patch state.")
    p_check.add_argument("game_dir", type=Path)

    p_backup = sub.add_parser("backup", help="Back up the 38 files updated by official patch 1.04.")
    p_backup.add_argument("game_dir", type=Path)
    p_backup.add_argument("patch_installer", type=Path)
    p_backup.add_argument("--out", type=Path, default=None, help="Backup folder (default: <game_dir>/brain_tumbler_backup_unpatched).")

    p_apply = sub.add_parser("apply", help="Back up the CD files and run the verified official patch wizard on Windows.")
    p_apply.add_argument("game_dir", type=Path)
    p_apply.add_argument("patch_installer", type=Path)
    p_apply.add_argument("--out", type=Path, default=None, help="Backup folder (default: <game_dir>/brain_tumbler_backup_unpatched).")

    p_restore = sub.add_parser("restore", help="Restore a verified unpatched PC CD backup.")
    p_restore.add_argument("game_dir", type=Path)
    p_restore.add_argument("backup_dir", type=Path)
    p_restore.add_argument("--allow-damaged", action="store_true",
                           help="Allow an unrecognized executable after a failed CD patch.")

    p_logo = sub.add_parser("install-logo", help="Copy MajescoLogo.bik from an owned CD install into target_dir.")
    p_logo.add_argument("cd_dir", type=Path)
    p_logo.add_argument("target_dir", type=Path)

    p_rm_logo = sub.add_parser("remove-logo", help="Remove MajescoLogo.bik from target_dir.")
    p_rm_logo.add_argument("target_dir", type=Path)

    args = ap.parse_args(argv)
    try:
        if args.cmd == "check":
            info = status_summary(args.game_dir)
            if not info["edition"]:
                print("No Psychonauts installation found.")
                return 1
            print(f"Edition: {info['edition']}")
            if info["needs_patch_104"]:
                print("Patch 1.04 is not installed. Back up before applying official Psychonauts-v104-comprehensive.exe.")
            elif info["variant"] == "cd_104":
                print("Official patch 1.04 is installed.")
            print(f"MajescoLogo.bik: {'present' if info['has_majesco_logo'] else 'absent'}")
            print(f"Unpatched backup: {'present' if info['has_backup'] else 'absent'}")
            return 0
        if args.cmd == "backup":
            dest = backup_for_patch_104(args.game_dir, args.patch_installer, args.out)
            print(f"Backup created: {dest}")
            return 0
        if args.cmd == "apply":
            dest = apply_patch_104(args.game_dir, args.patch_installer, args.out)
            print(f"Patch 1.04 detected. Backup: {dest}")
            return 0
        if args.cmd == "restore":
            restored = restore_unpatched_backup(args.game_dir, args.backup_dir, allow_damaged=args.allow_damaged)
            print(f"Restored {len(restored)} files.")
            return 0
        if args.cmd == "install-logo":
            dst = install_majesco_logo(args.cd_dir, args.target_dir)
            print(f"Installed: {dst}")
            return 0
        if args.cmd == "remove-logo":
            removed = remove_majesco_logo(args.target_dir)
            print("Removed MajescoLogo.bik." if removed else "MajescoLogo.bik was not present.")
            return 0
    except (ValueError, FileNotFoundError, FileExistsError, OSError) as exc:
        print(f"Error: {exc}")
        return 1
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
