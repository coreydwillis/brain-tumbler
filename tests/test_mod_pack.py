import io
import json
from pathlib import Path
import stat
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import mod_pack as packs


def manifest(**changes):
    result = {"formatVersion": 1, "id": "sample", "name": "Sample", "version": "1.0"}
    result.update(changes)
    return json.dumps(result).encode()


def archive(extra=(), metadata=None, main=b"print('hello')"):
    result = io.BytesIO()
    with zipfile.ZipFile(result, "w", compression=zipfile.ZIP_DEFLATED) as z:
        z.writestr("manifest.json", metadata if metadata is not None else manifest())
        z.writestr("main.lua", main)
        for name, data in extra:
            z.writestr(name, data)
    result.seek(0)
    return result


class ModPackTests(unittest.TestCase):
    def test_valid_and_export(self):
        self.assertEqual(packs.validate(archive([("lib/helper.lua", b"return 1")]))["id"], "sample")
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp) / "source"
            root.mkdir()
            (root / "manifest.json").write_bytes(manifest())
            (root / "main.lua").write_text("return 1", encoding="utf-8")
            target = Path(temp) / "sample.zip"
            packs.pack(root, target)
            self.assertEqual(packs.validate(target)["name"], "Sample")
            with self.assertRaises(FileExistsError):
                packs.pack(root, target)

    def test_source_root_reparse_point_is_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            with patch.object(packs, "is_link_or_reparse", return_value=True):
                with self.assertRaises(packs.PackError):
                    packs.pack(root, root / "out.zip")
            self.assertFalse((root / "out.zip").exists())

    def test_unsafe_and_conflicting_paths(self):
        for name in ("../outside.lua", "/absolute.lua", "C:/file.lua",
                     "aux.lua", "dir./x.lua", "x/../a.lua", "a\x00b.lua", "bad.exe",
                     "MAIN.lua", "main.lua/sub.lua", "bad?.lua", "a|b.lua", 'a"b.lua', "a<b.lua", "a*b.lua"):
            with self.subTest(name=name), self.assertRaises(packs.PackError):
                packs.validate(archive([(name, b"return 1")]))

    def test_backslash_in_raw_zip_name(self):
        raw = archive([("a/b.lua", b"return 1")]).getvalue().replace(b"a/b.lua", b"a\\b.lua")
        with self.assertRaises(packs.PackError):
            packs.validate(io.BytesIO(raw))

    def test_symlink_and_size(self):
        link = zipfile.ZipInfo("link.lua")
        link.create_system = 3
        link.external_attr = (stat.S_IFLNK | 0o777) << 16
        with self.assertRaises(packs.PackError):
            packs.validate(archive([(link, b"main.lua")]))
        with self.assertRaises(packs.PackError):
            packs.validate(archive([("large.lua", b"x" * (packs.MAX_FILE + 1))]))

    def test_executable_and_binary_text(self):
        executable = zipfile.ZipInfo("tool.txt")
        executable.create_system = 3
        executable.external_attr = (stat.S_IFREG | 0o755) << 16
        for name, data in ((executable, b"text"), ("notes.txt", b"\xff"), ("notes.md", b"a\0b")):
            with self.subTest(name=name), self.assertRaises(packs.PackError):
                packs.validate(archive([(name, data)]))

    def test_invalid_manifest_and_source(self):
        for data in (b"{", b'{"formatVersion":1,"formatVersion":1}', manifest(formatVersion=True),
                     manifest(id="../bad"), manifest(clientRequired="yes"), manifest(unknown=1)):
            with self.subTest(data=data), self.assertRaises(packs.PackError):
                packs.validate(archive(metadata=data))
        for source in (b"\x1bLua\x54", b"\xff", b"a\x00b"):
            with self.subTest(source=source), self.assertRaises(packs.PackError):
                packs.validate(archive(main=source))


if __name__ == "__main__":
    unittest.main()
