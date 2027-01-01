"""Unit tests for the gameplay options, game bug fixes, and the tweak list sent to the game."""
from __future__ import annotations

import json
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from brain_tumbler.core.fixes import ModernizationFixes
from brain_tumbler.core.gameplay import (
    PERCENT_CHOICES,
    GameplaySettings,
    build_tweak_list,
    load_gameplay_settings,
)
from brain_tumbler.core.graphics import (
    EnhancedGraphicsSettings,
    build_linux_graphics_env,
    sync_windows_d3d9_proxy,
)

ROOT = Path(__file__).resolve().parents[1]
ALL_TWEAKS = (
    "shared_brain,peaceful_predators,protect_animals,peaceful_enemies,one_hit_ko,original_meat_circus,narrative_combat,damage_150,enemy_health_500,enemy_speed_150,"
    "gravity_150,player_speed_200,player_size_165,disable_camera_shake,regenerate_health,unlimited_lives,unlimited_ammo,"
    "unlock_powers,unlock_items,fix_raz_lines,fix_boyd_items,fix_fred_props,fix_cleaver_fire,fix_start_camera"
)
OPTIONS = json.loads((ROOT.parent / "shared/tweaks/options.json").read_text(encoding="utf-8"))["options"]


def everything_on(damage: int = 150) -> tuple[GameplaySettings, ModernizationFixes]:
    gameplay = GameplaySettings(
        hostile_camp_animals=False,
        protect_animals=True,
        enemies_attack=False,
        enemy_health=500,
        enemy_speed=150,
        one_hit_ko=True,
        original_meat_circus=True,
        narrative_combat=True,
        gravity=150,
        player_speed=200,
        player_size=165,
        damage_taken=damage,
        disable_camera_shake=True,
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


def names(tweaks: str) -> list[str]:
    """The option names in a list, without the percentages."""
    return [re.sub(r"_\d+$", "", tweak) for tweak in tweaks.split(",")]


class TestGameplay(unittest.TestCase):
    def test_defaults_only_fix_bugs(self) -> None:
        self.assertEqual(build_tweak_list(GameplaySettings(), ModernizationFixes()),
                         "shared_brain,fix_raz_lines,fix_boyd_items,fix_fred_props,fix_cleaver_fire,fix_start_camera")
        self.assertEqual(load_gameplay_settings({}), GameplaySettings())

    def test_standard_brain_omits_shared_brain(self) -> None:
        settings = GameplaySettings(standard_brain=True)
        tweaks = build_tweak_list(settings, ModernizationFixes()).split(",")
        self.assertIn("standard_brain", tweaks)
        self.assertNotIn("shared_brain", tweaks)

    def test_every_option_adds_its_tweak(self) -> None:
        self.assertEqual(build_tweak_list(*everything_on()), ALL_TWEAKS)
        self.assertIn("damage_0", build_tweak_list(*everything_on(0)).split(","))

    def test_settings_survive_a_save(self) -> None:
        gameplay, fixes = everything_on(0)
        self.assertEqual(GameplaySettings.from_dict(gameplay.to_dict()), gameplay)
        self.assertEqual(ModernizationFixes.from_dict(fixes.to_dict()), fixes)

    def test_bad_values_fall_back_to_defaults(self) -> None:
        self.assertEqual(GameplaySettings.from_dict({"damage_taken": "double", "camera_shake": 37, "gravity": 51, "player_size": [55]}), GameplaySettings())
        self.assertEqual(GameplaySettings.from_dict(["nope"]), GameplaySettings())

    def test_camera_shake_intensity(self) -> None:
        settings = GameplaySettings(camera_shake=50)
        self.assertEqual(GameplaySettings.from_dict(settings.to_dict()).camera_shake, 50)
        self.assertIn("camera_shake_50", build_tweak_list(settings, ModernizationFixes()).split(","))
        self.assertNotIn("camera_shake_100", build_tweak_list(GameplaySettings(), ModernizationFixes()).split(","))
        self.assertEqual(GameplaySettings.from_dict({"camera_shake": False}).camera_shake, 100)
        win = (ROOT / "platforms/windows/launcher/LauncherCore.cs").read_text(encoding="utf-8")
        self.assertIn('if (CameraShake != 100) on.Add("camera_shake_" + CameraShake);', win)
        self.assertIn('{ "camera_shake", gameplay.CameraShake }', win)
        self.assertIn('gameplay.CameraShake = GameplayData.Percent(g, "camera_shake", GameplayData.CameraShakeChoices);', win)
        mac = (ROOT / "platforms/macos/Sources/BrainTumblerApp.swift").read_text(encoding="utf-8")
        self.assertIn('("camera_shake_\\(camera_shake)", camera_shake != 100),', mac)
        self.assertIn('"camera_shake": gameplay.camera_shake,', mac)
        self.assertIn('if let v = g["camera_shake"] as? Int, [0, 25, 50, 75, 100].contains(v) { gameplay.camera_shake = v }', mac)

    def test_the_game_script_knows_every_name(self) -> None:
        script = (ROOT.parent / "shared/tweaks/tweaks.lua").read_text(encoding="utf-8")
        for name in names(ALL_TWEAKS):
            if name == "shared_brain":  # handled by the native loader
                continue
            self.assertIn(f'"{name}"', script)

    def test_every_platform_sends_every_name(self) -> None:
        for source in (
            "platforms/windows/launcher/LauncherCore.cs",
            "platforms/macos/Sources/BrainTumblerApp.swift",
        ):
            text = (ROOT / source).read_text(encoding="utf-8")
            for name in names(ALL_TWEAKS):
                self.assertTrue(f'"{name}"' in text or f'"{name}_' in text, f"{name} in {source}")

    def test_every_name_fits_in_the_game(self) -> None:
        # psytweaks.h keeps the list in 512 bytes, with a comma at each end and a zero after it.
        self.assertLess(len(ALL_TWEAKS) + 3, 512)

    def test_the_shared_list_has_every_option(self) -> None:
        listed = [option["launcher"] for option in OPTIONS]
        for name in names(ALL_TWEAKS):
            if name == "shared_brain":  # internal launcher flag
                continue
            self.assertIn("fix_" if name.startswith("fix_") else name, listed)
        self.assertEqual(len(listed), len({name for name in listed}))

    def test_every_platform_has_every_shared_option(self) -> None:
        for source in (
            "brain_tumbler/ui/window.py",
            "platforms/windows/launcher/LauncherForm.cs",
            "platforms/macos/Sources/BrainTumblerApp.swift",
        ):
            text = (ROOT / source).read_text(encoding="utf-8")
            for option in OPTIONS:
                self.assertIn(f'"{option["name"]}"', text, source)

    def test_every_platform_has_the_shared_choices(self) -> None:
        windows = (ROOT / "platforms/windows/launcher/LauncherCore.cs").read_text(encoding="utf-8")
        form = (ROOT / "platforms/windows/launcher/LauncherForm.cs").read_text(encoding="utf-8")
        mac = (ROOT / "platforms/macos/Sources/BrainTumblerApp.swift").read_text(encoding="utf-8")
        for option in OPTIONS:
            if "choices" not in option:
                continue
            name = "damage_taken" if option["launcher"] == "damage" else option["launcher"]
            choices = tuple((value, label) for value, label in option["choices"])
            self.assertEqual(PERCENT_CHOICES[name], choices)
            pairs = ", ".join(f'({value}, "{label}")' for value, label in choices)
            self.assertIn(f'"{name}": [{pairs}]', mac)
            title = "".join(word.capitalize() for word in name.split("_"))
            values = ", ".join(str(value) for value, _ in choices)
            self.assertIn(f"{title}Choices = {{ {values} }};", windows)
            labels = ", ".join(f'"{label}"' for _, label in choices)
            self.assertRegex(form, re.escape(f"new[] {{ {labels} }}, out cb{title})"))

    def test_embedded_script_is_up_to_date(self) -> None:
        result = subprocess.run(
            [sys.executable, str(ROOT / "scripts/embed_tweaks.py"), "--check"],
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


class TestTweaksReachTheGame(unittest.TestCase):
    def test_linux_loads_the_library_for_tweaks_alone(self) -> None:
        graphics = "brain_tumbler.core.graphics"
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
                "brain_tumbler.core.graphics.find_windows_d3d9_proxy", return_value=source
            ):
                self.assertTrue(sync_windows_d3d9_proxy(game, EnhancedGraphicsSettings(), "protect_animals"))
                self.assertIn("PSY_TWEAKS=protect_animals", (game / "psygraphics.ini").read_text().splitlines())
                sync_windows_d3d9_proxy(game, EnhancedGraphicsSettings())
            self.assertEqual(list(game.iterdir()), [])

    def test_grant_holiday_dinner(self) -> None:
        self.assertFalse(GameplaySettings().grant_holiday_dinner)
        self.assertNotIn("grant_holiday_dinner", build_tweak_list(GameplaySettings(), ModernizationFixes()))
        enabled = GameplaySettings.from_dict({"grant_holiday_dinner": True})
        self.assertTrue(enabled.grant_holiday_dinner)
        self.assertIn("grant_holiday_dinner", build_tweak_list(enabled, ModernizationFixes()))
        script = Path(__file__).resolve().parents[2] / "shared" / "tweaks" / "tweaks.lua"
        self.assertIn('UnlockAchievement("ACH_HOLIDAY_DINNER")', script.read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
