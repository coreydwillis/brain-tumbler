"""Unit tests for the first resolution picked on Linux."""
from __future__ import annotations

import tempfile
import unittest
from unittest.mock import patch
from pathlib import Path

from brain_tumbler.core.screen import is_old_wrong_size, is_steam_deck, read_screen_modes, real_size, resolution_sort_key
from brain_tumbler.core.settings import PRESET_RESOLUTIONS, load_display_settings


def scaled(width: int, height: int, scale: float) -> tuple[int, int, float]:
    """What GTK reports on Wayland: rounded sizes, and the larger of the two ratios as the scale."""
    w, h = round(width / scale), round(height / scale)
    return w, h, max(width / w, height / h)


class TestScreen(unittest.TestCase):
    def test_deck_detection_and_new_display_defaults(self) -> None:
        with patch("brain_tumbler.core.screen.sys.platform", "linux"), patch.dict("os.environ", {"SteamDeck": "1"}):
            self.assertTrue(is_steam_deck())
        with patch("brain_tumbler.core.screen.sys.platform", "win32"), patch.dict("os.environ", {"SteamDeck": "1"}):
            self.assertFalse(is_steam_deck())
        with tempfile.TemporaryDirectory() as tmp:
            ini = Path(tmp) / "DisplaySettings.ini"
            with patch("brain_tumbler.core.settings.is_steam_deck", return_value=True):
                settings = load_display_settings(ini)
                self.assertEqual((settings.screen_width, settings.screen_height), (1280, 800))
                ini.write_text("ScreenWidth=1920\nScreenHeight=1080\n", encoding="utf-8")
                settings = load_display_settings(ini)
                self.assertEqual((settings.screen_width, settings.screen_height), (1920, 1080))
                ini.write_text("[AudioSettings]\nShowSubtitles=true\n", encoding="utf-8")
                settings = load_display_settings(ini)
                self.assertEqual((settings.screen_width, settings.screen_height), (1280, 800))

    def test_resolutions_are_sorted_by_pixel_count(self) -> None:
        sizes = [(1920, 1080), (2160, 3840), (3440, 1440), (3840, 2160), (1080, 1920)]
        self.assertEqual(sorted(sizes, key=resolution_sort_key, reverse=True),
                         [(3840, 2160), (2160, 3840), (3440, 1440), (1920, 1080), (1080, 1920)])
        presets = [(w, h) for w, h, _ in PRESET_RESOLUTIONS]
        self.assertEqual(presets, sorted(presets, key=resolution_sort_key, reverse=True))

    def test_scaled_screens_give_their_real_size(self) -> None:
        for size in ((3840, 2160), (2560, 1440), (1920, 1080), (1920, 1200), (3440, 1440), (2160, 3840), (2256, 1504)):
            for percent in range(100, 305, 5):
                with self.subTest(size=size, percent=percent):
                    self.assertEqual(real_size(*scaled(*size, percent / 100), modes=[size]), size)

    def test_common_sizes_work_without_the_mode_list(self) -> None:
        for percent in range(100, 305, 5):
            self.assertEqual(real_size(*scaled(3840, 2160, percent / 100)), (3840, 2160))

    def test_the_reported_screen(self) -> None:
        width, height, scale = scaled(3840, 2160, 1.45)
        self.assertEqual((width, height), (2648, 1490))
        self.assertTrue(is_old_wrong_size((5296, 2980), width, height, 2))
        self.assertTrue(is_old_wrong_size((5296, 2980), 2648, 1489, 2))
        self.assertFalse(is_old_wrong_size((2560, 1440), width, height, 2))
        self.assertEqual(real_size(width, height, scale), (3840, 2160))

    def test_unusual_sizes_are_kept(self) -> None:
        self.assertEqual(real_size(1440, 1000, 1.0), (1440, 1000))

    def test_a_screen_set_below_its_largest_mode(self) -> None:
        modes = [(3840, 2160), (2560, 1440), (1920, 1080)]
        self.assertEqual(real_size(*scaled(2560, 1440, 1.25), modes=modes), (2560, 1440))

    def test_reading_the_mode_list(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            drm = Path(tmp)
            for name, text in (("card1-DP-1", "3840x2160\n1920x1080i\nbad\n"), ("card1-HDMI-A-1", "")):
                (drm / name).mkdir()
                (drm / name / "modes").write_text(text)
            self.assertEqual(read_screen_modes(drm), [(1920, 1080), (3840, 2160)])
            self.assertEqual(read_screen_modes(drm / "missing"), [])


if __name__ == "__main__":
    unittest.main()
