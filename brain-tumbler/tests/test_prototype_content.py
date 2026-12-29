"""Xbox prototype reader and experimental port, using synthetic disc and PC packs."""
from __future__ import annotations

import os
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.test_cut_levels import pack, u32

ROOT = Path(__file__).resolve().parents[1]
SECTOR = 2048


def word(n: int) -> bytes:
    return struct.pack("<H", n)


def xbox_pack(version: int, files: bool = True, model_name: str = "props\\test.plb") -> bytes:
    script = b"ca.TEST\0"
    bytecode = bytes.fromhex("1b 4c 75 61 40 01 04 04 02 10 06 05 04") + b"script"
    model = b"CYSP" + u32(0x13D, 0, 0) + b"model"
    name = model_name.encode() + b"\0"
    return (b"PPAK" + bytes(48) + b"MPAK" + word(1) + word(len(name)) + name + word(3) + u32(len(model)) + model
            + word(1) + word(len(script)) + script + u32(len(bytecode)) + bytecode
            + (word(1) + u32(4) + b"file" if files else b"")
            + b"CYSP" + u32(version, 0, 0) + b"scene")


def xbox_disc(version: int, second_version: int | None = None, gallery: bool = False) -> bytes:
    """Three XDVDFS directories and two level packs, with sector-aligned data."""
    image = bytearray(40 * SECTOR)
    image[0x10000:0x1001C] = b"MICROSOFT*XBOX*MEDIA" + u32(33, SECTOR)

    def node(name: str, sector: int, size: int, flags: int, right: int = 0) -> bytes:
        data = name.encode()
        return struct.pack("<HHIIBB", 0, right, sector, size, flags, len(data)) + data

    def sector(n: int, data: bytes) -> None:
        image[n * SECTOR:n * SECTOR + len(data)] = data

    if second_version is None:
        second_version = version
    sector(33, node("workresource", 34, SECTOR, 16))
    sector(34, node("LevelPackFiles", 35, SECTOR, 16))
    names = [("CALI", "props\\test.plb"), ("CABU", "props\\test.plb")]
    if gallery:
        names += [("WWMA", "globalmodels\\objects\\heldobjects\\bv_vault_reel.plb"),
                  ("MCBB", "levels\\mc_meatcircus\\props\\phase2flaps.plb")]
    entries = b""
    for i, (name, model) in enumerate(names):
        scene_version = second_version if name == "CABU" else version
        data = xbox_pack(scene_version, scene_version >= 0x13D, model)
        entry = node(name + ".ppf", 36 + i, len(data), 0, (i + 1) * 8 if i + 1 < len(names) else 0)
        entries += entry.ljust(32, b"\0")
        sector(36 + i, data)
    sector(35, entries)
    return bytes(image)


def owned_actionland(packs: Path) -> None:
    def record(name: str, data: bytes) -> str:
        checksum = 14695981039346656037
        for c in data:
            checksum = ((checksum ^ c) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
        return f"{name}\t{len(data)}\t{checksum:#x}\n"

    ppf, apf = pack([]), b"audio"
    (packs / "ACTIONLAND.ppf").write_bytes(ppf)
    (packs / "ACTIONLAND.apf").write_bytes(apf)
    (packs / "brain-tumbler-cut-content.txt").write_bytes(
        ("Brain Tumbler cut content v1\n" + record("ACTIONLAND.ppf", ppf) + record("ACTIONLAND.apf", apf)).encode())


class PrototypeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        built = os.environ.get("CUT_LEVELS")
        if built:
            cls.tool = Path(built).resolve()
            return
        compiler = shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
        if os.name == "nt" or not compiler:
            raise unittest.SkipTest("Set CUT_LEVELS to the built converter")
        cls.tool = Path(tmp.name) / "cut-levels"
        subprocess.run([compiler, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
                        "-o", str(cls.tool), str(ROOT / "native/levels/cut-levels.cpp")], check=True)

    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.image = self.root / "prototype.iso"
        self.image.write_bytes(xbox_disc(0x13F))
        self.game = self.root / "game"
        self.packs = self.game / "WorkResource/PCLevelPackFiles"
        self.packs.mkdir(parents=True)
        for name in ("common", "CALI", "CABU"):
            (self.packs / f"{name}.ppf").write_bytes(pack(["ca.TEST"]))
            (self.packs / f"{name}.apf").write_bytes(b"pc audio")

    def run_tool(self, *args: object, ok: bool = True) -> str:
        result = subprocess.run([str(self.tool), *map(str, args)], capture_output=True, text=True)
        self.assertEqual(result.returncode == 0, ok, result.stdout + result.stderr)
        return result.stdout

    def test_scan_folder_and_install_remove(self) -> None:
        original = self.image.read_bytes()
        self.assertIn("prototype\tX05_CALI\tCALI", self.run_tool("prototype-scan", self.root / "prototype.iso"))
        folder = self.root / "disc"
        folder.mkdir()
        shutil.copyfile(self.image, folder / "disc.bin")
        self.assertIn("X05_CABU", self.run_tool("prototype-scan", folder))
        self.run_tool("prototype-add", folder, self.game, "X05_CALI")
        installed = (self.packs / "X05_CALI.ppf").read_bytes()
        self.assertIn(b"CYSP" + u32(0x13F, 0, 0) + b"scene", installed)
        self.assertIn(bytes.fromhex("1b 4c 75 61 40 01 04 04 02 10 06 05 04") + b"script", installed)
        self.assertIn("level\tx05_cali\tFebruary 2005 - CALI", self.run_tool("list", self.game))
        self.assertIn("error", self.run_tool("prototype-add", folder, self.game, "X05_CALI", ok=False))
        self.run_tool("prototype-remove", self.game, "x05_cali")
        self.assertFalse((self.packs / "X05_CALI.ppf").exists())
        self.assertEqual(self.image.read_bytes(), original)
        self.assertEqual((self.packs / "CALI.apf").read_bytes(), b"pc audio")

    def test_old_scene_and_wrong_build_are_rejected(self) -> None:
        self.image.write_bytes(xbox_disc(0x13C))
        self.assertIn("Scene conversion required", self.run_tool("prototype-scan", self.image))
        self.assertIn("version conversion", self.run_tool("prototype-add", self.image, self.game, "X04_CALI", ok=False))
        self.assertIn("different prototype", self.run_tool("prototype-add", self.image, self.game, "X05_CALI", ok=False))
        self.assertFalse((self.packs / "X04_CALI.ppf").exists())

    def test_mixed_scene_versions_are_classified_and_checked_per_level(self) -> None:
        self.image.write_bytes(xbox_disc(0x13F, 0x13C))
        result = self.run_tool("prototype-scan", self.image)
        self.assertIn("prototype\tX05_CALI\tCALI\tExperimental PC conversion", result)
        self.assertIn("prototype\tX04_CABU\tCABU\tScene conversion required", result)
        self.assertIn("different prototype", self.run_tool("prototype-add", self.image, self.game,
                                                          "X05_CABU", ok=False))
        self.assertIn("version conversion", self.run_tool("prototype-add", self.image, self.game,
                                                         "X04_CABU", ok=False))
        self.run_tool("prototype-add", self.image, self.game, "X05_CALI")

    def test_changed_install_is_preserved(self) -> None:
        self.run_tool("prototype-add", self.image, self.game, "X05_CALI")
        changed = self.packs / "X05_CALI.ppf"
        changed.write_bytes(b"another mod")
        self.run_tool("prototype-remove", self.game, "X05_CALI", ok=False)
        self.run_tool("remove", self.game)
        self.assertEqual(changed.read_bytes(), b"another mod")

    def test_interrupted_install_or_removal_can_be_cleaned_up(self) -> None:
        self.run_tool("prototype-add", self.image, self.game, "X05_CALI")
        (self.packs / "X05_CALI.apf").unlink()
        self.run_tool("prototype-remove", self.game, "X05_CALI")
        self.assertFalse((self.packs / "X05_CALI.ppf").exists())
        self.run_tool("prototype-add", self.image, self.game, "X05_CALI")
        (self.packs / "X05_CALI.ppf").unlink()
        self.run_tool("remove", self.game)
        self.assertFalse((self.packs / "X05_CALI.apf").exists())

    def test_invalid_images_and_ambiguous_folders(self) -> None:
        folder = self.root / "disc"
        folder.mkdir()
        (folder / "a.iso").write_bytes(b"bad")
        self.assertIn("cut short", self.run_tool("prototype-scan", folder, ok=False))
        (folder / "b.bin").write_bytes(b"bad")
        self.assertIn("choose a folder", self.run_tool("prototype-scan", folder, ok=False).lower())
        self.run_tool("prototype-add", self.image, self.game, "../escape", ok=False)

    def test_gallery_requires_owned_actionland_and_keeps_it_unchanged(self) -> None:
        self.image.write_bytes(xbox_disc(0x13F, gallery=True))
        self.assertIn("MUSGALLERY", self.run_tool("prototype-scan", self.image))
        self.assertIn("ActionLand", self.run_tool("prototype-add", self.image, self.game, "MUSGALLERY", ok=False))
        owned_actionland(self.packs)
        for name in ("WWMA", "MCBB"):
            (self.packs / f"{name}.ppf").write_bytes(pack([]))
        original = (self.packs / "ACTIONLAND.ppf").read_bytes()
        self.run_tool("prototype-add", self.image, self.game, "MUSGALLERY")
        gallery = (self.packs / "MUSGALLERY.ppf").read_bytes()
        self.assertIn(b"bv_vault_reel.plb", gallery)
        self.assertIn(b"phase2flaps.plb", gallery)
        self.assertEqual((self.packs / "ACTIONLAND.ppf").read_bytes(), original)
        self.run_tool("prototype-remove", self.game, "MUSGALLERY")
        self.assertFalse((self.packs / "MUSGALLERY.ppf").exists())
        self.assertEqual((self.packs / "ACTIONLAND.ppf").read_bytes(), original)


if __name__ == "__main__":
    unittest.main()
