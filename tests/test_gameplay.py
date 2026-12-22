"""Unit tests for the gameplay options, game bug fixes, and the tweak list sent to the game."""
from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from psychonauts_launcher.core.fixes import ModernizationFixes
from psychonauts_launcher.core.gameplay import (
    GameplaySettings,
    build_tweak_list,
    load_gameplay_settings,
)
from psychonauts_launcher.core.graphics import (
    EnhancedGraphicsSettings,
    build_linux_graphics_env,
    sync_windows_d3d9_proxy,
)

ROOT = Path(__file__).resolve().parents[1]
ALL_TWEAKS = (
    "peaceful_predators,protect_animals,half_damage,regenerate_health,unlimited_lives,unlimited_ammo,"
    "unlock_powers,unlock_items,fix_raz_lines,fix_boyd_items,fix_fred_props,fix_cleaver_fire"
)


def everything_on(damage: str = "half") -> tuple[GameplaySettings, ModernizationFixes]:
    gameplay = GameplaySettings(
        hostile_camp_animals=False,
        protect_animals=True,
        damage_taken=damage,
        regenerate_health=True,
        unlimited_lives=True,
        unlimited_ammo=True,
        unlock_powers=True,
        unlock_items=True,
    )
    fixes = ModernizationFixes(
        fix_raz_lines=True, fix_boyd_items=True, fix_fred_props=True, fix_cleaver_fire=True
    )
    return gameplay, fixes


class TestGameplay(unittest.TestCase):
    def test_defaults_leave_the_game_alone(self) -> None:
        self.assertEqual(build_tweak_list(GameplaySettings(), ModernizationFixes()), "")
        self.assertEqual(load_gameplay_settings({}), GameplaySettings())

    def test_every_option_adds_its_tweak(self) -> None:
        self.assertEqual(build_tweak_list(*everything_on()), ALL_TWEAKS)
        self.assertIn("no_damage", build_tweak_list(*everything_on("none")).split(","))

    def test_settings_survive_a_save(self) -> None:
        gameplay, fixes = everything_on("none")
        self.assertEqual(GameplaySettings.from_dict(gameplay.to_dict()), gameplay)
        self.assertEqual(ModernizationFixes.from_dict(fixes.to_dict()), fixes)

    def test_bad_values_fall_back_to_defaults(self) -> None:
        self.assertEqual(GameplaySettings.from_dict({"damage_taken": "double"}), GameplaySettings())
        self.assertEqual(GameplaySettings.from_dict(["nope"]), GameplaySettings())

    def test_the_game_script_knows_every_name(self) -> None:
        script = (ROOT / "native/shared/tweaks.lua").read_text(encoding="utf-8")
        for name in ALL_TWEAKS.split(",") + ["no_damage"]:
            self.assertIn(name, script)

    def test_every_platform_sends_every_name(self) -> None:
        for source in (
            "platforms/windows/launcher/LauncherCore.cs",
            "platforms/macos/Sources/PsychonautsLauncherApp.swift",
        ):
            text = (ROOT / source).read_text(encoding="utf-8")
            for name in ALL_TWEAKS.split(",") + ["no_damage"]:
                self.assertIn(f'"{name}"', text, source)

    def test_every_name_fits_in_the_game(self) -> None:
        # psytweaks.h keeps the list in 256 bytes, with a comma at each end and a zero after it.
        self.assertLess(len(ALL_TWEAKS) + 3, 256)

    def test_embedded_script_is_up_to_date(self) -> None:
        result = subprocess.run(
            [sys.executable, str(ROOT / "scripts/embed_tweaks.py"), "--check"],
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


class TestTweaksReachTheGame(unittest.TestCase):
    def test_linux_loads_the_library_for_tweaks_alone(self) -> None:
        graphics = "psychonauts_launcher.core.graphics"
        with patch(f"{graphics}.sys.platform", "linux"), patch(
            f"{graphics}.stage_linux_graphics_library", return_value=Path("/tmp/libpsygraphics.so")
        ):
            self.assertEqual(build_linux_graphics_env(EnhancedGraphicsSettings()), {})
            env = build_linux_graphics_env(EnhancedGraphicsSettings(), tweaks="protect_animals")
        self.assertEqual(env["PSY_TWEAKS"], "protect_animals")
        self.assertIn("libpsygraphics.so", env["LD_PRELOAD"])

    def test_windows_proxy_comes_and_goes_with_tweaks(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "psygraphics_d3d9.dll"
            source.write_bytes(b"MZ PSYGRAPHICS_D3D9_PROXY_V1")
            game = Path(tmp) / "game"
            game.mkdir()
            with patch(
                "psychonauts_launcher.core.graphics.find_windows_d3d9_proxy", return_value=source
            ):
                self.assertTrue(sync_windows_d3d9_proxy(game, EnhancedGraphicsSettings(), "half_damage"))
                self.assertIn("PSY_TWEAKS=half_damage", (game / "psygraphics.ini").read_text().splitlines())
                sync_windows_d3d9_proxy(game, EnhancedGraphicsSettings())
            self.assertEqual(list(game.iterdir()), [])


if __name__ == "__main__":
    unittest.main()
