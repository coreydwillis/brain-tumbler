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

    def test_lodge_day_and_night_use_the_same_record(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            old = self.record(root)
            new = self.record(root, color=10)
            day, night, record, output = (root / n for n in ("day.ppf", "night.ppf", "record", "copies"))
            day.write_bytes(level_pack([old]))
            night.write_bytes(level_pack([old], languages=False))
            record.write_bytes(new)
            pack.copy_lodge_packs(day, night, record, output)
            self.assertEqual((output / "CALI.ppf").read_bytes(), level_pack([new]))
            self.assertEqual((output / "CALI_NIGHT.ppf").read_bytes(), level_pack([new], languages=False))
            self.assertEqual(day.read_bytes(), level_pack([old]))
            self.assertEqual(night.read_bytes(), level_pack([old], languages=False))

    def test_retarget_reuses_frames_for_an_existing_channel(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            target = "textures/leveltextures/ca_campgrounds/ca_tv_cowboy_00.dds"
            original = self.record(root, target)
            clip_record = self.record(root, color=10)
            expected = self.record(root, target, color=10)
            retargeted = pack.retarget_record(clip_record, target.upper())
            self.assertEqual(retargeted, expected)
            self.assertEqual(pack.retarget_record(clip_record, None), clip_record)
            source, record, output = (root / n for n in ("source.ppf", "record", "out.ppf"))
            source.write_bytes(level_pack([original]))
            record.write_bytes(clip_record)
            pack.copy_pack(source, record, output, target)
            self.assertEqual(output.read_bytes(), level_pack([expected]))
            self.assertEqual(source.read_bytes(), level_pack([original]))
            with self.assertRaises(ValueError):
                pack.retarget_record(clip_record, "textures/../bad.dds")

    def test_lodge_failure_removes_only_new_copies(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            old = self.record(root)
            day, night, record, output = (root / n for n in ("day.ppf", "night.ppf", "record", "copies"))
            day.write_bytes(level_pack([old]))
            night.write_bytes(level_pack([]))
            record.write_bytes(old)
            with self.assertRaisesRegex(ValueError, "different files"):
                pack.copy_lodge_packs(day, day, record, output)
            with self.assertRaisesRegex(ValueError, "does not exist"):
                pack.copy_lodge_packs(day, night, record, output)
            self.assertFalse(output.exists())
            self.assertEqual(day.read_bytes(), level_pack([old]))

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
