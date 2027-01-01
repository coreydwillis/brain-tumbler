"""Unit tests for controller UI prompt packs, SDL mappings, and Issue #9 regressions."""
from __future__ import annotations

import struct
import tempfile
import unittest
from unittest.mock import patch
from pathlib import Path

from brain_tumbler.core.controller_prompts import (
    BACKUP_DIR_NAME,
    MANIFEST_NAME,
    apply_controller_prompt_pack,
    build_sdl_gamecontroller_config,
    detect_controller_style,
)
from brain_tumbler.core.controls import ControlSettings
from brain_tumbler.core.fixes import ModernizationFixes
from brain_tumbler.core.graphics import LOD_MODES
from brain_tumbler.core.settings import load_display_settings
from brain_tumbler.core.updater import parse_latest_release


class TestControllerPrompts(unittest.TestCase):
    def test_prompt_pack_backup_generate_and_restore(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            gdir = Path(tmp)
            icons_dir = gdir / "WorkResource" / "Textures" / "Icons" / "UI_Icons"
            icons_dir.mkdir(parents=True)

            orig_a = b"ORIG_BUTTON_A_DATA"
            orig_b = b"ORIG_BUTTON_B_DATA"
            (icons_dir / "button_a.tga").write_bytes(orig_a)
            (icons_dir / "button_b.tga").write_bytes(orig_b)

            ok, msg = apply_controller_prompt_pack(gdir, "xbox")
            self.assertTrue(ok, msg)

            # Originals backed up once
            backup_dir = icons_dir / BACKUP_DIR_NAME
            self.assertEqual((backup_dir / "button_a.tga").read_bytes(), orig_a)
            self.assertEqual((backup_dir / "button_b.tga").read_bytes(), orig_b)
            self.assertTrue((icons_dir / MANIFEST_NAME).is_file())

            # Generated TGA is valid 64x64 32-bit uncompressed RGBA
            xbox_a = (icons_dir / "button_a.tga").read_bytes()
            self.assertEqual(len(xbox_a), 18 + 64 * 64 * 4)
            _, _, img_type, _, _, _, _, _, w, h, bpp, desc = struct.unpack("<BBBHHBHHHHBB", xbox_a[:18])
            self.assertEqual((img_type, w, h, bpp, desc), (2, 64, 64, 32, 0x28))

            # Switching to PlayStation preserves the original backup and changes icon pixels
            ok, msg = apply_controller_prompt_pack(gdir, "playstation")
            self.assertTrue(ok, msg)
            ps_a = (icons_dir / "button_a.tga").read_bytes()
            self.assertNotEqual(xbox_a, ps_a)
            self.assertEqual((backup_dir / "button_a.tga").read_bytes(), orig_a)

            # Switching to Switch generates distinct icon pixels
            ok, msg = apply_controller_prompt_pack(gdir, "switch")
            self.assertTrue(ok, msg)
            sw_a = (icons_dir / "button_a.tga").read_bytes()
            self.assertNotEqual(ps_a, sw_a)
            self.assertNotEqual(xbox_a, sw_a)

            # Restoring "original" puts originals back and removes generated-only icons
            ok, msg = apply_controller_prompt_pack(gdir, "original")
            self.assertTrue(ok, msg)
            self.assertEqual((icons_dir / "button_a.tga").read_bytes(), orig_a)
            self.assertEqual((icons_dir / "button_b.tga").read_bytes(), orig_b)
            self.assertFalse((icons_dir / "button_lb.tga").exists())
            self.assertFalse((icons_dir / MANIFEST_NAME).exists())

    def test_restoring_prompts_never_deletes_outside_the_icons_folder(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            icons = Path(tmp) / "WorkResource" / "Textures" / "Icons" / "UI_Icons"
            icons.mkdir(parents=True)
            keep = Path(tmp) / "keep.tga"
            keep.write_bytes(b"keep")
            ours = icons / "button_a.tga"
            ours.write_bytes(b"ours")
            (icons / ".psylauncher_prompts_manifest").write_text("../../../../keep.tga\nbutton_a.tga\n", encoding="utf-8")
            ok, _ = apply_controller_prompt_pack(tmp, "original")
            self.assertTrue(ok)
            self.assertTrue(keep.exists())
            self.assertFalse(ours.exists())

    def test_sdl_gamecontroller_config_swap_abxy(self) -> None:
        normal = build_sdl_gamecontroller_config(swap_abxy=False)
        swapped = build_sdl_gamecontroller_config(swap_abxy=True)
        self.assertIn("PS4 Controller", normal)
        self.assertIn("PS5 DualSense", normal)
        self.assertIn("Nintendo Switch Pro Controller", normal)
        self.assertIn("Xbox Series Controller", normal)
        self.assertIn("a:b1,b:b0,x:b3,y:b2", normal)
        self.assertIn("b:b1,a:b0,y:b3,x:b2", swapped)

    def test_auto_matches_the_connected_controller(self) -> None:
        device = "I: Bus=0003 Vendor={} Product=0001 Version=0001\nN: Name=\"Pad\"\nH: Handlers={}\n\n"
        for vendor, handlers, expected in [
            ("054c", "event5 js0", "playstation"),
            ("057e", "event5 js0", "switch"),
            ("045e", "event5 js0", "xbox"),
            ("054c", "event5 mouse0", "original"),  # a touchpad, not a controller
            ("054c", "event5 js0-extra", "original"),
        ]:
            with tempfile.TemporaryDirectory() as folder:
                devices = Path(folder) / "devices"
                devices.write_text(device.format("046d", "kbd event1") + device.format(vendor, handlers))
                with patch("brain_tumbler.core.controller_prompts.is_steam_deck", return_value=False):
                    self.assertEqual(detect_controller_style(devices), expected)
        with patch("brain_tumbler.core.controller_prompts.is_steam_deck", return_value=False):
            self.assertEqual(detect_controller_style("/nonexistent"), "original")

    def test_deck_uses_controller_prompts_without_a_visible_device(self):
        with patch("brain_tumbler.core.controller_prompts.is_steam_deck", return_value=True):
            self.assertEqual(detect_controller_style("/nonexistent"), "xbox")

    def test_auto_checks_recognized_controllers_after_generic_pads(self) -> None:
        device = "I: Bus=0003 Vendor={} Product=0001 Version=0001\nH: Handlers={}\n\n"
        with tempfile.TemporaryDirectory() as folder:
            devices = Path(folder) / "devices"
            builtin = device.format("28de", "event1 js0")
            for vendor, style in (("045e", "xbox"), ("054c", "playstation"), ("057e", "switch")):
                with self.subTest(vendor=vendor):
                    devices.write_text(builtin + device.format(vendor, "event2 js1"), encoding="utf-8")
                    with patch("brain_tumbler.core.controller_prompts.is_steam_deck", return_value=True):
                        self.assertEqual(detect_controller_style(devices), style)
                    with patch("brain_tumbler.core.controller_prompts.is_steam_deck", return_value=False):
                        self.assertEqual(detect_controller_style(devices), style)
            devices.write_text(builtin + device.format("054c", "event2 mouse0"), encoding="utf-8")
            with patch("brain_tumbler.core.controller_prompts.is_steam_deck", return_value=True):
                self.assertEqual(detect_controller_style(devices), "xbox")

    def test_auto_uses_first_recognized_pad_with_multiple_external_controllers(self) -> None:
        builtin = "I: Bus=0003 Vendor=28de Product=0001\nH: Handlers=event1 js0\n\n"
        xbox = "I: Bus=0003 Vendor=045E Product=0001\nH: Handlers=event2 js10\n\n"
        playstation = "I: Bus=0003 Vendor=054c Product=0001\nH: Handlers=event3 js11\n\n"
        with tempfile.TemporaryDirectory() as folder:
            devices = Path(folder) / "devices"
            with patch("brain_tumbler.core.controller_prompts.is_steam_deck", return_value=True):
                devices.write_text(builtin + xbox + playstation, encoding="utf-8")
                self.assertEqual(detect_controller_style(devices), "xbox")
                devices.write_text(builtin + playstation + xbox, encoding="utf-8")
                self.assertEqual(detect_controller_style(devices), "playstation")

    def test_control_settings_controller_fields_roundtrip(self) -> None:
        ctrl = ControlSettings(
            controller_prompts="playstation",
            controller_hotplug_fix=False,
            controller_swap_abxy=True,
        )
        restored = ControlSettings.from_dict(ctrl.to_dict())
        self.assertEqual(restored.controller_prompts, "playstation")
        self.assertFalse(restored.controller_hotplug_fix)
        self.assertTrue(restored.controller_swap_abxy)

        invalid = ControlSettings.from_dict({"controller_prompts": "dreamcast"})
        self.assertEqual(invalid.controller_prompts, "original")

    def test_issue9_regressions(self) -> None:
        # disable_smart_camera default is True across all platforms
        self.assertTrue(ModernizationFixes().disable_smart_camera)

        # Ultra LOD label is 3x
        lod_map = dict(LOD_MODES)
        self.assertEqual(lod_map["ultra"], "Ultra (3x)")

        # Independent display settings parsing + upper clamps
        with tempfile.TemporaryDirectory() as tmp:
            ini = Path(tmp) / "DisplaySettings.ini"
            ini.write_text(
                "[DisplaySettings]\n"
                "ScreenWidth=not_a_number\n"
                "ScreenHeight=99999\n"
                "GammaCorrection=1.5\n",
                encoding="utf-8",
            )
            ds = load_display_settings(ini)
            self.assertEqual(ds.screen_width, 1920)
            self.assertEqual(ds.screen_height, 4320)
            self.assertAlmostEqual(ds.gamma_correction, 1.5, places=2)

        # Updater scans all releases for highest semver even if an older release is listed first
        releases = [
            {
                "tag_name": "v0.9.0",
                "name": "Old Patch",
                "html_url": "https://github.com/coreydwillis/brain-tumbler/releases/tag/v0.9.0",
                "assets": [],
            },
            {
                "tag_name": "v1.2.0",
                "name": "Newest Release",
                "html_url": "https://github.com/coreydwillis/brain-tumbler/releases/tag/v1.2.0",
                "assets": [],
            },
            {
                "tag_name": "v1.1.0",
                "name": "Mid Release",
                "html_url": "https://github.com/coreydwillis/brain-tumbler/releases/tag/v1.1.0",
                "assets": [],
            },
        ]
        upd = parse_latest_release(releases, "v1.0.0")
        self.assertIsNotNone(upd)
        assert upd is not None
        self.assertEqual(upd.tag, "v1.2.0")


if __name__ == "__main__":
    unittest.main()
