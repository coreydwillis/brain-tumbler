"""Cross-platform and OS-specific modernization fixes for Psychonauts (2005)."""
from __future__ import annotations

import os
import subprocess
import sys
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import TYPE_CHECKING, Any

if TYPE_CHECKING:
    from .controls import ControlSettings


@dataclass
class ModernizationFixes:
    """User-configurable modernization & compatibility fixes."""

    # Universal (Linux, macOS, Windows): applied to Psychonauts profile .ini files
    uninvert_camera: bool = True
    disable_smart_camera: bool = True
    fix_controller_spin: bool = True

    # Bugs in the original game's scripts, fixed while it runs (shared/tweaks/tweaks.lua)
    fix_raz_lines: bool = True
    fix_boyd_items: bool = True
    fix_fred_props: bool = True
    fix_cleaver_fire: bool = True
    fix_start_camera: bool = True

    # Linux-specific
    linux_use_system_openal: bool = False
    linux_audio_driver: str = "auto"  # "auto" | "pulse" | "alsa" (SDL 1.2 driver names)

    # Windows-specific
    windows_high_dpi_fix: bool = True
    windows_compat_mode: bool = False
    windows_limit_cpu_cores: bool = False

    # macOS-specific
    macos_disable_retina_hidpi: bool = False
    macos_disable_steam_overlay: bool = True

    @classmethod
    def from_dict(cls, data: dict[str, Any] | None) -> "ModernizationFixes":
        defaults = cls()
        if not isinstance(data, dict):
            return defaults
        audio = str(data.get("linux_audio_driver", defaults.linux_audio_driver)).strip().lower()
        # Migrate invalid SDL 2 names from earlier configs back to safe "auto"
        if audio not in ("auto", "pulse", "alsa"):
            audio = defaults.linux_audio_driver
        return cls(
            uninvert_camera=bool(data.get("uninvert_camera", defaults.uninvert_camera)),
            disable_smart_camera=bool(data.get("disable_smart_camera", defaults.disable_smart_camera)),
            fix_controller_spin=bool(data.get("fix_controller_spin", defaults.fix_controller_spin)),
            fix_raz_lines=bool(data.get("fix_raz_lines", defaults.fix_raz_lines)),
            fix_boyd_items=bool(data.get("fix_boyd_items", defaults.fix_boyd_items)),
            fix_fred_props=bool(data.get("fix_fred_props", defaults.fix_fred_props)),
            fix_cleaver_fire=bool(data.get("fix_cleaver_fire", defaults.fix_cleaver_fire)),
            fix_start_camera=bool(data.get("fix_start_camera", defaults.fix_start_camera)),
            linux_use_system_openal=bool(data.get("linux_use_system_openal", defaults.linux_use_system_openal)),
            linux_audio_driver=audio,
            windows_high_dpi_fix=bool(data.get("windows_high_dpi_fix", defaults.windows_high_dpi_fix)),
            windows_compat_mode=bool(data.get("windows_compat_mode", defaults.windows_compat_mode)),
            windows_limit_cpu_cores=bool(data.get("windows_limit_cpu_cores", defaults.windows_limit_cpu_cores)),
            macos_disable_retina_hidpi=bool(
                data.get("macos_disable_retina_hidpi", defaults.macos_disable_retina_hidpi)
            ),
            macos_disable_steam_overlay=bool(
                data.get("macos_disable_steam_overlay", defaults.macos_disable_steam_overlay)
            ),
        )

    def to_dict(self) -> dict[str, Any]:
        return asdict(self)


BUG_FIXES = ("fix_raz_lines", "fix_boyd_items", "fix_fred_props", "fix_cleaver_fire", "fix_start_camera")

_IGNORED_INI_NAMES = frozenset({
    "displaysettings.ini",
    "brain-tumbler.ini",
    "savegameprefs.ini",
})


def format_profile_name(ini_path: Path) -> str:
    """Return a clean human-readable display name for a profile .ini file."""
    stem = ini_path.stem.strip()
    if stem:
        # Normalize Psychonauts's "Profile 1- Raz" to "Profile 1 - Raz"
        return stem.replace("- ", " - ") if " - " not in stem and "- " in stem else stem
    return ini_path.parent.name or "Profile"


def list_profile_names(
    data_dir: Path | None = None,
    game_dir: Path | str | None = None,
) -> list[str]:
    """Return deduplicated display names of all discovered Psychonauts profiles."""
    names: list[str] = []
    seen: set[str] = set()
    for ini in find_profile_inis(data_dir=data_dir, game_dir=game_dir):
        label = format_profile_name(ini)
        low = label.lower()
        if low not in seen:
            seen.add(low)
            names.append(label)
    return names


def find_profile_inis(
    data_dir: Path | None = None,
    game_dir: Path | str | None = None,
) -> list[Path]:
    """Find all Psychonauts profile .ini files across user data and game directories."""
    roots: list[Path] = []
    if data_dir:
        roots.append(Path(data_dir) / "Profiles")
    if game_dir:
        g = Path(game_dir)
        roots.append(g / "Profiles")
        roots.append(g / "game" / "Profiles")
        if g.suffix.lower() == ".app":
            roots.append(g / "Contents" / "Profiles")
            roots.append(g / "Contents" / "Resources" / "Profiles")

    if sys.platform.startswith("win"):
        home = Path.home()
        for env_key in ("LOCALAPPDATA", "APPDATA"):
            base = os.environ.get(env_key)
            if base:
                roots.append(Path(base) / "Psychonauts" / "Profiles")
        roots.append(home / "Documents" / "Psychonauts" / "Profiles")
        roots.append(home / "Saved Games" / "Psychonauts" / "Profiles")

    found: list[Path] = []
    seen: set[Path] = set()
    for root in roots:
        if not root.is_dir():
            continue
        for ini in sorted(root.rglob("*.ini")):
            if not ini.is_file():
                continue
            if ini.name.lower() in _IGNORED_INI_NAMES:
                continue
            try:
                resolved = ini.resolve()
            except OSError:
                resolved = ini
            if resolved not in seen:
                seen.add(resolved)
                found.append(ini)
    return found


def patch_profile_ini(
    ini_path: Path,
    fixes: ModernizationFixes,
    controls: "ControlSettings | None" = None,
) -> bool:
    """Apply universal modernization fixes and optional control bindings to a Profile .ini file.

    Preserves existing formatting, line endings, comments, and unrelated bindings.
    Returns True if the file was modified.
    """
    if controls is not None:
        from .controls import build_profile_updates_from_controls

        global_updates, input_updates = build_profile_updates_from_controls(
            controls,
            fix_controller_spin=fixes.fix_controller_spin,
        )
    else:
        global_updates = {}
        if fixes.uninvert_camera:
            # Psychonauts (2005) defaults to an "orbital" camera when false (move right -> view left,
            # move up -> look down). Setting InvertCamVert/Horiz=true and InvertFPCam=false gives
            # standard modern third-person and first-person camera controls.
            global_updates["InvertCamVert"] = "true"
            global_updates["InvertCamHoriz"] = "true"
            global_updates["InvertFPCam"] = "false"
        if fixes.disable_smart_camera:
            global_updates["SmartCamera"] = "false"

        input_updates = {}
        if fixes.fix_controller_spin:
            input_updates["LookUp_Alt"] = "JoyRotY"
            input_updates["LookDown_Alt"] = "JoyRotY"
            input_updates["LookLeft_Alt"] = "JoyRotX"
            input_updates["LookRight_Alt"] = "JoyRotX"

    if not global_updates and not input_updates:
        return False

    raw = ini_path.read_bytes().decode("utf-8", errors="replace")
    clean_raw = raw.lstrip("\ufeff")
    newline = "\r\n" if "\r\n" in clean_raw else "\n"
    trailing_nl = clean_raw.endswith(("\n", "\r"))
    lines = clean_raw.splitlines()

    section_targets: dict[str, dict[str, str]] = {
        "global": global_updates,
        "input": input_updates,
    }
    lower_maps: dict[str, dict[str, tuple[str, str]]] = {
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
        # Insert missing keys before trailing blank lines of the section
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
                if key_low in applied[current_sec]:
                    # Drop duplicate managed key so the game never reads a stale value
                    continue
                canon_key, new_val = lower_maps[current_sec][key_low]
                new_lines.append(f"{canon_key}={new_val}")
                applied[current_sec].add(key_low)
                continue

        new_lines.append(line)

    flush_missing(current_sec)

    # Append any section that was completely absent from the file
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


def apply_profile_fixes(
    fixes: ModernizationFixes,
    *,
    data_dir: Path | None = None,
    game_dir: Path | str | None = None,
    controls: "ControlSettings | None" = None,
) -> tuple[int, int]:
    """Patch all discovered Psychonauts profile .ini files.

    Returns (modified_count, total_profiles_found).
    """
    inis = find_profile_inis(data_dir=data_dir, game_dir=game_dir)
    modified = 0
    for ini in inis:
        try:
            if patch_profile_ini(ini, fixes, controls=controls):
                modified += 1
        except OSError:
            pass
    return modified, len(inis)


def system_openal_32bit_available() -> bool:
    """Check whether a 32-bit system OpenAL library is installed on Linux."""
    candidates = (
        Path("/app/lib/i386-linux-gnu/libopenal.so.1"),
        Path("/lib/libopenal.so.1"),
        Path("/usr/lib/libopenal.so.1"),
        Path("/usr/lib32/libopenal.so.1"),
        Path("/usr/lib/i386-linux-gnu/libopenal.so.1"),
    )
    if any(p.exists() for p in candidates):
        return True

    try:
        res = subprocess.run(["ldconfig", "-p"], capture_output=True, text=True, check=False)
        for line in res.stdout.splitlines():
            if "libopenal.so.1" in line and "(libc6)" in line and "x86-64" not in line:
                return True
    except OSError:
        pass
    return False


def _bundled_openal_path(game_dir: Path) -> Path | None:
    for rel in (Path("game") / "libopenal.so.1", Path("libopenal.so.1")):
        p = game_dir / rel
        if p.exists() or p.with_name(p.name + ".bak").exists():
            return p
    return None


def apply_linux_openal_fix(
    game_dir: Path | str,
    prefer_system: bool,
    *,
    has_system_openal: bool | None = None,
) -> tuple[bool, str]:
    """Enable or revert the Linux bundled libopenal.so.1 workaround safely.

    Backs up the bundled 2013 libopenal.so.1 to libopenal.so.1.bak when a 32-bit
    system OpenAL-Soft is available, fixing crackling or silent audio on PipeWire
    and PulseAudio. Restores the backup if toggled off.
    """
    target = _bundled_openal_path(Path(game_dir))
    if target is None:
        return False, "No bundled libopenal.so.1 found."
    backup = target.with_name(target.name + ".bak")

    if prefer_system:
        if not target.exists() and backup.exists():
            return False, "Already using system OpenAL."
        available = system_openal_32bit_available() if has_system_openal is None else has_system_openal
        if not available:
            return False, "32-bit system OpenAL not detected; keeping bundled library."
        try:
            target.rename(backup)
            return True, "Switched to system OpenAL (backed up bundled libopenal.so.1)."
        except OSError as exc:
            return False, f"Could not back up libopenal.so.1: {exc}"
    else:
        if backup.exists() and not target.exists():
            try:
                backup.rename(target)
                return True, "Restored bundled libopenal.so.1."
            except OSError as exc:
                return False, f"Could not restore libopenal.so.1: {exc}"
        return False, "Bundled libopenal.so.1 is already active."


def build_os_env_overrides(
    fixes: ModernizationFixes,
    os_name: str,
    *,
    existing_compat_layer: str = "",
) -> tuple[dict[str, str], list[str]]:
    """Return (env_to_set, env_to_unset) for OS-specific modernization fixes."""
    env_set: dict[str, str] = {}
    env_unset: list[str] = []

    if os_name == "linux":
        if fixes.linux_audio_driver in ("pulse", "alsa"):
            env_set["SDL_AUDIODRIVER"] = fixes.linux_audio_driver
        if fixes.linux_use_system_openal:
            # Psychonauts's CAudioDrv allocates >256 sources on level load;
            # raise OpenAL-Soft's cap when system OpenAL is opted into.
            alsoft_dir = Path.home() / ".local" / "share" / "brain-tumbler"
            try:
                alsoft_dir.mkdir(parents=True, exist_ok=True)
                alsoft_conf = alsoft_dir / "alsoft.conf"
                alsoft_conf.write_text("[general]\nsources = 1024\n", encoding="utf-8")
                env_set["ALSOFT_CONF"] = str(alsoft_conf)
            except OSError:
                pass

    elif os_name == "windows":
        layers = [tok for tok in existing_compat_layer.split() if tok]
        if fixes.windows_high_dpi_fix and "HIGHDPIAWARE" not in layers:
            layers.append("HIGHDPIAWARE")
        if fixes.windows_compat_mode and "WINXPSP3" not in layers:
            layers.append("WINXPSP3")
        if layers:
            env_set["__COMPAT_LAYER"] = " ".join(layers)

    elif os_name == "macos":
        if fixes.macos_disable_retina_hidpi:
            env_set["SDL_VIDEO_HIGHDPI_DISABLED"] = "1"
        if fixes.macos_disable_steam_overlay:
            env_set["SteamNoOverlayUIDrawing"] = "1"
            env_unset.append("DYLD_INSERT_LIBRARIES")

    return env_set, env_unset


def apply_windows_cpu_affinity(proc: subprocess.Popen, mask: int = 0x3) -> bool:
    """Optionally limit Psychonauts.exe to the first 2 logical CPUs on Windows."""
    if os.name != "nt":
        return False
    try:
        import ctypes

        handle = getattr(proc, "_handle", None)
        if not handle:
            return False
        res = ctypes.windll.kernel32.SetProcessAffinityMask(int(handle), int(mask))
        return bool(res)
    except Exception:
        return False
