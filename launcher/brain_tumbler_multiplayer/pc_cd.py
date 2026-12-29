"""Helpers for working with a user's own 2005 retail PC CD install of Psychonauts.

No game files, patches, or copy-protection bypasses are bundled or downloaded.
"""
from __future__ import annotations

import json
import shutil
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


def _safe_child(root: Path, rel: str) -> Path:
    """Resolve rel inside root and reject absolute or escaping paths."""
    rel_path = Path(rel)
    if rel_path.is_absolute():
        raise ValueError(f"Path must be relative: {rel}")
    resolved_root = root.resolve()
    candidate = (resolved_root / rel_path).resolve()
    if resolved_root not in candidate.parents:
        raise ValueError(f"Path escapes target directory: {rel}")
    return candidate


def _find_case_insensitive(base: Path, rel: str) -> Path | None:
    """Find a relative path inside base matching case-insensitively."""
    cur = base
    for part in Path(rel).parts:
        if not cur.is_dir():
            return None
        match = next((p for p in cur.iterdir() if p.name.lower() == part.lower()), None)
        if match is None:
            return None
        cur = match
    return cur if cur.is_file() else None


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
    dest_root.mkdir(parents=True, exist_ok=True)

    manifest: dict[str, str] = {}
    for rel in PATCH_104_FILES:
        src = _find_case_insensitive(game_dir, rel)
        if src is None:
            continue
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


def restore_unpatched_backup(game_dir: Path, backup_dir: Path) -> list[str]:
    """Verify backup manifest hashes and restore backed-up files into game_dir."""
    manifest_path = backup_dir / "manifest.json"
    if not manifest_path.is_file():
        raise FileNotFoundError(f"Missing backup manifest: {manifest_path}")
    data = json.loads(manifest_path.read_text(encoding="utf-8"))
    files = data.get("files")
    if not isinstance(files, dict) or not files:
        raise ValueError("Backup manifest contains no files.")

    # Verify every file before modifying game_dir.
    verified: list[tuple[str, Path, Path]] = []
    for rel, expected_sha in files.items():
        if not isinstance(rel, str) or not isinstance(expected_sha, str):
            raise ValueError("Invalid entry in backup manifest.")
        src = _safe_child(backup_dir, rel)
        dst = _safe_child(game_dir, rel)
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
    if src.is_symlink():
        raise ValueError("Refusing to copy MajescoLogo.bik through a symlink.")
    with src.open("rb") as f:
        magic = f.read(3)
    if magic != b"BIK":
        raise ValueError("Source MajescoLogo.bik is not a valid Bink video file.")

    dst = _safe_child(target_dir, MAJESCO_LOGO_RELPATH)
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)
    return dst


def remove_majesco_logo(target_dir: Path) -> bool:
    """Remove an optionally copied MajescoLogo.bik from target_dir."""
    found = _find_case_insensitive(target_dir, MAJESCO_LOGO_RELPATH)
    if found is None:
        return False
    found.unlink()
    return True
