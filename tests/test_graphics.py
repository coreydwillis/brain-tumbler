"""Unit tests for EnhancedGraphicsSettings and Linux libpsygraphics env wiring."""
from __future__ import annotations

import sys
import unittest
from unittest.mock import patch
from pathlib import Path

from psychonauts_launcher.core.graphics import (
    EnhancedGraphicsSettings,
    build_linux_graphics_env,
    load_enhanced_graphics,
)


class TestEnhancedGraphics(unittest.TestCase):
    def test_defaults_and_is_default(self) -> None:
        eg = EnhancedGraphicsSettings()
        self.assertTrue(eg.is_default())
        self.assertEqual(eg.lod_mode, "default")
        self.assertEqual(eg.draw_distance_scale, 1.0)
        self.assertEqual(eg.fog_mode, "default")
        self.assertEqual(eg.anisotropic_filtering, 0)
        self.assertEqual(eg.msaa_samples, 0)
        self.assertEqual(eg.texture_lod_bias, 0.0)
        self.assertEqual(eg.fov_override, 0)
        self.assertEqual(eg.hud_scale, 1.0)
        self.assertFalse(eg.hud_fix_aspect)
        self.assertEqual(eg.blur_quality, 1)

    def test_from_dict_sanitizes_and_clamps(self) -> None:
        eg = EnhancedGraphicsSettings.from_dict({
            "lod_mode": "MAX",
            "draw_distance_scale": 9.5,
            "fog_mode": "minimal",
            "anisotropic_filtering": 16,
            "msaa_samples": 8,
            "texture_lod_bias": -0.9,
            "fov_override": 140,
            "hud_scale": 0.73,
            "hud_fix_aspect": True,
            "blur_quality": 4,
        })
        self.assertFalse(eg.is_default())
        self.assertEqual(eg.lod_mode, "max")
        self.assertEqual(eg.draw_distance_scale, 4.0)
        self.assertEqual(eg.fog_mode, "minimal")
        self.assertEqual(eg.anisotropic_filtering, 16)
        self.assertEqual(eg.msaa_samples, 8)
        self.assertEqual(eg.texture_lod_bias, -1.0)
        self.assertEqual(eg.fov_override, 120)
        self.assertAlmostEqual(eg.hud_scale, 0.75, places=2)
        self.assertTrue(eg.hud_fix_aspect)
        self.assertEqual(eg.blur_quality, 4)

    def test_from_dict_rejects_invalid_values(self) -> None:
        eg = load_enhanced_graphics({
            "enhanced_graphics": {
                "lod_mode": "bogus",
                "draw_distance_scale": "not-a-number",
                "fog_mode": "nope",
                "anisotropic_filtering": 99,
                "msaa_samples": 3,
                "fov_override": 20,
            }
        })
        self.assertEqual(eg.lod_mode, "default")
        self.assertEqual(eg.draw_distance_scale, 1.0)
        self.assertEqual(eg.fog_mode, "default")
        self.assertEqual(eg.anisotropic_filtering, 0)
        self.assertEqual(eg.msaa_samples, 0)
        self.assertEqual(eg.fov_override, 75)

    def test_build_linux_graphics_env_skips_when_default(self) -> None:
        self.assertEqual(build_linux_graphics_env(EnhancedGraphicsSettings()), {})

    def test_build_linux_graphics_env_prepends_ld_preload(self) -> None:
        if not sys.platform.startswith("linux"):
            self.skipTest("Linux-only env test")
        eg = EnhancedGraphicsSettings(
            lod_mode="max",
            draw_distance_scale=2.5,
            fog_mode="far",
            anisotropic_filtering=16,
            msaa_samples=8,
            texture_lod_bias=-0.5,
            fov_override=110,
            hud_scale=0.75,
            hud_fix_aspect=True,
            blur_quality=4,
        )
        fake_so = Path("/tmp/libpsygraphics.so")
        with patch("psychonauts_launcher.core.graphics.stage_linux_graphics_library", return_value=fake_so):
            env = build_linux_graphics_env(eg, existing_ld_preload="/usr/lib/libmangohud.so")
        self.assertEqual(env["PSY_GFX_LOD"], "max")
        self.assertEqual(env["PSY_GFX_DRAW_DIST"], "2.50")
        self.assertEqual(env["PSY_GFX_FOG"], "far")
        self.assertEqual(env["PSY_GFX_AF"], "16")
        self.assertEqual(env["PSY_GFX_MSAA"], "8")
        self.assertEqual(env["PSY_GFX_MIP_BIAS"], "-0.50")
        self.assertEqual(env["PSY_GFX_FOV"], "110")
        self.assertEqual(env["PSY_GFX_HUD_SCALE"], "0.75")
        self.assertEqual(env["PSY_GFX_HUD_ASPECT"], "1")
        self.assertEqual(env["PSY_GFX_BLUR_QUALITY"], "4")
        self.assertEqual(env["LD_PRELOAD"], "/tmp/libpsygraphics.so:/usr/lib/libmangohud.so")


if __name__ == "__main__":
    unittest.main()
