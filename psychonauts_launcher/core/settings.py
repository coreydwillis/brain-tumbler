"""DisplaySettings.ini reader/writer, game auto-discovery, and launcher execution."""
from __future__ import annotations

import json
import os
import shlex
import subprocess
from dataclasses import dataclass
from pathlib import Path
from typing import Any

PRESET_RESOLUTIONS: tuple[tuple[int, int, str], ...] = (
    (1280, 720, "1280 × 720 (720p)"),
    (1280, 800, "1280 × 800 (16:10 / Handheld)"),
    (1920, 1080, "1920 × 1080 (1080p)"),
    (2560, 1440, "2560 × 1440 (1440p)"),
    (3840, 2160, "3840 × 2160 (4K)"),
)


@dataclass
class DisplaySettings:
    screen_width: int = 1920
    screen_height: int = 1080
    fullscreen: bool = True
    vsync: bool = True
    fsaa: bool = True
    fsfx: bool = True
    advanced_shading: bool = True
    shadows: bool = True
    gamma_correction: float = 1.0


def launcher_config_path() -> Path:
    base = Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config")
    path = base / "psychonauts-launcher" / "config.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    return path


def load_launcher_config() -> dict[str, Any]:
    defaults = {
        "game_dir": "",
        "video_driver": "auto",  # "auto" | "x11" | "wayland"
        "use_gamescope": True,   # Fixes Wayland HiDPI zoom/crop & fullscreen on Bazzite/SteamOS
        "extra_args": "",
    }
    p = launcher_config_path()
    if p.is_file():
        try:
            data = json.loads(p.read_text(encoding="utf-8"))
            if isinstance(data, dict):
                defaults.update(data)
        except (OSError, ValueError):
            pass
    return defaults


def save_launcher_config(cfg: dict[str, Any]) -> None:
    p = launcher_config_path()
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(json.dumps(cfg, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def display_settings_path() -> Path:
    """Host Psychonauts DisplaySettings.ini path (~/.local/share/Psychonauts/).

    Uses Path.home() directly instead of XDG_DATA_HOME because Flatpak redirects
    XDG_DATA_HOME into ~/.var/app/<app-id>/data, whereas the native game always
    reads ~/.local/share/Psychonauts/DisplaySettings.ini on the host.
    """
    override = os.environ.get("PSYCHONAUTS_INI_PATH")
    if override:
        return Path(override)
    return Path.home() / ".local" / "share" / "Psychonauts" / "DisplaySettings.ini"


def _parse_bool(val: str, default: bool) -> bool:
    low = val.strip().lower()
    if low in ("true", "1", "yes"):
        return True
    if low in ("false", "0", "no"):
        return False
    return default


def load_display_settings(path: Path | None = None) -> DisplaySettings:
    settings = DisplaySettings()
    ini_path = path or display_settings_path()
    if not ini_path.is_file():
        return settings

    kv: dict[str, str] = {}
    for line in ini_path.read_text(encoding="utf-8", errors="replace").splitlines():
        stripped = line.strip()
        if not stripped or stripped.startswith(("#", ";", "[")) or "=" not in stripped:
            continue
        key, val = stripped.split("=", 1)
        kv[key.strip().lower()] = val.strip()

    try:
        if "screenwidth" in kv:
            settings.screen_width = max(640, int(kv["screenwidth"]))
        if "screenheight" in kv:
            settings.screen_height = max(480, int(kv["screenheight"]))
        if "gammacorrection" in kv:
            settings.gamma_correction = max(0.5, min(2.0, float(kv["gammacorrection"])))
    except ValueError:
        pass

    if "fullscreen" in kv:
        settings.fullscreen = _parse_bool(kv["fullscreen"], settings.fullscreen)
    if "vsync" in kv:
        settings.vsync = _parse_bool(kv["vsync"], settings.vsync)
    if "fsaa" in kv:
        settings.fsaa = _parse_bool(kv["fsaa"], settings.fsaa)
    if "fsfx" in kv:
        settings.fsfx = _parse_bool(kv["fsfx"], settings.fsfx)
    if "advancedshading" in kv:
        settings.advanced_shading = _parse_bool(kv["advancedshading"], settings.advanced_shading)
    if "shadows" in kv:
        settings.shadows = _parse_bool(kv["shadows"], settings.shadows)
    return settings


def save_display_settings(
    settings: DisplaySettings,
    path: Path | None = None,
    game_dir: Path | str | None = None,
) -> Path:
    ini_path = path or display_settings_path()
    ini_path.parent.mkdir(parents=True, exist_ok=True)

    def _b(v: bool) -> str:
        return "true" if v else "false"

    content = (
        "[DisplaySettings]\n"
        f"ScreenWidth={int(settings.screen_width)}\n"
        f"ScreenHeight={int(settings.screen_height)}\n"
        f"FullScreen={_b(settings.fullscreen)}\n"
        f"VSync={_b(settings.vsync)}\n"
        f"FSAA={_b(settings.fsaa)}\n"
        f"FSFX={_b(settings.fsfx)}\n"
        f"AdvancedShading={_b(settings.advanced_shading)}\n"
        f"Shadows={_b(settings.shadows)}\n"
        f"GammaCorrection={settings.gamma_correction:.6f}\n"
    )
    ini_path.write_text(content, encoding="utf-8")

    # Also mirror into <game_dir>/game/DisplaySettings.ini if writable (helps some installs)
    if path is None and game_dir:
        g = Path(game_dir)
        mirror = (g / "game" / "DisplaySettings.ini") if (g / "game").is_dir() else (g / "DisplaySettings.ini")
        try:
            if mirror.parent.is_dir():
                mirror.write_text(content, encoding="utf-8")
        except OSError:
            pass
    return ini_path


def find_game_dir() -> Path | None:
    """Searches common install folders for Psychonauts."""
    home = Path.home()
    candidates = [
        home / "Games" / "GOG" / "Psychonauts",
        home / "Games" / "Psychonauts",
        home / "GOG Games" / "Psychonauts",
        home / ".local/share/Steam/steamapps/common/Psychonauts",
        home / ".steam/root/steamapps/common/Psychonauts",
    ]
    for cand in candidates:
        if is_valid_game_dir(cand):
            return cand
    return None


def is_valid_game_dir(path: Path | str | None) -> bool:
    if not path:
        return False
    p = Path(path)
    return (p / "start.sh").is_file() or (p / "Psychonauts").is_file() or (p / "game" / "Psychonauts").is_file()


def gamescope_available() -> bool:
    """Checks whether gamescope is installed on the host."""
    cmd = ["flatpak-spawn", "--host", "which", "gamescope"] if Path("/.flatpak-info").exists() else ["which", "gamescope"]
    try:
        res = subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
        return res.returncode == 0
    except OSError:
        return False


def build_launch_command(
    exe: Path,
    settings: DisplaySettings,
    *,
    video_driver: str = "auto",
    use_gamescope: bool = False,
    output_size: tuple[int, int] | None = None,
    extra_args: str = "",
) -> tuple[list[str], dict[str, str]]:
    """Builds (argv, env_overrides) for launching Psychonauts."""
    raw_cmd = [str(exe)]
    if extra_args.strip():
        raw_cmd.extend(shlex.split(extra_args.strip()))

    env_overrides: dict[str, str] = {}
    if use_gamescope:
        out_w, out_h = output_size or (settings.screen_width, settings.screen_height)
        gs_cmd = [
            "gamescope",
            "-w", str(int(settings.screen_width)),
            "-h", str(int(settings.screen_height)),
            "-W", str(int(out_w)),
            "-H", str(int(out_h)),
            "--force-grab-cursor",
        ]
        if settings.fullscreen:
            gs_cmd.append("-f")
        gs_cmd.append("--")
        gs_cmd.extend(raw_cmd)
        # Inside gamescope, SDL should always talk to gamescope's XWayland display.
        env_overrides["SDL_VIDEODRIVER"] = "x11"
        return gs_cmd, env_overrides

    if video_driver in ("x11", "wayland"):
        env_overrides["SDL_VIDEODRIVER"] = video_driver
    return raw_cmd, env_overrides


def launch_psychonauts(
    game_dir: Path,
    settings: DisplaySettings | None = None,
    video_driver: str = "auto",
    use_gamescope: bool = True,
    output_size: tuple[int, int] | None = None,
    extra_args: str = "",
) -> subprocess.Popen:
    game_dir = Path(game_dir)
    if (game_dir / "start.sh").is_file():
        exe = game_dir / "start.sh"
        cwd = game_dir
    elif (game_dir / "game" / "Psychonauts").is_file():
        exe = game_dir / "game" / "Psychonauts"
        cwd = game_dir / "game"
    elif (game_dir / "Psychonauts").is_file():
        exe = game_dir / "Psychonauts"
        cwd = game_dir
    else:
        raise RuntimeError(f"Could not find Psychonauts executable in {game_dir}")

    exe.chmod(exe.stat().st_mode | 0o755)
    active_settings = settings or load_display_settings()
    enable_gs = bool(use_gamescope) and gamescope_available()
    raw_cmd, env_overrides = build_launch_command(
        exe,
        active_settings,
        video_driver=video_driver,
        use_gamescope=enable_gs,
        output_size=output_size,
        extra_args=extra_args,
    )

    if Path("/.flatpak-info").exists():
        cmd = ["flatpak-spawn", "--host", f"--directory={cwd}"]
        for k, v in env_overrides.items():
            cmd.append(f"--env={k}={v}")
        cmd.extend(raw_cmd)
        return subprocess.Popen(cmd, cwd=str(cwd))

    env = dict(os.environ, **env_overrides)
    return subprocess.Popen(raw_cmd, cwd=str(cwd), env=env)
