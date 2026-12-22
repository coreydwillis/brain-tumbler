"""Gameplay options, and the list of tweaks that the game hooks run inside Psychonauts."""
from __future__ import annotations

from dataclasses import asdict, dataclass
from typing import Any

from .fixes import ModernizationFixes

DAMAGE_LEVELS: tuple[tuple[str, str], ...] = (
    ("normal", "Normal"),
    ("half", "Half"),
    ("none", "None"),
)
_VALID_DAMAGE_LEVELS = {k for k, _ in DAMAGE_LEVELS}


@dataclass
class GameplaySettings:
    """Single-player options. The defaults are the original game."""

    hostile_camp_animals: bool = True
    protect_animals: bool = False
    damage_taken: str = "normal"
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
        damage = str(raw.get("damage_taken", d.damage_taken)).strip().lower()
        return cls(
            hostile_camp_animals=bool(raw.get("hostile_camp_animals", d.hostile_camp_animals)),
            protect_animals=bool(raw.get("protect_animals", d.protect_animals)),
            damage_taken=damage if damage in _VALID_DAMAGE_LEVELS else d.damage_taken,
            regenerate_health=bool(raw.get("regenerate_health", d.regenerate_health)),
            unlimited_lives=bool(raw.get("unlimited_lives", d.unlimited_lives)),
            unlimited_ammo=bool(raw.get("unlimited_ammo", d.unlimited_ammo)),
            unlock_powers=bool(raw.get("unlock_powers", d.unlock_powers)),
            unlock_items=bool(raw.get("unlock_items", d.unlock_items)),
        )


def load_gameplay_settings(cfg: dict[str, Any]) -> GameplaySettings:
    return GameplaySettings.from_dict(cfg.get("gameplay"))


def build_tweak_list(gameplay: GameplaySettings, fixes: ModernizationFixes) -> str:
    """Return the PSY_TWEAKS value, which is empty when the game should run unchanged.

    The names are the ones that native/shared/tweaks.lua checks.
    """
    tweaks = (
        ("peaceful_predators", not gameplay.hostile_camp_animals),
        ("protect_animals", gameplay.protect_animals),
        ("half_damage", gameplay.damage_taken == "half"),
        ("no_damage", gameplay.damage_taken == "none"),
        ("regenerate_health", gameplay.regenerate_health),
        ("unlimited_lives", gameplay.unlimited_lives),
        ("unlimited_ammo", gameplay.unlimited_ammo),
        ("unlock_powers", gameplay.unlock_powers),
        ("unlock_items", gameplay.unlock_items),
        ("fix_raz_lines", fixes.fix_raz_lines),
        ("fix_boyd_items", fixes.fix_boyd_items),
        ("fix_fred_props", fixes.fix_fred_props),
        ("fix_cleaver_fire", fixes.fix_cleaver_fire),
    )
    return ",".join(name for name, on in tweaks if on)
