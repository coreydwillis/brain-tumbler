"""Unit tests for Psychonauts DisplaySettings.ini reader and writer."""
from __future__ import annotations

import io
import json
import os
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest.mock import patch

from tests.isolation import IsolatedHome

from brain_tumbler.core.cli_bridge import main as bridge_main
from brain_tumbler.core.settings import (
    DisplaySettings,
    build_launch_command,
    in_gamescope_session,
    launch_psychonauts,
    load_display_settings,
    resolve_macos_bundle_executable,
    save_display_settings,
)


class TestSettings(IsolatedHome, unittest.TestCase):
    def test_gamescope_session_does_not_start_another_compositor(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            game = Path(tmp)
            (game / "Psychonauts").touch()
            with (
                patch.dict(os.environ, {"GAMESCOPE_WAYLAND_DISPLAY": "gamescope-0", "WAYLAND_DISPLAY": "wayland-0"}),
                patch("brain_tumbler.core.settings.current_os", return_value="linux"),
                patch("brain_tumbler.core.settings.gamescope_available", return_value=True),
                patch("brain_tumbler.core.settings.apply_profile_fixes"),
                patch("brain_tumbler.core.settings.apply_linux_openal_fix"),
                patch("brain_tumbler.core.settings.build_linux_graphics_env", return_value={}),
                patch("brain_tumbler.core.settings.subprocess.Popen") as popen,
            ):
                self.assertTrue(in_gamescope_session())
                launch_psychonauts(game, settings=DisplaySettings(frame_limit=0), use_gamescope=True)
                args, kwargs = popen.call_args
                self.assertEqual(args[0], [str(game / "Psychonauts")])
                self.assertEqual(kwargs["env"]["SDL_VIDEODRIVER"], "x11")

    def test_gamescope_session_detection_requires_linux_and_a_display(self) -> None:
        with patch.dict(os.environ, {"GAMESCOPE_WAYLAND_DISPLAY": ""}):
            self.assertFalse(in_gamescope_session())
        with (
            patch.dict(os.environ, {"GAMESCOPE_WAYLAND_DISPLAY": "gamescope-0"}),
            patch("brain_tumbler.core.settings.current_os", return_value="windows"),
        ):
            self.assertFalse(in_gamescope_session())

    def test_cli_bridge_load_and_save(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            old_ini = os.environ.get("PSYCHONAUTS_INI_PATH")
            old_cfg = os.environ.get("XDG_CONFIG_HOME")
            os.environ["PSYCHONAUTS_INI_PATH"] = str(Path(tmp) / "DisplaySettings.ini")
            os.environ["XDG_CONFIG_HOME"] = tmp
            try:
                buf = io.StringIO()
                with redirect_stdout(buf):
                    rc = bridge_main(["save", json.dumps({"screen_width": 2560, "screen_height": 1440, "fullscreen": True})])
                self.assertEqual(rc, 0)
                self.assertTrue(json.loads(buf.getvalue())["ok"])

                buf2 = io.StringIO()
                with redirect_stdout(buf2):
                    rc2 = bridge_main(["load"])
                self.assertEqual(rc2, 0)
                loaded = json.loads(buf2.getvalue())["data"]["settings"]
                self.assertEqual(loaded["screen_width"], 2560)
                self.assertEqual(loaded["screen_height"], 1440)
            finally:
                if old_ini is None:
                    os.environ.pop("PSYCHONAUTS_INI_PATH", None)
                else:
                    os.environ["PSYCHONAUTS_INI_PATH"] = old_ini
                if old_cfg is None:
                    os.environ.pop("XDG_CONFIG_HOME", None)
                else:
                    os.environ["XDG_CONFIG_HOME"] = old_cfg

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
                frame_limit=144,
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
            self.assertEqual(loaded.frame_limit, 144)
            self.assertFalse(loaded.fsaa)
            self.assertTrue(loaded.fsfx)
            self.assertFalse(loaded.shadows)
            self.assertAlmostEqual(loaded.gamma_correction, 1.25, places=3)

    def test_save_display_settings_skips_macos_app_bundle_mirror(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            ini = Path(tmp) / "DisplaySettings.ini"
            bundle = Path(tmp) / "Psychonauts.app"
            bundle.mkdir()
            save_display_settings(DisplaySettings(), path=ini, game_dir=bundle)
            self.assertTrue(ini.is_file())
            self.assertFalse((bundle / "DisplaySettings.ini").exists())

    def test_resolve_macos_bundle_executable(self) -> None:
        import plistlib

        with tempfile.TemporaryDirectory() as tmp:
            bundle = Path(tmp) / "Psychonauts.app"
            macos_dir = bundle / "Contents" / "MacOS"
            macos_dir.mkdir(parents=True)
            exe = macos_dir / "Psychonauts"
            exe.write_text("#!/bin/sh\n", encoding="utf-8")
            with open(bundle / "Contents" / "Info.plist", "wb") as fh:
                plistlib.dump({"CFBundleExecutable": "Psychonauts"}, fh)
            self.assertEqual(resolve_macos_bundle_executable(bundle), exe)


if __name__ == "__main__":
    unittest.main()
