"""Unit tests for universal and OS-specific Psychonauts modernization fixes."""
from __future__ import annotations

import io
import json
import os
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

from tests.isolation import IsolatedHome

from psychonauts_launcher.core.cli_bridge import main as bridge_main
from psychonauts_launcher.core.fixes import (
    ModernizationFixes,
    apply_linux_openal_fix,
    apply_profile_fixes,
    build_os_env_overrides,
    find_profile_inis,
    patch_profile_ini,
)
from psychonauts_launcher.core.settings import DisplaySettings, build_launch_command

SAMPLE_PROFILE_INI = """[Global]
InvertCamVert=false
InvertCamHoriz=false
InvertFPCam=true
SmartCamera=true
MouseSensitivity=0.500000

[Input]
MoveForward=W
Jump=Spacebar
LookUp_Alt=JoyRotZ
LookDown_Alt=JoyRotZ
LookLeft_Alt=JoyZ
LookRight_Alt=JoyZ
"""


class TestModernizationFixes(IsolatedHome, unittest.TestCase):
    def test_patch_profile_ini_uninvert_and_controller_spin(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            ini = Path(tmp) / "Profile 1- Raz.ini"
            ini.write_text(SAMPLE_PROFILE_INI, encoding="utf-8")

            fixes = ModernizationFixes(
                uninvert_camera=True,
                disable_smart_camera=False,
                fix_controller_spin=True,
            )
            self.assertTrue(patch_profile_ini(ini, fixes))
            text = ini.read_text(encoding="utf-8")

            self.assertIn("InvertCamVert=true", text)
            self.assertIn("InvertCamHoriz=true", text)
            self.assertIn("InvertFPCam=false", text)
            self.assertIn("SmartCamera=true", text)
            self.assertIn("MouseSensitivity=0.500000", text)
            self.assertIn("LookUp_Alt=JoyRotY", text)
            self.assertIn("LookDown_Alt=JoyRotY", text)
            self.assertIn("LookLeft_Alt=JoyRotX", text)
            self.assertIn("LookRight_Alt=JoyRotX", text)
            self.assertIn("MoveForward=W", text)

            # Second pass should be a no-op
            self.assertFalse(patch_profile_ini(ini, fixes))

    def test_patch_profile_ini_disable_smart_camera_and_crlf(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            ini = Path(tmp) / "Profile 1- Raz.ini"
            ini.write_bytes(SAMPLE_PROFILE_INI.replace("\n", "\r\n").encode("utf-8"))

            fixes = ModernizationFixes(
                uninvert_camera=True,
                disable_smart_camera=True,
                fix_controller_spin=False,
            )
            self.assertTrue(patch_profile_ini(ini, fixes))
            raw = ini.read_bytes()
            self.assertIn(b"\r\n", raw)
            text = raw.decode("utf-8")
            self.assertIn("SmartCamera=false", text)
            self.assertIn("LookUp_Alt=JoyRotZ", text)

    def test_find_and_apply_profile_fixes_across_roots(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            data_dir = Path(tmp) / "userdata"
            game_dir = Path(tmp) / "game"
            p1 = data_dir / "Profiles" / "Profile 1" / "Profile 1- Raz.ini"
            p2 = game_dir / "Profiles" / "Profile 2" / "Profile 2- Lili.ini"
            p1.parent.mkdir(parents=True)
            p2.parent.mkdir(parents=True)
            p1.write_text(SAMPLE_PROFILE_INI, encoding="utf-8")
            p2.write_text(SAMPLE_PROFILE_INI, encoding="utf-8")

            found = find_profile_inis(data_dir=data_dir, game_dir=game_dir)
            self.assertEqual(len(found), 2)

            modified, total = apply_profile_fixes(
                ModernizationFixes(),
                data_dir=data_dir,
                game_dir=game_dir,
            )
            self.assertEqual((modified, total), (2, 2))

    def test_linux_openal_backup_and_restore(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            game_dir = Path(tmp) / "Psychonauts"
            lib = game_dir / "game" / "libopenal.so.1"
            bak = game_dir / "game" / "libopenal.so.1.bak"
            lib.parent.mkdir(parents=True)
            lib.write_bytes(b"old-openal")

            # Should not touch bundled OpenAL if system 32-bit OpenAL is unavailable
            changed, _ = apply_linux_openal_fix(game_dir, True, has_system_openal=False)
            self.assertFalse(changed)
            self.assertTrue(lib.exists())

            # Should back up bundled OpenAL when system 32-bit OpenAL is available
            changed, _ = apply_linux_openal_fix(game_dir, True, has_system_openal=True)
            self.assertTrue(changed)
            self.assertFalse(lib.exists())
            self.assertTrue(bak.exists())

            # Should restore bundled OpenAL when toggled off
            changed, _ = apply_linux_openal_fix(game_dir, False)
            self.assertTrue(changed)
            self.assertTrue(lib.exists())
            self.assertFalse(bak.exists())

    def test_os_specific_env_overrides(self) -> None:
        fixes = ModernizationFixes(
            linux_audio_driver="pulse",
            windows_high_dpi_fix=True,
            windows_compat_mode=True,
            macos_disable_retina_hidpi=True,
            macos_disable_steam_overlay=True,
        )

        lin_set, lin_unset = build_os_env_overrides(fixes, "linux")
        self.assertEqual(lin_set.get("SDL_AUDIODRIVER"), "pulse")
        self.assertEqual(lin_unset, [])

        # Invalid SDL 2 audio driver names should migrate safely back to "auto"
        migrated = ModernizationFixes.from_dict({"linux_audio_driver": "pulseaudio"})
        self.assertEqual(migrated.linux_audio_driver, "auto")
        auto_set, _ = build_os_env_overrides(migrated, "linux")
        self.assertNotIn("SDL_AUDIODRIVER", auto_set)

        win_set, win_unset = build_os_env_overrides(
            fixes, "windows", existing_compat_layer="RunAsInvoker"
        )
        self.assertEqual(win_set.get("__COMPAT_LAYER"), "RunAsInvoker HIGHDPIAWARE WINXPSP3")
        self.assertEqual(win_unset, [])

        mac_set, mac_unset = build_os_env_overrides(fixes, "macos")
        self.assertEqual(mac_set.get("SDL_VIDEO_HIGHDPI_DISABLED"), "1")
        self.assertEqual(mac_set.get("SteamNoOverlayUIDrawing"), "1")
        self.assertIn("DYLD_INSERT_LIBRARIES", mac_unset)

    def test_build_launch_command_includes_linux_audio_driver(self) -> None:
        s = DisplaySettings(screen_width=1920, screen_height=1080, fullscreen=True)
        fixes = ModernizationFixes(linux_audio_driver="pulse")
        _, env = build_launch_command(
            Path("/games/Psychonauts/start.sh"),
            s,
            use_gamescope=True,
            fixes=fixes,
            os_name="linux",
        )
        self.assertEqual(env.get("SDL_VIDEODRIVER"), "x11")
        self.assertEqual(env.get("SDL_AUDIODRIVER"), "pulse")

    def test_cli_bridge_persists_and_applies_fixes(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            ini = Path(tmp) / "DisplaySettings.ini"
            (Path(tmp) / "Psychonauts").write_text("#!/bin/sh\n", encoding="utf-8")
            profile = Path(tmp) / "Profiles" / "Profile 1" / "Profile 1- Raz.ini"
            profile.parent.mkdir(parents=True)
            profile.write_text(SAMPLE_PROFILE_INI, encoding="utf-8")

            old_ini = os.environ.get("PSYCHONAUTS_INI_PATH")
            old_cfg = os.environ.get("XDG_CONFIG_HOME")
            os.environ["PSYCHONAUTS_INI_PATH"] = str(ini)
            os.environ["XDG_CONFIG_HOME"] = tmp
            try:
                payload = {
                    "screen_width": 1920,
                    "screen_height": 1080,
                    "fullscreen": True,
                    "game_dir": tmp,
                    "fixes": {
                        "uninvert_camera": True,
                        "disable_smart_camera": True,
                        "fix_controller_spin": True,
                    },
                }
                buf = io.StringIO()
                with redirect_stdout(buf):
                    rc = bridge_main(["save", json.dumps(payload)])
                self.assertEqual(rc, 0)
                save_data = json.loads(buf.getvalue())["data"]
                self.assertEqual(save_data["profiles_patched"], 1)
                self.assertEqual(save_data["profiles_found"], 1)

                patched_text = profile.read_text(encoding="utf-8")
                self.assertIn("InvertCamVert=true", patched_text)
                self.assertIn("InvertCamHoriz=true", patched_text)
                self.assertIn("InvertFPCam=false", patched_text)
                self.assertIn("SmartCamera=false", patched_text)
                self.assertIn("LookUp_Alt=JoyRotY", patched_text)

                buf2 = io.StringIO()
                with redirect_stdout(buf2):
                    rc2 = bridge_main(["load"])
                self.assertEqual(rc2, 0)
                loaded = json.loads(buf2.getvalue())["data"]
                self.assertTrue(loaded["fixes"]["disable_smart_camera"])
                self.assertEqual(loaded["profiles_found"], 1)
            finally:
                if old_ini is None:
                    os.environ.pop("PSYCHONAUTS_INI_PATH", None)
                else:
                    os.environ["PSYCHONAUTS_INI_PATH"] = old_ini
                if old_cfg is None:
                    os.environ.pop("XDG_CONFIG_HOME", None)
                else:
                    os.environ["XDG_CONFIG_HOME"] = old_cfg


if __name__ == "__main__":
    unittest.main()
