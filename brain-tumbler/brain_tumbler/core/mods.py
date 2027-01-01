"""Read and toggle installed version 1 mod packs without loading Lua."""
from dataclasses import dataclass
import json
import os
from pathlib import Path
import re
import stat


@dataclass(frozen=True)
class ModPack:
    id: str
    name: str
    version: str
    author: str
    enabled: bool
    requires: str = ""
    incompatible: str = ""
    client_required: bool = False


def _plain(path: Path, directory: bool = False) -> bool:
    try:
        info = path.lstat()
    except OSError:
        return False
    if getattr(info, "st_file_attributes", 0) & 0x400:
        return False
    return stat.S_ISDIR(info.st_mode) if directory else stat.S_ISREG(info.st_mode)


def _unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("Duplicate manifest key")
        result[key] = value
    return result


def installed_packs(root: Path) -> list[ModPack]:
    if not _plain(root, directory=True):
        return []
    packs = []
    for folder in sorted(root.iterdir()):
        if not re.fullmatch(r"[a-z0-9][a-z0-9_-]{0,63}", folder.name) or not _plain(folder, directory=True):
            continue
        manifest = folder / "manifest.json"
        if not _plain(manifest):
            continue
        try:
            with manifest.open("rb") as stream:
                data = stream.read(65537)
            if len(data) > 65536:
                continue
            info = json.loads(data.decode("utf-8"), object_pairs_hook=_unique_object)
            if not isinstance(info, dict) or type(info.get("formatVersion")) is not int or info["formatVersion"] != 1:
                continue
            if info.keys() - {"formatVersion", "id", "name", "version", "author", "description",
                              "requires", "incompatible", "clientRequired"}:
                continue
            if info.get("id") != folder.name:
                continue
            name, version, author = info.get("name"), info.get("version"), info.get("author", "")
            if (not all(isinstance(s, str) for s in (name, version, author))
                    or len(name) > 128 or len(version) > 128 or len(author) > 1024
                    or not name.strip() or not version.strip()):
                continue
            description = info.get("description", "")
            if not isinstance(description, str) or len(description) > 1024:
                continue
            active = _plain(folder / "main.lua")
            disabled = _plain(folder / "main.lua.disabled")
            if active != disabled:
                requires, incompatible = info.get("requires", ""), info.get("incompatible", "")
                client_required = info.get("clientRequired", False)
                if (not all(isinstance(s, str) and len(s) <= 1024 for s in (requires, incompatible))
                        or type(client_required) is not bool):
                    continue
                packs.append(ModPack(folder.name, name, version, author, active, requires, incompatible, client_required))
        except (OSError, ValueError, UnicodeError):
            continue
    return packs


def set_enabled(root: Path, pack_id: str, enabled: bool) -> None:
    pack = next((p for p in installed_packs(root) if p.id == pack_id), None)
    if pack is None:
        raise ValueError("This mod pack is missing or invalid.")
    if pack.enabled == enabled:
        return
    folder = root / pack.id
    source = folder / ("main.lua.disabled" if enabled else "main.lua")
    target = folder / ("main.lua" if enabled else "main.lua.disabled")
    if os.path.lexists(target):
        raise ValueError("The mod entry point already exists.")
    source.rename(target)


def remove_pack(root: Path, pack_id: str) -> Path:
    """Move a recognized pack to a new sibling backup, preserving local edits."""
    import tempfile

    pack = next((p for p in installed_packs(root) if p.id == pack_id), None)
    if pack is None:
        raise ValueError("This mod pack is missing or invalid.")
    root = Path(os.path.abspath(root))
    if root == root.parent:
        raise ValueError("The mods folder must have a parent folder.")
    backups = root.with_name(root.name + "-backups")
    if os.path.lexists(backups) and not _plain(backups, directory=True):
        raise ValueError("The backup folder must be a regular directory.")
    backups.mkdir(exist_ok=True)
    if not _plain(backups, directory=True):
        raise ValueError("The backup folder must be a regular directory.")
    container = Path(tempfile.mkdtemp(prefix=pack.id + "-", dir=backups))
    saved = container / pack.id
    try:
        (root / pack.id).rename(saved)
    except OSError:
        try:
            container.rmdir()
        except OSError:
            pass
        raise
    return saved
