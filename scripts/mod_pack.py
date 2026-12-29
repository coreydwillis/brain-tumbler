"""Validate and export Brain Tumbler Lua mod packs without installing them."""
import argparse
import io
import json
from pathlib import Path, PurePosixPath
import re
import stat
import sys
import zipfile

MAX_FILES = 512
MAX_FILE = 4 * 1024 * 1024
MAX_TOTAL = 16 * 1024 * 1024
MAX_MANIFEST = 64 * 1024
MAX_ARCHIVE = 32 * 1024 * 1024
RESERVED = {"con", "prn", "aux", "nul"} | {
    f"{prefix}{n}" for prefix in ("com", "lpt") for n in range(1, 10)
}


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


def pack(folder, destination):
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
    with Path(destination).open("xb") as out:
        out.write(buffer.getvalue())
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    check = commands.add_parser("validate")
    check.add_argument("archive", type=Path)
    export = commands.add_parser("pack")
    export.add_argument("folder", type=Path)
    export.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        manifest = validate(args.archive) if args.command == "validate" else pack(args.folder, args.output)
    except (PackError, OSError) as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 1
    print(f"Valid pack: {manifest['name']} {manifest['version']} ({manifest['id']})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
