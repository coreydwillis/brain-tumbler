"""Replace one texture in a local copy of a Psychonauts PC level pack."""

import argparse
import math
import os
from pathlib import Path
import shutil
import struct

if __package__:
    from .museum_clip import ROOT, texture_name
else:
    from museum_clip import ROOT, texture_name

MAX_RECORD = 256 * 1024 * 1024
GAME_TEXTURE = struct.pack("<5IfiiiI", 1, 1, 0, 1, 1, -1.0, -1, -1, 0, 0x30000)


def read_exact(stream, size):
    data = stream.read(size)
    if len(data) != size:
        raise ValueError("truncated pack or texture record")
    return data


def validate_record(data):
    """Accept the uncompressed animation records produced by museum_clip."""
    if not 42 <= len(data) <= MAX_RECORD or data[:40] != GAME_TEXTURE:
        raise ValueError("unsupported texture record header or size")
    name_size = struct.unpack_from("<H", data, 40)[0]
    end = 42 + name_size
    if not 2 <= name_size <= 255 or end + 28 > len(data) or data[end - 1] != 0:
        raise ValueError("invalid texture record name")
    try:
        name = data[42:end - 1].decode("ascii")
        if texture_name(name) != data[42:end]:
            raise ValueError("texture name must be normalized")
    except UnicodeError as exc:
        raise ValueError("invalid texture name") from exc
    count, frame, loop, start, rate, mode, forward = struct.unpack_from("<IffffiB", data, end)
    if (not 2 <= count <= 256 or not all(math.isfinite(v) for v in (frame, loop, start, rate))
            or not 0 < rate <= 120 or mode != 0 or forward != 1):
        raise ValueError("invalid animation settings")
    pos = end + 28
    dimensions = None
    for _ in range(count):
        if pos + 44 > len(data):
            raise ValueError("truncated texture frame")
        header = struct.unpack_from("<11I", data, pos)
        width, height = header[4:6]
        if (header[:4] != (1, 0, 0, 0x30020) or header[6:] != (1, 1, 0, 0, 0) or not 1 <= width <= 4096
                or not 1 <= height <= 4096 or (dimensions and dimensions != (width, height))):
            raise ValueError("unsupported texture frame")
        dimensions = width, height
        pos += 44 + width * height * 4
        if pos > len(data):
            raise ValueError("truncated texture pixels")
    if pos != len(data):
        raise ValueError("unexpected data after texture frames")
    return name


def retarget_record(data, target):
    """Change only the texture name of a validated animation record."""
    validate_record(data)
    if target is None:
        return data
    name = texture_name(target)
    old_size = struct.unpack_from("<H", data, 40)[0]
    result = data[:40] + struct.pack("<H", len(name)) + name + data[42 + old_size:]
    validate_record(result)
    return result


def texture_location(stream, size, name):
    """Find a unique existing texture, preserving the rest of the pack verbatim."""
    if read_exact(stream, 4) != b"PPAK":
        raise ValueError("expected a PC PPAK level pack")
    read_exact(stream, 4)  # Pack version
    count = struct.unpack("<H", read_exact(stream, 2))[0]
    languages = 0
    while count == 0xffff:
        languages += 1
        if languages > 256:
            raise ValueError("too many language sections")
        read_exact(stream, 2)
        length = struct.unpack("<I", read_exact(stream, 4))[0]
        if stream.tell() + length > size:
            raise ValueError("invalid language section length")
        stream.seek(length, os.SEEK_CUR)
        count = struct.unpack("<H", read_exact(stream, 2))[0]
    found = None
    for _ in range(count):
        if read_exact(stream, 4) != b" XT1":
            raise ValueError("invalid texture section marker")
        length_pos = stream.tell()
        length = struct.unpack("<I", read_exact(stream, 4))[0]
        start = stream.tell()
        end = start + length
        if length < 42 or end > size:
            raise ValueError("invalid texture section length")
        read_exact(stream, 40)
        name_size = struct.unpack("<H", read_exact(stream, 2))[0]
        if name_size > 260 or 42 + name_size > length:
            raise ValueError("invalid texture name length")
        stored = read_exact(stream, name_size)
        if stored.lower() == name.encode("ascii") + bytes([0]):
            if found is not None:
                raise ValueError("texture name occurs more than once")
            found = length_pos, start, end
        stream.seek(end)
    if read_exact(stream, 4) != b"MPAK":
        raise ValueError("invalid model section marker")
    if found is None:
        raise ValueError("texture does not exist in the source pack")
    return found


def copy_pack(source, record, output, target_texture=None):
    """Write a new local pack, replacing an existing texture by its exact name."""
    output = local_output(output)
    with Path(record).open("rb") as stream:
        data = stream.read(MAX_RECORD + 1)
    return copy_pack_data(source, retarget_record(data, target_texture), output)


def local_output(output):
    output = Path(output).resolve()
    if output == ROOT or ROOT in output.parents or any((parent / ".git").exists() for parent in output.parents):
        raise ValueError("output must be outside the repository")
    if output.exists():
        raise ValueError("output already exists")
    return output


def copy_pack_data(source, data, output):
    source, output = map(Path, (source, output))
    output = local_output(output)
    name = validate_record(data)
    created = False
    try:
        with source.open("rb") as original:
            size = os.fstat(original.fileno()).st_size
            length_pos, _, end = texture_location(original, size, name)
            original.seek(0)
            with output.open("xb") as out:
                created = True
                remaining = length_pos
                while remaining:
                    block = read_exact(original, min(remaining, 1024 * 1024))
                    out.write(block)
                    remaining -= len(block)
                out.write(struct.pack("<I", len(data)))
                out.write(data)
                original.seek(end)
                shutil.copyfileobj(original, out)
    except BaseException:
        if created:
            output.unlink(missing_ok=True)
        raise
    return name


def copy_lodge_packs(day, night, record, output, target_texture=None):
    """Prepare matching day and night packs for a disposable game copy."""
    day, night, output = Path(day), Path(night), local_output(output)
    if day.samefile(night):
        raise ValueError("day and night packs must be different files")
    with Path(record).open("rb") as stream:
        data = stream.read(MAX_RECORD + 1)
    data = retarget_record(data, target_texture)
    name = validate_record(data)
    output.mkdir()
    created = []
    try:
        for source, filename in ((day, "CALI.ppf"), (night, "CALI_NIGHT.ppf")):
            target = output / filename
            copy_pack_data(source, data, target)
            created.append(target)
    except BaseException:
        for target in created:
            target.unlink(missing_ok=True)
        try:
            output.rmdir()
        except OSError:
            pass
        raise
    return name


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pack", required=True, type=Path, help="Local PC .ppf source")
    parser.add_argument("--record", required=True, type=Path, help="Prepared animation.texture-record")
    parser.add_argument("--target-texture", help="Replace this existing texture name in the pack")
    outputs = parser.add_mutually_exclusive_group(required=True)
    outputs.add_argument("--output", type=Path, help="New .ppf copy outside the repository")
    outputs.add_argument("--lodge-output", type=Path, help="New directory for day and night pack copies")
    parser.add_argument("--night-pack", type=Path, help="Local night pack for --lodge-output")
    args = parser.parse_args()
    if bool(args.lodge_output) != bool(args.night_pack):
        parser.error("--lodge-output and --night-pack must be used together")
    try:
        if args.lodge_output:
            name = copy_lodge_packs(args.pack, args.night_pack, args.record, args.lodge_output, args.target_texture)
        else:
            name = copy_pack(args.pack, args.record, args.output, args.target_texture)
        print("Replaced:", name)
    except (OSError, ValueError) as exc:
        parser.exit(1, f"error: {exc}\n")


if __name__ == "__main__":
    main()
