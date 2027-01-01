"""Check installed-pack discovery and toggling on each available launcher runtime."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from brain_tumbler.core.mods import installed_packs, remove_pack, set_enabled

ROOT = Path(__file__).resolve().parents[1]
CSC = Path(os.environ.get("WINDIR", "")) / "Microsoft.NET/Framework/v4.0.30319/csc.exe"


def fixture(root):
    for name, entry, extra in (
        ("alpha", "main.lua", {}),
        ("beta", "main.lua.disabled", {}),
        ("bad-version", "main.lua", {"formatVersion": 2}),
        ("bad-author", "main.lua", {"author": 42}),
        ("null-author", "main.lua", {"author": None}),
        ("null-requires", "main.lua", {"requires": None}),
        ("null-incompatible", "main.lua", {"incompatible": None}),
        ("null-client", "main.lua", {"clientRequired": None}),
        ("decimal-version", "main.lua", {"formatVersion": 1.0}),
        ("exponent-version", "main.lua", {}),
        ("duplicate-name", "main.lua", {}),
        ("invalid-utf8", "main.lua", {}),
        ("unknown-field", "main.lua", {"extra": "unexpected"}),
        ("null-description", "main.lua", {"description": None}),
        ("bad-id", "main.lua", {"id": "../bad-id"}),
        ("both", "main.lua", {}),
    ):
        folder = root / name
        folder.mkdir(parents=True)
        manifest = dict(formatVersion=1, id=name, name=name.title(), version="1.0", author="Author")
        manifest.update(extra)
        data = json.dumps(manifest)
        if name == "exponent-version":
            data = data.replace('"formatVersion": 1', '"formatVersion": 1e0')
        if name == "duplicate-name":
            data = data.replace('"name":', '"name": "old", "name":')
        if name == "invalid-utf8":
            (folder / "manifest.json").write_bytes(data.encode().replace(b"Author", b"Auth\xffr"))
        else:
            (folder / "manifest.json").write_text(data, encoding="utf-8")
        (folder / entry).write_text("-- test", encoding="utf-8")
        if name == "both":
            (folder / "main.lua.disabled").write_text("-- test", encoding="utf-8")


class ModPacksTests(unittest.TestCase):
    def check_result(self, root, removed=False):
        self.assertTrue((root / "alpha/main.lua.disabled").is_file())
        if not removed:
            self.assertTrue((root / "beta/main.lua").is_file())
        self.assertTrue((root / "both/main.lua").is_file())
        self.assertTrue((root / "both/main.lua.disabled").is_file())

    def check_removal(self, root):
        backups = root.with_name(root.name + "-backups")
        saved = list(backups.glob("*/beta"))
        self.assertEqual(len(saved), 1)
        self.assertEqual((saved[0] / "main.lua").read_text(encoding="utf-8"), "-- test")
        self.assertFalse((root / "beta").exists())
        self.assertTrue((root / "alpha/main.lua.disabled").is_file())

    def test_python(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "mods"
            fixture(root)
            self.assertEqual([(p.id, p.enabled) for p in installed_packs(root)], [("alpha", True), ("beta", False)])
            with self.assertRaises(ValueError):
                set_enabled(root, "../alpha", False)
            set_enabled(root, "alpha", False)
            set_enabled(root, "beta", True)
            self.check_result(root)
            with self.assertRaises(ValueError):
                remove_pack(root, "../alpha")
            saved = remove_pack(root, "beta")
            self.assertTrue(saved.is_dir())
            self.check_removal(root)

    def test_reject_backup_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "mods"
            fixture(root)
            root.with_name("mods-backups").write_text("keep", encoding="utf-8")
            with self.assertRaises(ValueError):
                remove_pack(root, "alpha")
            self.assertTrue((root / "alpha/main.lua").is_file())

    @unittest.skipUnless(os.name == "nt" and CSC.is_file(), "requires Windows C# compiler")
    def test_windows(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "mods"
            fixture(root)
            exe = Path(tmp) / "read.exe"
            subprocess.run([str(CSC), "/nologo", f"/out:{exe}",
                            str(ROOT / "platforms/windows/common/MiniJson.cs"),
                            str(ROOT / "platforms/windows/launcher/ModPacks.cs"),
                            str(ROOT / "tests/native/ReadModPacks.cs")], check=True)
            output = subprocess.check_output([str(exe), str(root)], text=True)
            self.assertEqual(output.splitlines(), ["alpha:1", "beta:0"])
            self.check_result(root, removed=True)
            self.check_removal(root)

    @unittest.skipUnless(os.sys.platform == "darwin" and shutil.which("swiftc"), "requires macOS SwiftUI")
    def test_macos(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "mods"
            fixture(root)
            exe = Path(tmp) / "read"
            subprocess.run(["swiftc", "-o", str(exe), str(ROOT / "platforms/macos/Sources/ModPacks.swift"),
                            str(ROOT / "tests/native/ReadModPacks.swift")], check=True)
            output = subprocess.check_output([str(exe), str(root)], text=True)
            self.assertEqual(output.splitlines(), ["alpha:1", "beta:0"])
            self.check_result(root, removed=True)
            self.check_removal(root)
