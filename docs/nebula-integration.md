# Integrating `psycoopdx` into `nebula-gog`

`psycoopdx` ships a GTK4/libadwaita Flatpak companion (`io.github.coreydwillis.PsyCoopDX`) built with `packaging/flatpak.sh` and attached to every GitHub Release as `PsyCoopDX_<version>_Linux.flatpak`, matching `coreydwillis/nebula-gog`'s `CompanionSpec` pipeline.

## 1. `CompanionSpec` Entry for `nebula_app/core/companions.py`

```python
CompanionSpec(
    id="psycoopdx",
    name="psycoopdx (Online Multiplayer)",
    description=(
        "Online cooperative & multiplayer mod for Psychonauts (2005) inspired by "
        "sm64coopdx — independent level exploration, shared progression, Hide & Seek, "
        "Tag, and playable characters."
    ),
    github_repo="coreydwillis/psycoopdx",
    flatpak_app_id="io.github.coreydwillis.PsyCoopDX",
    asset_suffix=".flatpak",
    match_titles=("psychonauts",),
    exclude_titles=("psychonauts 2", "psychonauts in the rhombus"),
    recommended_by_default=False,  # Optional add-on alongside Psychonauts Launcher
    passes_game_dir_flag=True,
),
```

> [!NOTE]
> **Multi-Companion Support in `nebula-gog`:**
> Currently `nebula_app/core/companions.py`'s `find_companion_for_game()` returns only the *first* matching `CompanionSpec` (which is `psychonauts-launcher` for *Psychonauts*). Adding `find_companions_for_game()` (returning a `list[CompanionSpec]`) in `nebula-gog` will allow *Psychonauts* to display **both** `Psychonauts Launcher` (recommended) and `psycoopdx` (optional add-on) in the game detail view and install wizard!

## 2. Testing Immediately via `~/.config/nebula/companions.json`

```json
[
  {
    "id": "psycoopdx",
    "name": "psycoopdx (Online Multiplayer)",
    "description": "Online co-op, Hide & Seek, Tag, and playable characters for Psychonauts (2005).",
    "github_repo": "coreydwillis/psycoopdx",
    "flatpak_app_id": "io.github.coreydwillis.PsyCoopDX",
    "asset_suffix": ".flatpak",
    "match_titles": ["psychonauts"],
    "exclude_titles": ["psychonauts 2", "psychonauts in the rhombus"],
    "recommended_by_default": false,
    "passes_game_dir_flag": true
  }
]
```
