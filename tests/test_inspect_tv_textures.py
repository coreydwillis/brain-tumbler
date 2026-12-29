import importlib.util
from pathlib import Path
import struct
import unittest


SPEC = importlib.util.spec_from_file_location(
    "inspect_tv_textures", Path(__file__).resolve().parents[1] / "scripts/inspect_tv_textures.py"
)
inspect_tv = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(inspect_tv)


def texture_record(mode=0):
    name = b"textures\\leveltextures\\test\\ca_tv_test.dds\0"
    animation = struct.pack("<IffffiB3x", 2, 0, 0, 0, 12, mode, 1)
    header = struct.pack("<11I", 1, 9, 0, 0, 4, 4, 3, 0, 0, 0, 0)
    frame = header + bytes(inspect_tv.mip_bytes(9, 4, 4, 3))
    return struct.pack("<H", len(name)) + name + animation + frame * 2


class TextureInspectionTests(unittest.TestCase):
    def test_animated_record(self):
        records = inspect_tv.inspect(texture_record())
        self.assertEqual(len(records), 1)
        self.assertEqual((records[0]["frames"], records[0]["fps"], records[0]["width"],
                          records[0]["height"], records[0]["mips"]), (2, 12, 4, 4, 3))
        self.assertEqual(inspect_tv.mip_bytes(9, 4, 4, 3), 24)

    def test_incomplete_or_unmatched_record(self):
        data = texture_record()
        self.assertEqual(inspect_tv.inspect(data[:-1]), [])
        self.assertEqual(inspect_tv.inspect(data, "other"), [])

    def test_play_mode_bounds(self):
        self.assertEqual(inspect_tv.inspect(texture_record(8))[0]["play_mode"], 8)
        self.assertEqual(inspect_tv.inspect(texture_record(9)), [])
        self.assertEqual(inspect_tv.inspect(texture_record(-1)), [])


if __name__ == "__main__":
    unittest.main()
