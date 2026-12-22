"""Unit tests for camera behavior, control presets, conflict swapping, and Profile .ini sync."""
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
from psychonauts_launcher.core.controls import (
    CLASSIC_KB_BINDINGS,
    MODERN_GAMEPAD_BINDINGS,
    MODERN_KB_BINDINGS,
    ControlSettings,
    read_controls_from_profile_ini,
)
from psychonauts_launcher.core.fixes import ModernizationFixes, patch_profile_ini

RAW_PROFILE = """[Global]
InvertCamVert=false
InvertCamHoriz=true
InvertFPCam=true
SmartCamera=true
CameraAltitudeDampening=false
EnableRumble=false
ShowGoalPopups=true
MouseSensitivity=0.750000
JoystickDeadzone=0.220000

[Input]
MoveForward=W
MoveBackward=S
MoveLeft=A
MoveRight=D
Jump=Spacebar
Attack=LeftMouse
Use=F
Cancel=X
LockOn/Float=LShift
PsiPower1=RightMouse
PsiPower2=Q
PsiPower3=E
InventoryMenu=1
PsiPowersMenu=2
FirstPerson=Z
Journal=Escape
Stats=Tab
LookUp=Numpad8
LookDown=Numpad2
LookLeft=Numpad4
LookRight=Numpad6
Jump_Alt=Joy2
Attack_Alt=Joy1
Use_Alt=Joy4
Cancel_Alt=Joy3
LookUp_Alt=JoyRotZ
LookDown_Alt=JoyRotZ
LookLeft_Alt=JoyZ
LookRight_Alt=JoyZ
"""


class TestControls(IsolatedHome, unittest.TestCase):
    def test_read_controls_from_profile_ini(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            ini = Path(tmp) / "Profile 1- Raz.ini"
            ini.write_text(RAW_PROFILE, encoding="utf-8")

            ctrl = read_controls_from_profile_ini(ini)
            self.assertTrue(ctrl.modern_cam_horiz)
            self.assertFalse(ctrl.modern_cam_vert)
            self.assertTrue(ctrl.invert_fp_vert)
            self.assertTrue(ctrl.auto_center_camera)
            self.assertFalse(ctrl.auto_level_camera_pitch)
            self.assertFalse(ctrl.enable_rumble)
            self.assertAlmostEqual(ctrl.mouse_sensitivity, 0.75, places=2)
            self.assertAlmostEqual(ctrl.joystick_deadzone, 0.22, places=2)
            self.assertEqual(ctrl.keyboard_bindings["Use"], "F")
            self.assertEqual(ctrl.detect_keyboard_preset(), "classic")

    def test_presets_and_conflict_swapping(self) -> None:
        ctrl = ControlSettings()
        self.assertFalse(ctrl.auto_level_camera_pitch)
        self.assertFalse(ctrl.auto_center_camera)
        self.assertEqual(ctrl.keyboard_bindings, MODERN_KB_BINDINGS)

        ctrl = ControlSettings(keyboard_bindings=dict(CLASSIC_KB_BINDINGS))
        self.assertEqual(ctrl.detect_keyboard_preset(), "classic")

        # Classic has Use=F and PsiPower3=E; changing Use -> E must swap PsiPower3 -> F
        swapped = ctrl.set_binding_with_swap("Use", "E", gamepad=False)
        self.assertEqual(swapped, "PsiPower3")
        self.assertEqual(ctrl.keyboard_bindings["Use"], "E")
        self.assertEqual(ctrl.keyboard_bindings["PsiPower3"], "F")

        ctrl.apply_keyboard_preset("modern")
        self.assertEqual(ctrl.detect_keyboard_preset(), "modern")
        self.assertEqual(ctrl.keyboard_bindings, MODERN_KB_BINDINGS)

        ctrl.apply_gamepad_preset("modern")
        self.assertEqual(ctrl.detect_gamepad_preset(), "modern")
        self.assertEqual(ctrl.gamepad_bindings, MODERN_GAMEPAD_BINDINGS)

    def test_patch_profile_ini_with_full_controls(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            ini = Path(tmp) / "Profile 1- Raz.ini"
            ini.write_text(RAW_PROFILE, encoding="utf-8")

            ctrl = ControlSettings(
                modern_cam_horiz=True,
                modern_cam_vert=True,
                invert_fp_vert=False,
                auto_center_camera=False,
                auto_level_camera_pitch=False,
                enable_rumble=True,
                mouse_sensitivity=0.85,
                joystick_deadzone=0.12,
            )
            ctrl.apply_keyboard_preset("modern")
            ctrl.apply_gamepad_preset("modern")

            fixes = ModernizationFixes(fix_controller_spin=True)
            self.assertTrue(patch_profile_ini(ini, fixes, controls=ctrl))

            text = ini.read_text(encoding="utf-8")
            self.assertIn("InvertCamHoriz=true", text)
            self.assertIn("InvertCamVert=true", text)
            self.assertIn("InvertFPCam=false", text)
            self.assertIn("SmartCamera=false", text)
            self.assertIn("CameraAltitudeDampening=false", text)
            self.assertIn("EnableRumble=true", text)
            self.assertIn("MouseSensitivity=0.850000", text)
            self.assertIn("JoystickDeadzone=0.120000", text)
            self.assertIn("Use=E", text)
            self.assertIn("PsiPower3=F", text)
            self.assertIn("Jump_Alt=Joy1", text)
            self.assertIn("Attack_Alt=Joy3", text)
            self.assertIn("Cancel_Alt=Joy2", text)
            self.assertIn("PsiPower2_Alt=DPadUp", text)
            self.assertIn("LookUp_Alt=JoyRotY", text)
            self.assertIn("LookLeft_Alt=JoyRotX", text)
            # Unrelated keys like ShowGoalPopups and Numpad camera keys remain intact
            self.assertIn("ShowGoalPopups=true", text)
            self.assertIn("LookUp=Numpad8", text)

            # Second pass is idempotent
            self.assertFalse(patch_profile_ini(ini, fixes, controls=ctrl))

    def test_cli_bridge_controls_round_trip_and_psycoopdx_sync(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            ini = Path(tmp) / "DisplaySettings.ini"
            (Path(tmp) / "Psychonauts").write_text("#!/bin/sh\n", encoding="utf-8")
            profile = Path(tmp) / "Profiles" / "Profile 1" / "Profile 1- Raz.ini"
            profile.parent.mkdir(parents=True)
            profile.write_text(RAW_PROFILE, encoding="utf-8")

            old_ini = os.environ.get("PSYCHONAUTS_INI_PATH")
            old_cfg = os.environ.get("XDG_CONFIG_HOME")
            os.environ["PSYCHONAUTS_INI_PATH"] = str(ini)
            os.environ["XDG_CONFIG_HOME"] = tmp
            try:
                ctrl = ControlSettings(
                    modern_cam_horiz=True,
                    modern_cam_vert=True,
                    invert_fp_vert=False,
                    auto_center_camera=False,
                    mouse_sensitivity=0.65,
                )
                ctrl.apply_keyboard_preset("modern")
                payload = {
                    "screen_width": 1920,
                    "screen_height": 1080,
                    "fullscreen": True,
                    "game_dir": tmp,
                    "controls": ctrl.to_dict(),
                }
                buf = io.StringIO()
                with redirect_stdout(buf):
                    rc = bridge_main(["save", json.dumps(payload)])
                self.assertEqual(rc, 0)

                buf2 = io.StringIO()
                with redirect_stdout(buf2):
                    rc2 = bridge_main(["load"])
                self.assertEqual(rc2, 0)
                loaded = json.loads(buf2.getvalue())["data"]
                self.assertEqual(loaded["controls"]["keyboard_bindings"]["Use"], "E")
                self.assertAlmostEqual(loaded["controls"]["mouse_sensitivity"], 0.65, places=2)
                self.assertTrue(loaded["fixes"]["uninvert_camera"])
                self.assertTrue(loaded["fixes"]["disable_smart_camera"])
                self.assertGreaterEqual(len(loaded["control_catalog"]["actions"]), 17)
                self.assertEqual(loaded["profile_names"], ["Profile 1 - Raz"])

                # Simulate creating a second profile in-game after initial save
                profile2 = Path(tmp) / "Profiles" / "Profile 2" / "Profile 2- Lili.ini"
                profile2.parent.mkdir(parents=True)
                profile2.write_text("\ufeff[Global]\nInvertCamVert=false\nInvertCamVert=false\nSmartCamera=true\n", encoding="utf-8")

                # Loading again auto-syncs the newly created profile and deduplicates keys
                buf3 = io.StringIO()
                with redirect_stdout(buf3):
                    rc3 = bridge_main(["load"])
                self.assertEqual(rc3, 0)
                loaded3 = json.loads(buf3.getvalue())["data"]
                self.assertEqual(loaded3["profiles_found"], 2)
                self.assertEqual(loaded3["profile_names"], ["Profile 1 - Raz", "Profile 2 - Lili"])
                p2_text = profile2.read_text(encoding="utf-8")
                self.assertEqual(p2_text.count("InvertCamVert="), 1)
                self.assertIn("InvertCamVert=true", p2_text)
                self.assertIn("SmartCamera=false", p2_text)
                self.assertIn("Use=E", p2_text)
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
