# Psychonauts Launcher

A clean pre-launch settings and compatibility configurator for **Psychonauts (2005)**.

## Features

- **Display Configuration** — Set resolution (presets + custom), Fullscreen/Windowed mode, VSync, and Gamma directly in `DisplaySettings.ini` before launching the game.
- **Graphics Quality** — Toggle Shadows, Anti-Aliasing (`FSAA`), Full-Screen Effects (`FSFX`), and Advanced Shading.
- **Compatibility & Launch Options** — Auto-detects GOG and Steam installs, supports SDL video driver selection (`Auto`, `X11`, `Wayland`), and custom launch arguments.
- **Nebula Integration** — Recommended automatically when installing or viewing Psychonauts in [Nebula](https://github.com/coreydwillis/nebula-gog).

## Running Tests

```bash
python3 -m unittest discover -s tests -v
```
