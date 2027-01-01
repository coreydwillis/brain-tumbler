"""Gameplay options, and the list of tweaks that the game hooks run inside Psychonauts."""
from __future__ import annotations

from dataclasses import asdict, dataclass
from typing import Any

from .fixes import ModernizationFixes

# Percentages of the original game. The choices are the same in multiplayer (shared/tweaks/options.json).
PERCENT_CHOICES: dict[str, tuple[tuple[int, str], ...]] = {
    "damage_taken": ((0, "None"), (50, "0.5x"), (100, "1x"), (150, "1.5x"), (200, "2x"), (300, "3x"), (400, "4x")),
    "enemy_health": ((50, "0.5x"), (100, "1x"), (150, "1.5x"), (200, "2x"), (300, "3x"), (500, "5x")),
    "enemy_speed": ((75, "0.75x"), (100, "1x"), (125, "1.25x"), (150, "1.5x"), (200, "2x")),
    "gravity": ((50, "Moon"), (75, "Low"), (100, "Normal"), (150, "Heavy")),
    "player_speed": ((75, "Slow"), (100, "Normal"), (125, "Fast"), (150, "Turbo"), (200, "Hyper")),
    "player_size": ((55, "Tiny"), (75, "Small"), (100, "Normal"), (135, "Big"), (165, "Giant")),
}


@dataclass
class GameplaySettings:
    """Single-player options. The defaults are the original game."""

    standard_brain: bool = False
    hostile_camp_animals: bool = True
    protect_animals: bool = False
    grant_holiday_dinner: bool = False
    enemies_attack: bool = True
    enemy_health: int = 100
    enemy_speed: int = 100
    one_hit_ko: bool = False
    original_meat_circus: bool = False
    narrative_combat: bool = False
    gravity: int = 100
    player_speed: int = 100
    player_size: int = 100
    damage_taken: int = 100
    camera_shake: int = 100
    disable_camera_shake: bool = False
    regenerate_health: bool = False
    unlimited_lives: bool = False
    unlimited_ammo: bool = False
    unlock_powers: bool = False
    unlock_items: bool = False

    def to_dict(self) -> dict[str, Any]:
        return asdict(self)

    @classmethod
    def from_dict(cls, raw: Any) -> "GameplaySettings":
        d = cls()
        if not isinstance(raw, dict):
            return d
        percents = {
            name: raw[name] if raw.get(name) in [value for value, _ in choices] else getattr(d, name)
            for name, choices in PERCENT_CHOICES.items()
        }
        return cls(
            standard_brain=bool(raw.get("standard_brain", False)),
            hostile_camp_animals=bool(raw.get("hostile_camp_animals", d.hostile_camp_animals)),
            protect_animals=bool(raw.get("protect_animals", d.protect_animals)),
            grant_holiday_dinner=bool(raw.get("grant_holiday_dinner", d.grant_holiday_dinner)),
            enemies_attack=bool(raw.get("enemies_attack", d.enemies_attack)),
            one_hit_ko=bool(raw.get("one_hit_ko", d.one_hit_ko)),
            original_meat_circus=bool(raw.get("original_meat_circus", d.original_meat_circus)),
            narrative_combat=bool(raw.get("narrative_combat", d.narrative_combat)),
            camera_shake=raw["camera_shake"] if not isinstance(raw.get("camera_shake"), bool) and raw.get("camera_shake") in (0, 25, 50, 75, 100) else d.camera_shake,
            disable_camera_shake=bool(raw.get("disable_camera_shake", d.disable_camera_shake)),
            regenerate_health=bool(raw.get("regenerate_health", d.regenerate_health)),
            unlimited_lives=bool(raw.get("unlimited_lives", d.unlimited_lives)),
            unlimited_ammo=bool(raw.get("unlimited_ammo", d.unlimited_ammo)),
            unlock_powers=bool(raw.get("unlock_powers", d.unlock_powers)),
            unlock_items=bool(raw.get("unlock_items", d.unlock_items)),
            **percents,
        )


def load_gameplay_settings(cfg: dict[str, Any]) -> GameplaySettings:
    return GameplaySettings.from_dict(cfg.get("gameplay"))


def build_tweak_list(gameplay: GameplaySettings, fixes: ModernizationFixes) -> str:
    """Return the PSY_TWEAKS value, which is empty when the game should run unchanged.

    The names are the ones that shared/tweaks/tweaks.lua checks.
    """
    tweaks = (
        ("standard_brain", gameplay.standard_brain),
        ("shared_brain", not gameplay.standard_brain),
        ("peaceful_predators", not gameplay.hostile_camp_animals),
        ("protect_animals", gameplay.protect_animals),
        ("grant_holiday_dinner", gameplay.grant_holiday_dinner),
        ("peaceful_enemies", not gameplay.enemies_attack),
        ("one_hit_ko", gameplay.one_hit_ko),
        ("original_meat_circus", gameplay.original_meat_circus),
        ("narrative_combat", gameplay.narrative_combat),
        (f"damage_{gameplay.damage_taken}", gameplay.damage_taken != 100),
        (f"enemy_health_{gameplay.enemy_health}", gameplay.enemy_health != 100),
        (f"enemy_speed_{gameplay.enemy_speed}", gameplay.enemy_speed != 100),
        (f"gravity_{gameplay.gravity}", gameplay.gravity != 100),
        (f"player_speed_{gameplay.player_speed}", gameplay.player_speed != 100),
        (f"player_size_{gameplay.player_size}", gameplay.player_size != 100),
        (f"camera_shake_{gameplay.camera_shake}", gameplay.camera_shake != 100),
        ("disable_camera_shake", gameplay.disable_camera_shake),
        ("regenerate_health", gameplay.regenerate_health),
        ("unlimited_lives", gameplay.unlimited_lives),
        ("unlimited_ammo", gameplay.unlimited_ammo),
        ("unlock_powers", gameplay.unlock_powers),
        ("unlock_items", gameplay.unlock_items),
        ("fix_raz_lines", fixes.fix_raz_lines),
        ("fix_boyd_items", fixes.fix_boyd_items),
        ("fix_fred_props", fixes.fix_fred_props),
        ("fix_cleaver_fire", fixes.fix_cleaver_fire),
        ("fix_start_camera", fixes.fix_start_camera),
    )
    return ",".join(name for name, on in tweaks if on)
