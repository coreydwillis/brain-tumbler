"""Inspect animated texture metadata in a locally owned Psychonauts level pack."""

import argparse
import json
import math
from pathlib import Path
import re
import struct


def mip_bytes(fmt, width, height, levels):
    total = 0
    for _ in range(levels):
        if fmt in (9, 10, 11):
            total += max(1, (width + 3) // 4) * max(1, (height + 3) // 4) * (8 if fmt == 9 else 16)
        else:
            total += width * height * {0: 4, 1: 3, 2: 2, 3: 2, 4: 2}[fmt]
        width, height = max(1, width // 2), max(1, height // 2)
    return total


def inspect(data, match="ca_tv_"):
    """Return validated flat animated texture records, without extracting pixels."""
    records = []
    for name in re.finditer(rb"(?i)textures\\[^\x00]{1,240}\.dds\x00", data):
        if name.start() < 2 or struct.unpack_from("<H", data, name.start() - 2)[0] != len(name.group()):
            continue
        path = name.group()[:-1].decode("latin1")
        if match.lower() not in path.lower():
            continue
        pos = name.end()
        if pos + 28 + 44 > len(data):
            continue
        count, frame, loop, start, rate, mode, forward = struct.unpack_from("<IffffiB", data, pos)
        if (not 2 <= count <= 256 or not all(math.isfinite(x) for x in (frame, loop, start, rate))
                or not 0 < rate <= 120 or not 0 <= mode <= 8 or forward not in (0, 1)):
            continue
        pos += 28
        dimensions = None
        for _ in range(count):
            if pos + 44 > len(data):
                break
            header = struct.unpack_from("<11I", data, pos)
            fmt, kind, width, height, levels = header[1], header[2], header[4], header[5], header[6]
            if (fmt not in (0, 1, 2, 3, 4, 9, 10, 11) or kind != 0
                    or not 1 <= width <= 4096 or not 1 <= height <= 4096 or not 1 <= levels <= 13):
                break
            current = (fmt, width, height, levels)
            if dimensions is not None and current != dimensions:
                break
            dimensions = current
            pos += 44 + mip_bytes(fmt, width, height, levels)
            if pos > len(data):
                break
        else:
            fmt, width, height, levels = dimensions
            records.append({"name": path, "frames": count, "fps": rate, "play_mode": mode,
                            "format": fmt, "width": width, "height": height, "mips": levels})
    return records


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pack", required=True, type=Path, help="Local level .ppf file")
    parser.add_argument("--match", default="ca_tv_", help="Texture path substring")
    args = parser.parse_args()
    try:
        print(json.dumps(inspect(args.pack.read_bytes(), args.match), indent=2))
    except OSError as exc:
        parser.exit(1, f"error: {exc}\n")


if __name__ == "__main__":
    main()
