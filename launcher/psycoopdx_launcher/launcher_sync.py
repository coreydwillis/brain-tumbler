from __future__ import annotations

"""
Automatically detects and inherits settings & modernization fixes configured in
Psychonauts Launcher (https://github.com/coreydwillis/psychonauts-launcher) when
installed on the same system, so multiplayer sessions keep the user's display,
audio, gamescope, camera, and controller fixes.
"""

import json
import os
import shlex
import subprocess
from dataclasses import dataclass
from pathlib import Path
from typing import Any


@dataclass
class PsychonautsLauncherSettings:
    found: bool = False
    source_path: Path | None = None
    game_dir: str = ""
    video_driver: str = "auto"  # "auto" | "x11" | "wayland"
    use_gamescope: bool = True
    extra_args: str = ""

    # Universal profile .ini fixes
    uninvert_camera: bool = True
    disable_smart_camera: bool = False
    fix_controller_spin: bool = True

    # Linux-specific fixes
    linux_use_system_openal: bool = False
    linux_audio_driver: str = "auto"  # SDL 1.2 drivers: "auto" | "pulse" | "alsa"


def candidate_launcher_config_paths() -> list[Path]:
    """Returns native & Flatpak config.json locations for Psychonauts Launcher on Linux."""
    candidates: list[Path] = []
    xdg = os.environ.get("XDG_CONFIG_HOME")
    if xdg:
        candidates.append(Path(xdg) / "psychonauts-launcher" / "config.json")
    candidates.extend(
        [
            Path.home() / ".config" / "psychonauts-launcher" / "config.json",
            Path.home()
            / ".var"
            / "app"
            / "io.github.coreydwillis.PsychonautsLauncher"
            / "config"
            / "psychonauts-launcher"
            / "config.json",
        ]
    )
    # Deduplicate preserving order
    out: list[Path] = []
    seen: set[str] = set()
    for p in candidates:
        k = str(p)
        if k not in seen:
            seen.add(k)
            out.append(p)
    return out


def load_psychonauts_launcher_settings(
    explicit_paths: list[Path] | None = None,
) -> PsychonautsLauncherSettings:
    """Loads the most recently modified Psychonauts Launcher config.json if installed."""
    paths = explicit_paths if explicit_paths is not None else candidate_launcher_config_paths()
    existing: list[tuple[float, Path]] = []
    for p in paths:
        try:
            if p.is_file():
                existing.append((p.stat().st_mtime, p))
        except OSError:
            continue
    if not existing:
        return PsychonautsLauncherSettings(found=False)

    # Prefer configs that explicitly store a "fixes" dict, breaking ties by newest mtime
    parsed_candidates: list[tuple[int, float, Path, dict[str, Any]]] = []
    for mtime, path in existing:
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            continue
        if not isinstance(data, dict):
            continue
        has_fixes = 1 if isinstance(data.get("fixes"), dict) else 0
        parsed_candidates.append((has_fixes, mtime, path, data))

    parsed_candidates.sort(key=lambda item: (item[0], item[1]), reverse=True)
    for _has_fixes, _mtime, path, data in parsed_candidates:
        fixes: dict[str, Any] = data.get("fixes") if isinstance(data.get("fixes"), dict) else {}
        video = str(data.get("video_driver", "auto")).strip().lower()
        if video not in ("auto", "x11", "wayland"):
            video = "auto"
        audio = str(fixes.get("linux_audio_driver", "auto")).strip().lower()
        # Native Linux Psychonauts uses SDL 1.2 ("pulse" or "alsa"); map SDL2 names safely
        if audio == "pulseaudio":
            audio = "pulse"
        elif audio == "pipewire":
            audio = "auto"
        elif audio not in ("auto", "pulse", "alsa"):
            audio = "auto"
        return PsychonautsLauncherSettings(
            found=True,
            source_path=path,
            game_dir=str(data.get("game_dir", "") or "").strip(),
            video_driver=video,
            use_gamescope=bool(data.get("use_gamescope", True)),
            extra_args=str(data.get("extra_args", "") or "").strip(),
            uninvert_camera=bool(fixes.get("uninvert_camera", True)),
            disable_smart_camera=bool(fixes.get("disable_smart_camera", False)),
            fix_controller_spin=bool(fixes.get("fix_controller_spin", True)),
            linux_use_system_openal=bool(fixes.get("linux_use_system_openal", False)),
            linux_audio_driver=audio,
        )
    return PsychonautsLauncherSettings(found=False)


def _find_profile_inis(data_dir: Path | None, game_dir: Path | None) -> list[Path]:
    roots: list[Path] = []
    if data_dir:
        roots.append(data_dir / "Profiles")
    if game_dir:
        roots.append(game_dir / "Profiles")
        roots.append(game_dir.parent / "Profiles")
    found: list[Path] = []
    seen: set[Path] = set()
    for root in roots:
        if not root.is_dir():
            continue
        for ini in sorted(root.rglob("*.ini")):
            if not ini.is_file():
                continue
            try:
                res = ini.resolve()
            except OSError:
                res = ini
            if res not in seen:
                seen.add(res)
                found.append(ini)
    return found


def patch_profile_ini(ini_path: Path, settings: PsychonautsLauncherSettings) -> bool:
    """Applies Psychonauts Launcher's profile .ini camera/controller fixes non-destructively."""
    global_updates: dict[str, str] = {}
    if settings.uninvert_camera:
        # In Psychonauts (2005), true = modern uninverted 3rd-person camera; InvertFPCam=false = normal 1st-person
        global_updates["InvertCamVert"] = "true"
        global_updates["InvertCamHoriz"] = "true"
        global_updates["InvertFPCam"] = "false"
    if settings.disable_smart_camera:
        global_updates["SmartCamera"] = "false"

    input_updates: dict[str, str] = {}
    if settings.fix_controller_spin:
        input_updates["LookUp_Alt"] = "JoyRotY"
        input_updates["LookDown_Alt"] = "JoyRotY"
        input_updates["LookLeft_Alt"] = "JoyRotX"
        input_updates["LookRight_Alt"] = "JoyRotX"

    if not global_updates and not input_updates:
        return False

    raw = ini_path.read_bytes().decode("utf-8", errors="replace")
    newline = "\r\n" if "\r\n" in raw else "\n"
    trailing_nl = raw.endswith(("\n", "\r"))
    lines = raw.splitlines()

    section_targets = {"global": global_updates, "input": input_updates}
    lower_maps = {
        sec: {k.lower(): (k, v) for k, v in vals.items()}
        for sec, vals in section_targets.items()
    }
    applied: dict[str, set[str]] = {"global": set(), "input": set()}

    new_lines: list[str] = []
    current_sec: str | None = None

    def flush_missing(sec: str | None) -> None:
        if sec not in section_targets:
            return
        missing = [
            f"{k}={v}"
            for k, v in section_targets[sec].items()
            if k.lower() not in applied[sec]
        ]
        if not missing:
            return
        insert_at = len(new_lines)
        while insert_at > 0 and new_lines[insert_at - 1].strip() == "":
            insert_at -= 1
        for offset, entry in enumerate(missing):
            new_lines.insert(insert_at + offset, entry)
        for k in section_targets[sec]:
            applied[sec].add(k.lower())

    for line in lines:
        stripped = line.strip()
        if stripped.startswith("[") and stripped.endswith("]"):
            flush_missing(current_sec)
            current_sec = stripped[1:-1].strip().lower()
            new_lines.append(line)
            continue
        if current_sec in lower_maps and "=" in line and not stripped.startswith(("#", ";")):
            key_part, _ = line.split("=", 1)
            key_low = key_part.strip().lower()
            if key_low in lower_maps[current_sec]:
                canon_key, new_val = lower_maps[current_sec][key_low]
                new_lines.append(f"{canon_key}={new_val}")
                applied[current_sec].add(key_low)
                continue
        new_lines.append(line)

    flush_missing(current_sec)
    for sec, header in (("global", "[Global]"), ("input", "[Input]")):
        remaining = [
            f"{k}={v}"
            for k, v in section_targets[sec].items()
            if k.lower() not in applied[sec]
        ]
        if remaining:
            if new_lines and new_lines[-1].strip() != "":
                new_lines.append("")
            new_lines.append(header)
            new_lines.extend(remaining)

    updated = newline.join(new_lines)
    if trailing_nl or raw == "":
        updated += newline
    if updated == raw:
        return False
    ini_path.write_bytes(updated.encode("utf-8"))
    return True


def apply_inherited_profile_fixes(
    settings: PsychonautsLauncherSettings,
    *,
    data_dir: Path | None = None,
    game_dir: Path | None = None,
) -> int:
    if not settings.found:
        return 0
    modified = 0
    for ini in _find_profile_inis(data_dir, game_dir):
        try:
            if patch_profile_ini(ini, settings):
                modified += 1
        except OSError:
            pass
    return modified


def _is_elf32_file(path: Path) -> bool:
    try:
        with path.open("rb") as fh:
            return fh.read(5) == b"\x7fELF\x01"
    except OSError:
        return False


def _system_openal_32bit_available() -> bool:
    in_flatpak = Path("/.flatpak-info").exists()
    if not in_flatpak:
        for p in (
            Path("/lib/libopenal.so.1"),
            Path("/usr/lib/libopenal.so.1"),
            Path("/usr/lib32/libopenal.so.1"),
            Path("/usr/lib/i386-linux-gnu/libopenal.so.1"),
        ):
            if p.exists() and _is_elf32_file(p):
                return True
    cmd = ["ldconfig", "-p"]
    if in_flatpak:
        cmd = ["flatpak-spawn", "--host", *cmd]
    try:
        res = subprocess.run(cmd, capture_output=True, text=True, check=False)
        for line in res.stdout.splitlines():
            if "libopenal.so.1" in line and "(libc6)" in line and "x86-64" not in line:
                return True
    except OSError:
        pass
    return False


def apply_inherited_linux_openal_fix(game_dir: Path, prefer_system: bool) -> bool:
    """Applies or reverts Psychonauts Launcher's bundled libopenal.so.1 workaround safely."""
    target = None
    for cand in (game_dir / "libopenal.so.1", game_dir / "game" / "libopenal.so.1"):
        if cand.exists() or cand.with_name(cand.name + ".bak").exists():
            target = cand
            break
    if target is None:
        return False
    backup = target.with_name(target.name + ".bak")
    if prefer_system:
        if target.exists() and not backup.exists() and _system_openal_32bit_available():
            try:
                target.rename(backup)
                return True
            except OSError:
                return False
    else:
        if backup.exists() and not target.exists():
            try:
                backup.rename(target)
                return True
            except OSError:
                return False
    return False


def build_inherited_linux_env(
    settings: PsychonautsLauncherSettings,
    *,
    using_gamescope: bool,
) -> dict[str, str]:
    """Builds Linux environment overrides inherited from Psychonauts Launcher."""
    env: dict[str, str] = {}
    if using_gamescope:
        env["SDL_VIDEODRIVER"] = "x11"
    elif settings.found and settings.video_driver in ("x11", "wayland"):
        env["SDL_VIDEODRIVER"] = settings.video_driver
    else:
        env["SDL_VIDEODRIVER"] = "x11"

    if not settings.found:
        return env

    env["PSYCOOP_UNINVERT_CAMERA"] = "1" if settings.uninvert_camera else "0"
    env["PSYCOOP_DISABLE_SMART_CAMERA"] = "1" if settings.disable_smart_camera else "0"

    if settings.linux_audio_driver in ("pulse", "alsa"):
        env["SDL_AUDIODRIVER"] = settings.linux_audio_driver

    if settings.linux_use_system_openal:
        launcher_alsoft = Path.home() / ".local" / "share" / "psychonauts-launcher" / "alsoft.conf"
        if launcher_alsoft.is_file():
            env["ALSOFT_CONF"] = str(launcher_alsoft)
        else:
            fallback_dir = Path.home() / ".local" / "share" / "psycoopdx"
            try:
                fallback_dir.mkdir(parents=True, exist_ok=True)
                fallback_alsoft = fallback_dir / "alsoft.conf"
                fallback_alsoft.write_text("[general]\nsources = 1024\n", encoding="utf-8")
                env["ALSOFT_CONF"] = str(fallback_alsoft)
            except OSError:
                pass
    return env


def parse_safe_extra_args(extra_args: str) -> list[str]:
    """Safely splits extra CLI arguments without invoking a shell."""
    raw = (extra_args or "").strip()
    if not raw:
        return []
    try:
        return [tok for tok in shlex.split(raw) if tok and "\x00" not in tok]
    except ValueError:
        return []
