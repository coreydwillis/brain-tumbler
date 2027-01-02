"""Validate, export and install Brain Tumbler Lua mod packs locally."""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import re
import stat
import sys
import tempfile
import zipfile

MAX_FILES = 512
MAX_FILE = 4 * 1024 * 1024
MAX_TOTAL = 16 * 1024 * 1024
MAX_MANIFEST = 64 * 1024
MAX_ARCHIVE = 32 * 1024 * 1024
MAX_RUNTIME_MOD = 256 * 1024  # LuaModHost::kMaxModFileBytes
RESERVED = {"con", "prn", "aux", "nul"} | {
    f"{prefix}{n}" for prefix in ("com", "lpt") for n in range(1, 10)
}

LUA_TEMPLATE = '''-- name: {name}
-- description: {description}
-- version: 1.0

hook_chat_command("hello_{lua_id}", "Say hello", function(_arg)
    psy_chat_local("Hello from {name}!")
    return true
end)
'''

MODE_TEMPLATE = '''-- name: {name}
-- description: {description}
-- version: 1.0

local cooldowns = {{}}

register_mode({{
    id = "{lua_id}",
    name = "{name}",
    description = "{description}",
    round_time = 120,
    score_goal = 10,
    min_players = 2,
    on_start = function()
        cooldowns = {{}}
        psy_set_mode_text("Touch other players to score!")
    end,
    on_tick = function(dt)
        for player, remaining in pairs(cooldowns) do
            cooldowns[player] = math.max(0, remaining - dt)
        end
    end,
    on_touch = function(player, _other)
        if (cooldowns[player] or 0) <= 0 then
            psy_add_score(player, 1)
            cooldowns[player] = 1
        end
    end,
    on_end = function()
        cooldowns = {{}}
    end,
}})
'''


class PackError(ValueError):
    pass


def safe_parts(name):
    if not name or any(c in name for c in '<>"|?*:' + chr(92)) or any(ord(c) < 32 for c in name):
        raise PackError(f"Unsafe path: {name!r}")
    parts = name.split("/")
    if any(not part or part in (".", "..") or part.endswith((" ", "."))
           or part.split(".")[0].casefold() in RESERVED for part in parts):
        raise PackError(f"Unsafe path: {name!r}")
    return parts


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise PackError(f"Duplicate manifest key: {key}")
        result[key] = value
    return result


def parse_manifest(data):
    if len(data) > MAX_MANIFEST:
        raise PackError("Manifest is too large")
    try:
        manifest = json.loads(data.decode("utf-8"), object_pairs_hook=unique_object)
    except (UnicodeError, json.JSONDecodeError) as exc:
        raise PackError("Invalid UTF-8 JSON manifest") from exc
    if not isinstance(manifest, dict) or type(manifest.get("formatVersion")) is not int or manifest["formatVersion"] != 1:
        raise PackError("Unsupported pack formatVersion (expected 1)")
    if not isinstance(manifest.get("id"), str) or not re.fullmatch(r"[a-z0-9][a-z0-9_-]{0,63}", manifest["id"]):
        raise PackError("id must contain 1-64 lowercase letters, digits, underscores or hyphens")
    safe_parts(manifest["id"])
    allowed = {"formatVersion", "id", "name", "version", "author", "description", "requires", "incompatible", "clientRequired"}
    if manifest.keys() - allowed:
        raise PackError("Unknown manifest fields: " + ", ".join(sorted(manifest.keys() - allowed)))
    for key in ("name", "version"):
        if not isinstance(manifest.get(key), str) or not manifest[key].strip() or len(manifest[key]) > 128:
            raise PackError(f"Invalid manifest {key}")
    for key in ("author", "description", "requires", "incompatible"):
        if key in manifest and (not isinstance(manifest[key], str) or len(manifest[key]) > 1024):
            raise PackError(f"Invalid manifest {key}")
    if "clientRequired" in manifest and type(manifest["clientRequired"]) is not bool:
        raise PackError("clientRequired must be a boolean")
    return manifest


def check_archive_size(source):
    if hasattr(source, "seek"):
        position = source.tell()
        size = source.seek(0, io.SEEK_END)
        source.seek(position)
    else:
        size = Path(source).stat().st_size
    if size > MAX_ARCHIVE:
        raise PackError("Archive exceeds size limit")


def validate(source):
    """Validate every entry and CRC without extracting anything to disk."""
    try:
        check_archive_size(source)
        with zipfile.ZipFile(source) as archive:
            entries = archive.infolist()
            if len(entries) > MAX_FILES:
                raise PackError("Too many entries")
            paths, explicit, files = {}, set(), {}
            total = 0
            for entry in entries:
                name = entry.orig_filename
                directory = entry.is_dir()
                if directory:
                    name = name[:-1]
                parts = safe_parts(name)
                mode = entry.external_attr >> 16
                kind = stat.S_IFMT(mode)
                if kind not in (0, stat.S_IFDIR if directory else stat.S_IFREG):
                    raise PackError(f"Unsupported file type: {name}")
                if not directory and mode & 0o111:
                    raise PackError(f"Executable permissions are not allowed: {name}")
                if entry.flag_bits & 1 or entry.compress_type not in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED):
                    raise PackError(f"Unsupported encryption or compression: {name}")
                folded = name.casefold()
                if folded in explicit:
                    raise PackError(f"Duplicate entry: {name}")
                explicit.add(folded)
                for i in range(1, len(parts) + 1):
                    path = "/".join(parts[:i])
                    is_dir = i < len(parts) or directory
                    previous = paths.setdefault(path.casefold(), (path, is_dir))
                    if previous != (path, is_dir):
                        raise PackError(f"Conflicting path: {name}")
                if directory:
                    if entry.file_size:
                        raise PackError(f"Nonempty directory: {name}")
                    continue
                if name != "manifest.json" and PurePosixPath(name).suffix.lower() not in (".lua", ".txt", ".md"):
                    raise PackError(f"Unsupported file: {name}")
                total += entry.file_size
                if entry.file_size > MAX_FILE or total > MAX_TOTAL:
                    raise PackError("Pack exceeds size limit")
                with archive.open(entry) as stream:
                    data = stream.read(MAX_FILE + 1)
                if len(data) != entry.file_size or len(data) > MAX_FILE:
                    raise PackError(f"Invalid size: {name}")
                try:
                    data.decode("utf-8")
                except UnicodeError as exc:
                    raise PackError(f"Text file must be UTF-8: {name}") from exc
                if b"\0" in data:
                    raise PackError(f"Text file contains NUL: {name}")
                if name.lower().endswith(".lua") and data.startswith(b"\x1bLua"):
                    raise PackError(f"Lua file must contain source text: {name}")
                files[name] = data
            if "manifest.json" not in files or "main.lua" not in files:
                raise PackError("Pack must contain manifest.json and main.lua at its root")
            return parse_manifest(files["manifest.json"])
    except (zipfile.BadZipFile, NotImplementedError, RuntimeError, OSError) as exc:
        raise PackError(f"Invalid ZIP: {exc}") from exc


def is_link_or_reparse(path):
    return path.is_symlink() or bool(getattr(path.lstat(), "st_file_attributes", 0) & getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0))


def init_project(kind, mod_id, destination):
    """Create a new editable project from the supported starter templates."""
    if kind not in ("lua", "mode"):
        raise PackError("Template must be lua or mode")
    if not isinstance(mod_id, str) or not re.fullmatch(r"[a-z0-9][a-z0-9_-]{0,23}", mod_id):
        raise PackError("Template ID must contain 1-24 lowercase letters, digits, underscores or hyphens")
    safe_parts(mod_id)
    name = mod_id.replace("-", " ").replace("_", " ").title()
    if not name.strip():
        raise PackError("Template name is empty")
    description = "A local Lua mod" if kind == "lua" else "Touch other players to score"
    manifest = {"formatVersion": 1, "id": mod_id, "name": name, "version": "1.0",
                "description": description, "clientRequired": False}
    metadata = (json.dumps(manifest, indent=2) + "\n").encode("utf-8")
    parse_manifest(metadata)
    template = LUA_TEMPLATE if kind == "lua" else MODE_TEMPLATE
    # Keep generated names within runtime limits and separate from built-in modes.
    lua_id = "bt_" + hashlib.sha256(mod_id.encode("ascii")).hexdigest()[:20]
    source = template.format(name=name, description=description, lua_id=lua_id)
    root = Path(destination)
    root.mkdir()  # Never overwrite an existing project.
    written = []
    try:
        for filename, content in (("manifest.json", metadata), ("main.lua", source.encode("utf-8"))):
            path = root / filename
            with path.open("xb") as stream:
                written.append(path)
                stream.write(content)
    except BaseException:
        for path in reversed(written):
            try:
                path.unlink()
            except OSError:
                pass
        try:
            root.rmdir()
        except OSError:
            pass
        raise
    return manifest


def build_project(folder):
    """Build and validate a project in memory without changing the source."""
    root = Path(folder)
    if not root.is_dir() or is_link_or_reparse(root):
        raise PackError("Source must be a directory, not a link")
    buffer = io.BytesIO()
    count, total = 0, 0
    with zipfile.ZipFile(buffer, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        pending = [root]
        while pending:
            current = pending.pop()
            for path in sorted(current.iterdir()):
                if is_link_or_reparse(path):
                    raise PackError(f"Links are not allowed: {path}")
                if path.is_dir():
                    pending.append(path)
                    continue
                if not path.is_file():
                    raise PackError(f"Unsupported file type: {path}")
                count += 1
                size = path.stat().st_size
                total += size
                if count > MAX_FILES or size > MAX_FILE or total > MAX_TOTAL:
                    raise PackError("Pack exceeds size limit")
                archive.writestr(path.relative_to(root).as_posix(), path.read_bytes())
    buffer.seek(0)
    manifest = validate(buffer)
    return buffer.getvalue(), manifest


def pack(folder, destination):
    data, manifest = build_project(folder)
    with Path(destination).open("xb") as out:
        out.write(data)
    return manifest


def install(source, mods_dir):
    """Install a validated pack into the runtime's mods directory without replacing anything."""
    with Path(source).open("rb") as stream:
        data = stream.read(MAX_ARCHIVE + 1)
    return install_data(data, mods_dir)


def check_runtime_pack(data):
    """Check the additional constraints imposed by the current Lua runtime."""
    if len(data) > MAX_ARCHIVE:
        raise PackError("Archive exceeds size limit")
    manifest = validate(io.BytesIO(data))
    if manifest.get("requires") or manifest.get("incompatible") or manifest.get("clientRequired"):
        raise PackError("Packs with requirements, conflicts or client content need compatibility checks before installation")
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        if archive.getinfo("main.lua").file_size > MAX_RUNTIME_MOD:
            raise PackError("main.lua exceeds the runtime's 256 KiB limit")
        for entry in archive.infolist():
            if not entry.is_dir() and entry.filename != "main.lua" and PurePosixPath(entry.filename).suffix.lower() == ".lua":
                raise PackError("Additional Lua files cannot be loaded by the current runtime")
        # Match the runtime's first 24 lines of leading comment headers.
        for line in archive.read("main.lua").decode("utf-8").split("\n")[:24]:
            line = line.lstrip(" \t\r")
            if not line:
                continue
            if not line.startswith("--"):
                break
            key, colon, value = line[2:].lstrip(" \t").partition(":")
            if colon and key.lower() in ("requires", "incompatible") and value.strip():
                raise PackError("Lua compatibility headers need checks before installation")
    return manifest


def validate_project(folder):
    data, _ = build_project(folder)
    return check_runtime_pack(data)


def stage_project(folder, mods_dir):
    """Install a project into an explicitly chosen test mods directory."""
    project = Path(folder).resolve()
    destination = Path(mods_dir).resolve()
    if destination == project or project in destination.parents:
        raise PackError("Test mods directory must be outside the project")
    data, _ = build_project(folder)
    return install_data(data, mods_dir)


def install_data(data, mods_dir):
    manifest = check_runtime_pack(data)

    root = Path(mods_dir)
    root.mkdir(parents=True, exist_ok=True)
    if is_link_or_reparse(root) or not root.is_dir():
        raise PackError("Mods directory must be a directory, not a link")
    mod_id = manifest["id"]
    if any(p.name.casefold() in (mod_id.casefold(), (mod_id + ".lua").casefold()) for p in root.iterdir()):
        raise PackError(f"A mod named {mod_id} already exists")

    target = root / mod_id
    target.mkdir()  # Exclusive creation also protects against simultaneous installs.
    files, directories = [], []
    try:
        with zipfile.ZipFile(io.BytesIO(data)) as archive:
            for entry in archive.infolist():
                if entry.is_dir() or entry.filename == "main.lua":
                    continue
                parts = safe_parts(entry.filename)
                parent = target
                for part in parts[:-1]:
                    parent = parent / part
                    if not parent.exists():
                        parent.mkdir()
                        directories.append(parent)
                    elif is_link_or_reparse(parent) or not parent.is_dir():
                        raise PackError("Unexpected directory in installation")
                path = parent / parts[-1]
                with path.open("xb") as stream:
                    files.append(path)
                    stream.write(archive.read(entry))
            # The runtime discovers main.lua, so publish it only after all other files are ready.
            pending = target / ".main.lua.installing"
            with pending.open("xb") as stream:
                files.append(pending)
                stream.write(archive.read("main.lua"))
            os.replace(pending, target / "main.lua")
    except BaseException:
        for path in reversed(files):
            try:
                path.unlink()
            except OSError:
                pass
        for path in reversed(directories):
            try:
                path.rmdir()
            except OSError:
                pass
        try:
            target.rmdir()
        except OSError:
            pass
        raise
    return manifest


def installed_packs(mods_dir):
    """List recognized packs without following links or loading Lua."""
    root = Path(mods_dir)
    if not root.exists() and not root.is_symlink():
        return []
    if is_link_or_reparse(root) or not root.is_dir():
        raise PackError("Mods directory must be a directory, not a link")
    result = []
    for folder in sorted(root.iterdir()):
        if is_link_or_reparse(folder) or not folder.is_dir():
            continue
        metadata = folder / "manifest.json"
        if not metadata.exists() or is_link_or_reparse(metadata) or not metadata.is_file():
            continue
        try:
            with metadata.open("rb") as stream:
                manifest = parse_manifest(stream.read(MAX_MANIFEST + 1))
        except (OSError, PackError):
            continue
        if manifest["id"] != folder.name:
            continue
        active, disabled = folder / "main.lua", folder / "main.lua.disabled"
        def regular(path):
            return path.exists() and not is_link_or_reparse(path) and path.is_file()
        if regular(active) != regular(disabled):
            result.append((manifest, regular(active)))
    return result


def set_enabled(mods_dir, mod_id, enabled):
    """Toggle a recognized pack by renaming its entry point."""
    if not isinstance(mod_id, str) or not re.fullmatch(r"[a-z0-9][a-z0-9_-]{0,63}", mod_id):
        raise PackError("Invalid pack ID")
    packs = {manifest["id"]: active for manifest, active in installed_packs(mods_dir)}
    if mod_id not in packs:
        raise PackError(f"Pack not found or invalid: {mod_id}")
    if packs[mod_id] == enabled:
        return
    folder = Path(mods_dir) / mod_id
    source = folder / ("main.lua.disabled" if enabled else "main.lua")
    target = folder / ("main.lua" if enabled else "main.lua.disabled")
    if target.exists() or target.is_symlink():
        raise PackError("Pack entry point already exists")
    source.rename(target)


def recognized_pack(mods_dir, mod_id):
    if not isinstance(mod_id, str) or not re.fullmatch(r"[a-z0-9][a-z0-9_-]{0,63}", mod_id):
        raise PackError("Invalid pack ID")
    for manifest, active in installed_packs(mods_dir):
        if manifest["id"] == mod_id:
            return Path(mods_dir) / mod_id, active
    raise PackError(f"Pack not found or invalid: {mod_id}")


def backup_pack(folder, backup_dir):
    """Move the complete pack to a new backup directory on the same filesystem."""
    root = folder.parent.resolve()
    requested = Path(backup_dir)
    if (requested.exists() or requested.is_symlink()) and is_link_or_reparse(requested):
        raise PackError("Backup directory must not be a link")
    backup_root = requested.resolve()
    if backup_root == root or root in backup_root.parents:
        raise PackError("Backup directory must be outside the mods directory")
    backup_root.mkdir(parents=True, exist_ok=True)
    container = Path(tempfile.mkdtemp(prefix=folder.name + "-", dir=backup_root))
    saved = container / folder.name
    try:
        folder.rename(saved)
    except BaseException:
        container.rmdir()
        raise
    return saved


def remove_pack(mods_dir, mod_id, backup_dir):
    folder, _ = recognized_pack(mods_dir, mod_id)
    return backup_pack(folder, backup_dir)


def update_pack(source, mods_dir, backup_dir, *, expected_id=None):
    """Validate and stage an update, retaining the previous pack as a backup."""
    with Path(source).open("rb") as stream:
        data = stream.read(MAX_ARCHIVE + 1)
    manifest = check_runtime_pack(data)
    if expected_id is not None and manifest["id"] != expected_id:
        raise PackError(f"This ZIP updates {manifest['id']}, but you selected {expected_id}")
    folder, active = recognized_pack(mods_dir, manifest["id"])
    root = Path(mods_dir)
    with tempfile.TemporaryDirectory(prefix=".brain-tumbler-stage-", dir=root) as temp:
        install_data(data, temp)
        staged = Path(temp) / manifest["id"]
        if not active:
            (staged / "main.lua").rename(staged / "main.lua.disabled")
        saved = backup_pack(folder, backup_dir)
        try:
            if folder.exists() or folder.is_symlink():
                raise PackError("Pack destination was recreated during update")
            staged.rename(folder)
        except BaseException as exc:
            try:
                if folder.exists() or folder.is_symlink():
                    raise OSError("pack destination already exists")
                saved.rename(folder)
            except OSError as restore_error:
                raise PackError(f"Update failed. Previous pack is at {saved}: {restore_error}") from exc
            try:
                saved.parent.rmdir()
            except OSError:
                pass
            raise
    return manifest, saved


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    check = commands.add_parser("validate")
    check.add_argument("archive", type=Path)
    export = commands.add_parser("pack")
    export.add_argument("folder", type=Path)
    export.add_argument("output", type=Path)
    init = commands.add_parser("init")
    init.add_argument("kind", choices=("lua", "mode"))
    init.add_argument("id")
    init.add_argument("folder", type=Path)
    project_check = commands.add_parser("validate-project")
    project_check.add_argument("folder", type=Path)
    stage = commands.add_parser("stage")
    stage.add_argument("folder", type=Path)
    stage.add_argument("mods_dir", type=Path)
    local = commands.add_parser("install")
    local.add_argument("archive", type=Path)
    local.add_argument("mods_dir", type=Path)
    update = commands.add_parser("update")
    update.add_argument("archive", type=Path)
    update.add_argument("mods_dir", type=Path)
    update.add_argument("backup_dir", type=Path)
    remove = commands.add_parser("remove")
    remove.add_argument("mods_dir", type=Path)
    remove.add_argument("id")
    remove.add_argument("backup_dir", type=Path)
    listing = commands.add_parser("list")
    listing.add_argument("mods_dir", type=Path)
    for command in ("enable", "disable"):
        toggle = commands.add_parser(command)
        toggle.add_argument("mods_dir", type=Path)
        toggle.add_argument("id")
    args = parser.parse_args()
    try:
        if args.command == "list":
            for manifest, active in installed_packs(args.mods_dir):
                print(f"{manifest['id']}  {manifest['name']} {manifest['version']}  {'enabled' if active else 'disabled'}")
            return 0
        if args.command in ("enable", "disable"):
            set_enabled(args.mods_dir, args.id, args.command == "enable")
            print(f"{args.command.capitalize()}: {args.id}")
            return 0
        if args.command == "remove":
            print(f"Removed to backup: {remove_pack(args.mods_dir, args.id, args.backup_dir)}")
            return 0
        if args.command == "update":
            manifest, saved = update_pack(args.archive, args.mods_dir, args.backup_dir)
            print(f"Updated {manifest['id']}. Previous pack: {saved}")
            return 0
        if args.command == "init":
            manifest = init_project(args.kind, args.id, args.folder)
        elif args.command == "validate-project":
            manifest = validate_project(args.folder)
        elif args.command == "stage":
            manifest = stage_project(args.folder, args.mods_dir)
        elif args.command == "validate":
            manifest = validate(args.archive)
        elif args.command == "pack":
            manifest = pack(args.folder, args.output)
        else:
            manifest = install(args.archive, args.mods_dir)
    except (PackError, OSError) as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 1
    action = {"install": "Installed", "init": "Created project", "stage": "Staged"}.get(args.command, "Valid pack")
    print(f"{action}: {manifest['name']} {manifest['version']} ({manifest['id']})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
