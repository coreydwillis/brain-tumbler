# Brain Tumbler in Nebula

[Nebula](https://github.com/coreydwillis/nebula-gog) can install Brain Tumbler as a companion app for *Psychonauts*. One entry covers single player and multiplayer, so it doesn't need a separate one for psycoopdx.

The entry in `nebula_app/core/companions.py`:

```python
CompanionSpec(
    id="psychonauts-launcher",
    name="Brain Tumbler",
    description="Launcher and multiplayer for Psychonauts, with bug fixes and better graphics.",
    github_repo="coreydwillis/brain-tumbler",
    flatpak_app_id="io.github.coreydwillis.PsychonautsLauncher",
    asset_suffix=".flatpak",
    match_titles=("psychonauts",),
    exclude_titles=("psychonauts 2", "psychonauts in the rhombus"),
    recommended_by_default=True,
    passes_game_dir_flag=True,
),
```

To try it before Nebula has it, put the same values in `~/.config/nebula/companions.json` as a list with one JSON object.
