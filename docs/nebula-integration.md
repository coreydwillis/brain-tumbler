# Brain Tumbler in Nebula

[Nebula](https://github.com/coreydwillis/nebula-gog) can install Brain Tumbler as a companion app for *Psychonauts*. One entry covers single player and multiplayer, so multiplayer doesn't need a separate one.

Nebula's entry is in `nebula_app/core/companions.py`. It still has the Flatpak app ID of versions up to 2.0.3, `io.github.coreydwillis.PsychonautsLauncher`. Versions from 2.1.0 need this one:

```python
CompanionSpec(
    id="brain-tumbler",
    name="Brain Tumbler",
    description="Launcher and multiplayer for Psychonauts, with bug fixes and better graphics.",
    github_repo="coreydwillis/brain-tumbler",
    flatpak_app_id="io.github.coreydwillis.brain-tumbler",
    asset_suffix=".flatpak",
    match_titles=("psychonauts",),
    exclude_titles=("psychonauts 2", "psychonauts in the rhombus"),
    recommended_by_default=True,
    passes_game_dir_flag=True,
),
```

To use it before Nebula changes, put the same values in `~/.config/nebula/companions.json` as a list with one JSON object.
