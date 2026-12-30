"""Offline checks for standalone Gamescope display defaults."""
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "launcher"))
from brain_tumbler_multiplayer import core


class TestDeckDisplayDefaults(unittest.TestCase):
    def test_deck_defaults_and_saved_resolution(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            with patch.object(core.Path, "home", return_value=home), \
                 patch.object(core.sys, "platform", "linux"), \
                 patch.dict(os.environ, {"SteamDeck": "1", "PSYCHONAUTS_INI_PATH": ""}):
                self.assertEqual(core._read_display_settings(), (1280, 800, False))
                settings = home / ".local/share/Psychonauts/DisplaySettings.ini"
                settings.parent.mkdir(parents=True)
                settings.write_text("ScreenWidth=1920\nScreenHeight=1080\nFullScreen=true\n", encoding="utf-8")
                self.assertEqual(core._read_display_settings(), (1920, 1080, True))
                settings.write_text("ScreenWidth=invalid\nScreenHeight=1200\nFullScreen=true\n", encoding="utf-8")
                self.assertEqual(core._read_display_settings(), (1280, 1200, True))

    def test_non_linux_does_not_detect_deck(self) -> None:
        with patch.object(core.sys, "platform", "win32"), patch.dict(os.environ, {"SteamDeck": "1"}):
            self.assertFalse(core.is_steam_deck())

    def test_display_override_is_authoritative(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            ini = root / "custom.ini"
            ini.write_text("ScreenWidth=1600\nScreenHeight=1000\nFullScreen=true\n", encoding="utf-8")
            with patch.object(core.Path, "home", return_value=root), \
                 patch.object(core.sys, "platform", "linux"), \
                 patch.dict(os.environ, {"SteamDeck": "1", "PSYCHONAUTS_INI_PATH": str(ini)}):
                self.assertEqual(core._read_display_settings(), (1600, 1000, True))
                ini.unlink()
                self.assertEqual(core._read_display_settings(), (1280, 800, False))

    def test_deck_detection_without_steam_environment(self) -> None:
        with patch.object(core.sys, "platform", "linux"), patch.dict(os.environ, {}, clear=True):
            for board, expected in (("Jupiter", True), ("Galileo", True), ("Other", False)):
                with patch.object(core.Path, "read_text", side_effect=["Valve\n", board + "\n"]):
                    self.assertEqual(core.is_steam_deck(), expected)
            with patch.object(core.Path, "read_text", side_effect=OSError):
                self.assertFalse(core.is_steam_deck())


if __name__ == "__main__":
    unittest.main()
