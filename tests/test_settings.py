"""Unit tests for Psychonauts DisplaySettings.ini reader and writer."""
from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from psychonauts_launcher.core.settings import (
    DisplaySettings,
    build_launch_command,
    load_display_settings,
    save_display_settings,
)


class TestSettings(unittest.TestCase):
    def test_gamescope_command_wraps_game_with_fullscreen_and_resolution(self) -> None:
        s = DisplaySettings(screen_width=1920, screen_height=1080, fullscreen=True)
        cmd, env = build_launch_command(
            Path("/games/Psychonauts/start.sh"),
            s,
            use_gamescope=True,
            output_size=(3840, 2160),
        )
        self.assertEqual(cmd[0], "gamescope")
        self.assertIn("-f", cmd)
        self.assertIn("3840", cmd)
        self.assertIn("1920", cmd)
        self.assertEqual(env.get("SDL_VIDEODRIVER"), "x11")

    def test_round_trip_display_settings(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            ini = Path(tmp) / "DisplaySettings.ini"
            orig = DisplaySettings(
                screen_width=2560,
                screen_height=1440,
                fullscreen=False,
                vsync=False,
                fsaa=False,
                fsfx=True,
                advanced_shading=True,
                shadows=False,
                gamma_correction=1.25,
            )
            save_display_settings(orig, ini)
            loaded = load_display_settings(ini)
            self.assertEqual(loaded.screen_width, 2560)
            self.assertEqual(loaded.screen_height, 1440)
            self.assertFalse(loaded.fullscreen)
            self.assertFalse(loaded.vsync)
            self.assertFalse(loaded.fsaa)
            self.assertTrue(loaded.fsfx)
            self.assertFalse(loaded.shadows)
            self.assertAlmostEqual(loaded.gamma_correction, 1.25, places=3)


if __name__ == "__main__":
    unittest.main()
