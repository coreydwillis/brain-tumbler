"""Exercise the launcher package's shared mod-pack installer offline."""
import io
import json
from pathlib import Path
import tempfile
import unittest
import zipfile

from brain_tumbler.core import mod_pack
from brain_tumbler.core.mods import installed_packs, set_enabled


def make_pack(path, version="1.0", extra=None):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as archive:
        archive.writestr("manifest.json", json.dumps({
            "formatVersion": 1, "id": "sample", "name": "Sample", "version": version,
        }))
        archive.writestr("main.lua", "-- name: Sample\nprint('hello')\n")
        if extra:
            archive.writestr(extra, "unexpected")


class LauncherPackImportTests(unittest.TestCase):
    def test_import_update_preserves_disabled_and_backup(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            mods = root / "mods"
            archive = root / "sample.zip"
            make_pack(archive)
            mod_pack.install(archive, mods)
            set_enabled(mods, "sample", False)
            make_pack(archive, "2.0")
            manifest, backup = mod_pack.update_pack(archive, mods, root / "backups", expected_id="sample")
            self.assertEqual(manifest["version"], "2.0")
            self.assertTrue((backup / "main.lua.disabled").is_file())
            self.assertEqual([(p.version, p.enabled) for p in installed_packs(mods)], [("2.0", False)])

    def test_invalid_archive_does_not_modify_installation(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            mods = root / "mods"
            archive = root / "sample.zip"
            make_pack(archive)
            mod_pack.install(archive, mods)
            make_pack(archive, "2.0", "../escape.txt")
            with self.assertRaises(mod_pack.PackError):
                mod_pack.update_pack(archive, mods, root / "backups", expected_id="sample")
            self.assertEqual([p.version for p in installed_packs(mods)], ["1.0"])
            self.assertFalse((root / "backups").exists())

    def test_update_rejects_wrong_pack(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            archive = root / "sample.zip"
            make_pack(archive)
            mod_pack.install(archive, root / "mods")
            with self.assertRaises(mod_pack.PackError):
                mod_pack.update_pack(archive, root / "mods", root / "backups", expected_id="other")
            self.assertEqual([p.version for p in installed_packs(root / "mods")], ["1.0"])
