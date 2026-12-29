import io
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch

from scripts import museum_clip as clip
from scripts import museum_texture_pack as pack


NAME = "textures/museum/ca_tv_test.dds"


def level_pack(records, languages=True):
    prefix = b"PPAK" + bytes(4)
    if languages:
        prefix += struct.pack("<HHI", 0xffff, 2, 4) + b"lang"
    prefix += struct.pack("<H", len(records))
    return (prefix + b"".join(b" XT1" + struct.pack("<I", len(r)) + r for r in records)
            + b"MPAK" + b"unchanged models, scripts and scene")


class MuseumTexturePackTests(unittest.TestCase):
    def record(self, root, name=NAME, color=0):
        for i in range(2):
            (root / f"frame_{i:06d}.dds").write_bytes(clip.dds_header(2, 2) + bytes([color + i]) * 16)
        clip.pack_texture_record(root, 2, 2, 12, name, 2)
        return (root / "animation.texture-record").read_bytes()

    def test_copy_replaces_only_named_record(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            old = self.record(root)
            other = self.record(root, "textures/museum/other.dds")
            new = self.record(root, color=10)
            source, record, output = root / "source.ppf", root / "new.record", root / "out.ppf"
            original = level_pack([other, old])
            source.write_bytes(original)
            record.write_bytes(new)
            self.assertEqual(pack.copy_pack(source, record, output), NAME.replace("/", chr(92)))
            self.assertEqual(source.read_bytes(), original)
            self.assertEqual(output.read_bytes(), level_pack([other, new]))
            with self.assertRaisesRegex(ValueError, "already exists"):
                pack.copy_pack(source, record, output)

    def test_rejects_missing_duplicate_and_truncated_sections(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            record = self.record(root)
            for data in (level_pack([]), level_pack([record, record]), level_pack([record])[:-40],
                         b"PPAK" + bytes(4) + struct.pack("<H", 1) + b"bad!"):
                with self.subTest(size=len(data)), self.assertRaises(ValueError):
                    pack.texture_location(io.BytesIO(data), len(data), NAME)

    def test_rejects_invalid_record_and_repository_output(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            record = self.record(root)
            for bad in (record[:-1], record + b"extra", b"bad" + record[3:]):
                with self.assertRaises(ValueError):
                    pack.validate_record(bad)
            with self.assertRaisesRegex(ValueError, "outside"):
                pack.copy_pack(root / "source", root / "record", clip.ROOT / "test.ppf")

    def test_failed_copy_leaves_no_output(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            record = self.record(root)
            source, prepared, output = root / "source.ppf", root / "record", root / "out.ppf"
            source.write_bytes(level_pack([]))
            prepared.write_bytes(record)
            with self.assertRaisesRegex(ValueError, "does not exist"):
                pack.copy_pack(source, prepared, output)
            self.assertFalse(output.exists())
            source.write_bytes(level_pack([record]))
            with patch.object(pack.shutil, "copyfileobj", side_effect=OSError("write failed")):
                with self.assertRaisesRegex(OSError, "write failed"):
                    pack.copy_pack(source, prepared, output)
            self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()
