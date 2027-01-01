from __future__ import annotations

"""
Automatically detects and inherits settings & modernization fixes configured in
Brain Tumbler (https://github.com/coreydwillis/brain-tumbler) when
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
class BrainTumblerSettings:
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

    # Enhanced Graphics env vars inherited from Brain Tumbler (PSY_GFX_*)
    graphics_env: dict[str, str] | None = None
    graphics_lib_path: Path | None = None

    # SDL button mappings for controllers, with the launcher's A/B and X/Y swap
    sdl_controller_config: str = ""
    # The same swap for Recomp, which knows the controllers itself
    swap_abxy: bool = False
    # This player's own camera shake percent from Brain Tumbler (0 to 100), or -1 when not saved.
    # The shared host tweak list replaces PSY_TWEAKS in multiplayer, so this travels as BT_CAMERA_SHAKE.
    camera_shake: int = -1

    # Whether Brain Tumbler starts Recomp, and the Windows copy or GOG installer it was built from
    engine_mode: str = "native"
    recomp_source: str = ""


def candidate_launcher_config_paths() -> list[Path]:
    """Returns native & Flatpak config.json locations for Brain Tumbler on Linux."""
    candidates: list[Path] = []
    xdg = os.environ.get("XDG_CONFIG_HOME")
    if xdg:
        candidates.append(Path(xdg) / "brain-tumbler" / "config.json")
    candidates.extend(
        [
            Path.home() / ".config" / "brain-tumbler" / "config.json",
            Path.home()
            / ".var"
            / "app"
            / "io.github.coreydwillis.brain-tumbler"
            / "config"
            / "brain-tumbler"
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


def load_brain_tumbler_settings(
    explicit_paths: list[Path] | None = None,
) -> BrainTumblerSettings:
    """Loads the most recently modified Brain Tumbler config.json if installed."""
    paths = explicit_paths if explicit_paths is not None else candidate_launcher_config_paths()
    existing: list[tuple[float, Path]] = []
    for p in paths:
        try:
            if p.is_file():
                existing.append((p.stat().st_mtime, p))
        except OSError:
            continue
    if not existing:
        return BrainTumblerSettings(found=False)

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
        gfx_env = build_inherited_graphics_env(data.get("enhanced_graphics"))
        controls = data.get("controls")
        if isinstance(controls, dict) and not controls.get("auto_level_camera_pitch", False):
            gfx_env["PSY_CAM_NO_AUTO_LEVEL"] = "1"  # the graphics library holds the camera's pitch too
        if os.environ.get("BT_SHARED_BRAIN"):
            gfx_env["PSY_TWEAKS"] = os.environ["BT_SHARED_BRAIN"]
        gfx_lib = find_inherited_linux_graphics_so() if gfx_env else None
        gameplay = data.get("gameplay")
        shake = gameplay.get("camera_shake") if isinstance(gameplay, dict) else None
        local_shake = shake if isinstance(shake, int) and not isinstance(shake, bool) and shake in (0, 25, 50, 75, 100) else -1
        return BrainTumblerSettings(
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
            graphics_env=gfx_env or None,
            graphics_lib_path=gfx_lib,
            sdl_controller_config=str(data.get("sdl_controller_config", "") or "").strip(),
            swap_abxy=isinstance(controls, dict) and controls.get("controller_swap_abxy") is True,
            engine_mode=str(data.get("engine_mode", "") or "native").strip(),
            recomp_source=str(data.get("recomp_source", "") or "").strip(),
            camera_shake=local_shake,
        )
    return BrainTumblerSettings(found=False)


# The game's own settings files that can be beside the profiles. brain_tumbler/core/fixes.py skips the same ones.
_NOT_PROFILES = frozenset({"displaysettings.ini", "brain-tumbler.ini", "savegameprefs.ini"})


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
            if ini.name.lower() in _NOT_PROFILES or not ini.is_file():
                continue
            try:
                res = ini.resolve()
            except OSError:
                res = ini
            if res not in seen:
                seen.add(res)
                found.append(ini)
    return found


def patch_profile_ini(ini_path: Path, settings: BrainTumblerSettings) -> bool:
    """Applies Brain Tumbler's profile .ini camera/controller fixes non-destructively."""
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
    settings: BrainTumblerSettings,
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
    for p in (
        Path("/lib/libopenal.so.1"),
        Path("/usr/lib/libopenal.so.1"),
        Path("/usr/lib32/libopenal.so.1"),
        Path("/usr/lib/i386-linux-gnu/libopenal.so.1"),
        Path("/app/lib/i386-linux-gnu/libopenal.so.1"),
    ):
        if p.exists() and _is_elf32_file(p):
            return True
    try:
        res = subprocess.run(["ldconfig", "-p"], capture_output=True, text=True, check=False)
        for line in res.stdout.splitlines():
            if "libopenal.so.1" in line and "(libc6)" in line and "x86-64" not in line:
                return True
    except OSError:
        pass
    return False


def apply_inherited_linux_openal_fix(game_dir: Path, prefer_system: bool) -> bool:
    """Applies or reverts Brain Tumbler's bundled libopenal.so.1 workaround safely."""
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
    settings: BrainTumblerSettings,
    *,
    using_gamescope: bool,
) -> dict[str, str]:
    """Builds Linux environment overrides inherited from Brain Tumbler."""
    env: dict[str, str] = {}
    if using_gamescope:
        env["SDL_VIDEODRIVER"] = "x11"
    elif settings.found and settings.video_driver in ("x11", "wayland"):
        env["SDL_VIDEODRIVER"] = settings.video_driver
    else:
        env["SDL_VIDEODRIVER"] = "x11"

    if not settings.found:
        return env

    env["BRAIN_TUMBLER_UNINVERT_CAMERA"] = "1" if settings.uninvert_camera else "0"
    env["BRAIN_TUMBLER_DISABLE_SMART_CAMERA"] = "1" if settings.disable_smart_camera else "0"

    if settings.sdl_controller_config:
        existing = os.environ.get("SDL_GAMECONTROLLERCONFIG", "").strip()
        env["SDL_GAMECONTROLLERCONFIG"] = "\n".join(filter(None, (existing, settings.sdl_controller_config)))

    if settings.linux_audio_driver in ("pulse", "alsa"):
        env["SDL_AUDIODRIVER"] = settings.linux_audio_driver

    if settings.linux_use_system_openal:
        launcher_alsoft = Path.home() / ".local" / "share" / "brain-tumbler" / "alsoft.conf"
        if launcher_alsoft.is_file():
            env["ALSOFT_CONF"] = str(launcher_alsoft)
        else:
            fallback_dir = Path.home() / ".local" / "share" / "brain-tumbler-multiplayer"
            try:
                fallback_dir.mkdir(parents=True, exist_ok=True)
                fallback_alsoft = fallback_dir / "alsoft.conf"
                fallback_alsoft.write_text("[general]\nsources = 1024\n", encoding="utf-8")
                env["ALSOFT_CONF"] = str(fallback_alsoft)
            except OSError:
                pass
    if settings.graphics_env and settings.graphics_lib_path:
        env.update(settings.graphics_env)
    return env


def build_inherited_graphics_env(raw: Any) -> dict[str, str]:
    """Converts Brain Tumbler's enhanced_graphics config dict into PSY_GFX_* env vars."""
    if not isinstance(raw, dict):
        return {}
    lod = str(raw.get("lod_mode", "default") or "default").strip().lower()
    if lod not in ("default", "extended", "ultra", "max"):
        lod = "default"
    fog = str(raw.get("fog_mode", "default") or "default").strip().lower()
    if fog not in ("default", "far", "minimal", "off"):
        fog = "default"
    try:
        draw_dist = max(1.0, min(4.0, float(raw.get("draw_distance_scale", 1.0))))
    except (TypeError, ValueError):
        draw_dist = 1.0
    try:
        af = int(raw.get("anisotropic_filtering", 0))
        if af not in (0, 2, 4, 8, 16):
            af = 0
    except (TypeError, ValueError):
        af = 0
    try:
        msaa = int(raw.get("msaa_samples", 0))
        if msaa not in (0, 2, 4, 8):
            msaa = 0
    except (TypeError, ValueError):
        msaa = 0
    try:
        mip_bias = max(-2.0, min(0.0, float(raw.get("texture_lod_bias", 0.0))))
    except (TypeError, ValueError):
        mip_bias = 0.0
    try:
        fov = int(raw.get("fov_override", 0))
        if fov != 0:
            fov = max(60, min(120, fov))
    except (TypeError, ValueError):
        fov = 0
    try:
        hud_scale = max(0.5, min(1.0, float(raw.get("hud_scale", 1.0))))
    except (TypeError, ValueError):
        hud_scale = 1.0
    hud_aspect = bool(raw.get("hud_fix_aspect", False))
    try:
        blur_q = int(raw.get("blur_quality", 1))
        if blur_q not in (1, 2, 4, 8):
            blur_q = 1
    except (TypeError, ValueError):
        blur_q = 1
    try:
        shadow_res = int(raw.get("shadow_resolution", 1))
        if shadow_res not in (1, 2, 4, 8):
            shadow_res = 1
    except (TypeError, ValueError):
        shadow_res = 1
    try:
        shadow_dist = max(1.0, min(10.0, float(raw.get("shadow_distance_scale", 1.0))))
    except (TypeError, ValueError):
        shadow_dist = 1.0
    a2c = bool(raw.get("alpha_to_coverage", False))
    trilinear = bool(raw.get("trilinear_filtering", False))
    no_bloom = bool(raw.get("disable_bloom", False))
    no_motion_blur = bool(raw.get("disable_motion_blur", False))
    no_distort = bool(raw.get("disable_screen_distortion", False))
    show_fps = bool(raw.get("show_framerate", False))

    is_default = (
        lod == "default"
        and abs(draw_dist - 1.0) < 1e-3
        and fog == "default"
        and af == 0
        and msaa == 0
        and abs(mip_bias) < 1e-3
        and fov == 0
        and abs(hud_scale - 1.0) < 1e-3
        and not hud_aspect
        and blur_q == 1
        and shadow_res == 1
        and abs(shadow_dist - 1.0) < 1e-3
        and not a2c
        and not trilinear
        and not no_bloom
        and not no_motion_blur
        and not no_distort
        and not show_fps
    )
    if is_default:
        return {}
    return {
        "PSY_GFX_LOD": lod,
        "PSY_GFX_DRAW_DIST": f"{draw_dist:.2f}",
        "PSY_GFX_FOG": fog,
        "PSY_GFX_AF": str(af),
        "PSY_GFX_MSAA": str(msaa),
        "PSY_GFX_MIP_BIAS": f"{mip_bias:.2f}",
        "PSY_GFX_FOV": str(fov),
        "PSY_GFX_HUD_SCALE": f"{hud_scale:.2f}",
        "PSY_GFX_HUD_ASPECT": "1" if hud_aspect else "0",
        "PSY_GFX_BLUR_QUALITY": str(blur_q),
        "PSY_GFX_SHADOW_RES": str(shadow_res),
        "PSY_GFX_SHADOW_DIST": f"{shadow_dist:.2f}",
        "PSY_GFX_ALPHA_TO_COV": "1" if a2c else "0",
        "PSY_GFX_TRILINEAR": "1" if trilinear else "0",
        "PSY_GFX_NO_BLOOM": "1" if no_bloom else "0",
        "PSY_GFX_NO_MOTION_BLUR": "1" if no_motion_blur else "0",
        "PSY_GFX_NO_DISTORTION": "1" if no_distort else "0",
        "PSY_GFX_SHOW_FPS": "1" if show_fps else "0",
    }


def find_inherited_linux_graphics_so() -> Path | None:
    """Finds Brain Tumbler's 32-bit libpsygraphics.so: in the folder beside this one, or a copy it staged."""
    launcher = Path(__file__).resolve().parents[2] / "brain-tumbler" / "brain_tumbler"
    for cand in (
        launcher / "native" / "libpsygraphics.so",
        Path.home() / ".local" / "share" / "Psychonauts" / "libpsygraphics.so",
        Path.home() / ".local" / "share" / "brain-tumbler" / "libpsygraphics.so",
    ):
        try:
            if cand.is_file() and _is_elf32_file(cand):
                return cand
        except OSError:
            continue
    return None


def parse_safe_extra_args(extra_args: str) -> list[str]:
    """Safely splits extra CLI arguments without invoking a shell."""
    raw = (extra_args or "").strip()
    if not raw:
        return []
    try:
        return [tok for tok in shlex.split(raw) if tok and "\x00" not in tok]
    except ValueError:
        return []
