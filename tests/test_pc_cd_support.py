"""Offline unit tests for 2005 PC CD edition detection and patch 1.04 verification."""
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "launcher"))

from brain_tumbler_multiplayer import core  # noqa: E402


class TestPcCdSupport(unittest.TestCase):
    def test_detect_windows_exe_variant(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            game_dir = Path(tmp)
            self.assertEqual(core.detect_windows_exe_variant(game_dir), "")

            exe = game_dir / "Psychonauts.exe"
            exe.write_bytes(b"placeholder")

            with patch.object(core, "_sha256_file", return_value=core.PC_CD_UNPATCHED_EXE_SHA256):
                self.assertEqual(core.detect_windows_exe_variant(game_dir), "cd_unpatched")
                self.assertEqual(core.detect_install_edition(game_dir), "PC CD (unpatched)")
                copy = core.game_copy(game_dir)
                self.assertIsNotNone(copy)
                self.assertEqual(copy.store, "PC CD")
                self.assertFalse(copy.playable)

            with patch.object(core, "_sha256_file", return_value=core.PC_CD_104_EXE_SHA256):
                self.assertEqual(core.detect_windows_exe_variant(game_dir), "cd_104")
                self.assertEqual(core.detect_install_edition(game_dir), "PC CD (1.04)")
                copy = core.game_copy(game_dir)
                self.assertIsNotNone(copy)
                self.assertEqual(copy.store, "PC CD")
                self.assertFalse(copy.playable)

            with patch.object(core, "_sha256_file", return_value=core.MODERN_GOG_EXE_SHA256):
                self.assertEqual(core.detect_windows_exe_variant(game_dir), "gog_modern")
                self.assertEqual(core.detect_install_edition(game_dir), "Windows Ready")

            with patch.object(core, "_sha256_file", return_value="0" * 64):
                self.assertEqual(core.detect_windows_exe_variant(game_dir), "")
                self.assertEqual(core.detect_install_edition(game_dir), "Windows Ready")

    def test_steam_takes_precedence_over_cd_hash(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            game_dir = Path(tmp)
            (game_dir / "Psychonauts.exe").write_bytes(b"placeholder")
            (game_dir / "steam_api.dll").write_bytes(b"steam")
            with patch.object(core, "_sha256_file", return_value=core.PC_CD_104_EXE_SHA256):
                self.assertEqual(core.detect_install_edition(game_dir), "Steam (Proton)")

    def test_is_official_patch_104(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            patch_exe = Path(tmp) / "Psychonauts-v104-comprehensive.exe"
            self.assertFalse(core.is_official_patch_104(patch_exe))
            patch_exe.write_bytes(b"not-real-patch")
            with patch.object(core, "_sha256_file", return_value=core.OFFICIAL_PATCH_104_SHA256):
                self.assertTrue(core.is_official_patch_104(patch_exe))
            with patch.object(core, "_sha256_file", return_value="f" * 64):
                self.assertFalse(core.is_official_patch_104(patch_exe))

    def test_majescologo_in_video_skip_filter(self) -> None:
        hdr = (ROOT / "src" / "adapter" / "video_skip_filter.h").read_text(encoding="utf-8")
        self.assertIn('lower == "majescologo.bik"', hdr)


if __name__ == "__main__":
    unittest.main()
