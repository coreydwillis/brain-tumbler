"""Linux static-recompilation (recomp) engine helpers for Brain Tumbler.

Supports both:
- An already-installed Windows Steam/GOG Psychonauts folder containing Psychonauts.exe
- GOG offline backup installer files (setup_psychonauts_*.exe + -1.bin + -2.bin) unpacked via innoextract
"""
from __future__ import annotations

import hashlib
import mmap
import os
import shutil
import signal
import subprocess
import threading
from dataclasses import dataclass
from enum import Enum
from importlib.util import find_spec
from pathlib import Path
from typing import Callable

from .controller_prompts import apply_controller_prompt_pack
from .controls import ControlSettings
from .fixes import ModernizationFixes, apply_profile_fixes
from .gameplay import GameplaySettings, build_tweak_list
from .graphics import EnhancedGraphicsSettings, build_graphics_env_vars
from .multiplayer import LAUNCHER_DIR
from .settings import DisplaySettings, display_settings_text

EXPECTED_WINDOWS_EXE_SHA256 = "cec69da17e9a5a385f88b8667f9370bf25198a12604a4c251459f68ca077a7e3"
PINNED_DECOMP_COMMIT = "2ed1a474285b53460d7357539558d1f66a796e23"
# Recomp and the library it loads have to agree on this number, in src/adapter/recomp_plugin.h. A finished build
# contains this text.
PLUGIN_VERSION = b"RECOMP_PLUGIN_VERSION=3"
REQUIRED_TOOLS = ("git", "python3", "make", "cmake", "pkg-config", "clang", "clang++")
# The Flatpak brings its own tools, because it can't use the computer's. packaging/recomp-tools.sh gathers them.
FLATPAK_TOOLS = Path("/app/lib/recomp-tools")
# SDL and the shader compiler are built against these. Name: header, Debian package, Arch package
REQUIRED_HEADERS = {
    "shaderc": ("shaderc/shaderc.h", "libshaderc-dev", "shaderc"),
    "libx11": ("X11/Xlib.h", "libx11-dev", "libx11"),
    "libxext": ("X11/extensions/Xext.h", "libxext-dev", "libxext"),
    "libxcursor": ("X11/Xcursor/Xcursor.h", "libxcursor-dev", "libxcursor"),
    "libxi": ("X11/extensions/XInput2.h", "libxi-dev", "libxi"),
    "libxfixes": ("X11/extensions/Xfixes.h", "libxfixes-dev", "libxfixes"),
    "libxrandr": ("X11/extensions/Xrandr.h", "libxrandr-dev", "libxrandr"),
    "libxss": ("X11/extensions/scrnsaver.h", "libxss-dev", "libxss"),
    "libxtst": ("X11/extensions/XTest.h", "libxtst-dev", "libxtst"),
    # SDL finds this one with pkg-config. Without either, it builds without sound and says nothing
    "libpulse": ("pulse/pulseaudio.h", "libpulse-dev", "libpulse"),
}
# Where a tool's package has another name
DEBIAN_PACKAGES = {"clang++": "clang", "python venv": "python3-venv"}
ARCH_PACKAGES = {"clang++": "clang", "pkg-config": "pkgconf", "python3": "python", "python venv": "python", "unar": "unarchiver"}


class EngineMode(str, Enum):
    NATIVE = "native"
    RECOMP = "recomp"

    @classmethod
    def parse(cls, value: str | None) -> "EngineMode":
        if not value:
            return cls.NATIVE
        return cls.RECOMP if value.strip().lower() == cls.RECOMP.value else cls.NATIVE


class SourceKind(str, Enum):
    NONE = "none"
    INSTALLED_FOLDER = "installed_folder"
    GOG_OFFLINE_INSTALLER = "gog_offline_installer"
    GOG_MISSING_PARTS = "gog_missing_parts"


@dataclass(frozen=True)
class RecompReadiness:
    source_kind: SourceKind
    source_path: Path | None
    has_supported_windows_exe: bool
    has_cached_binary: bool
    missing_tools: tuple[str, ...]
    cached_binary_path: Path
    game_data_dir: Path
    save_dir: Path
    build_outdated: bool = False  # built from another revision than PINNED_DECOMP_COMMIT

    @property
    def can_build(self) -> bool:
        if self.missing_tools:
            return False
        if self.source_kind == SourceKind.INSTALLED_FOLDER:
            return self.has_supported_windows_exe
        return self.source_kind == SourceKind.GOG_OFFLINE_INSTALLER

    @property
    def can_launch(self) -> bool:
        if not self.has_cached_binary:
            return False
        if self.source_kind == SourceKind.INSTALLED_FOLDER:
            return self.has_supported_windows_exe
        if self.source_kind == SourceKind.GOG_OFFLINE_INSTALLER:
            extracted = find_windows_exe(self.game_data_dir)
            return extracted is not None and is_supported_windows_exe(extracted)
        return False


def default_cache_home() -> Path:
    xdg = os.environ.get("XDG_CACHE_HOME")
    return Path(xdg) if xdg else Path.home() / ".cache"


def default_data_home() -> Path:
    xdg = os.environ.get("XDG_DATA_HOME")
    return Path(xdg) if xdg else Path.home() / ".local" / "share"


def decomp_repo_dir(cache_home: Path | None = None) -> Path:
    base = cache_home if cache_home is not None else default_cache_home()
    return base / "brain-tumbler" / "decomp"


def recomp_binary_path(cache_home: Path | None = None) -> Path:
    base = cache_home if cache_home is not None else default_cache_home()
    return base / "brain-tumbler" / "recomp" / "psychonauts"


def build_commit_path(cache_home: Path | None = None) -> Path:
    """Holds the psychonauts-decomp revision the cached binary was built from."""
    return recomp_binary_path(cache_home).with_name("psychonauts.commit")


def is_build_outdated(cache_home: Path | None = None) -> bool:
    if not recomp_binary_path(cache_home).is_file():
        return False
    try:
        return build_commit_path(cache_home).read_text(encoding="utf-8").strip() != PINNED_DECOMP_COMMIT
    except OSError:
        return True


def supports_library(cache_home: Path | None = None) -> bool:
    """Whether there's a finished build that can load our library, which has multiplayer, the gameplay options and
    fixes, and some of the graphics options. An older one would refuse to start with it."""
    try:
        with recomp_binary_path(cache_home).open("rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as data:
            return data.find(PLUGIN_VERSION) >= 0
    except (OSError, ValueError):
        return False


@dataclass(frozen=True)
class UpdateOffer:
    """What the launcher says before it starts an older build"""

    text: str
    play_label: str  # empty when what the player picked needs the newer Recomp


def update_offer(*, supports_library: bool, multiplayer: bool = False, cut_level: bool = False,
                 has_original: bool = False) -> UpdateOffer:
    if supports_library:
        return UpdateOffer("Brain Tumbler has a newer Recomp than the one you built.", "Play This Build")
    if multiplayer:
        if has_original:
            return UpdateOffer("Your build is too old for multiplayer. Without a rebuild, it starts in the original game.",
                               "Play the Original")
        return UpdateOffer("Your build is too old for multiplayer.", "")
    if cut_level:
        return UpdateOffer("Your build is too old for leftover levels and the museum.", "")
    return UpdateOffer("Your build is too old to use your gameplay options and fixes.", "Play This Build")


def find_library(launcher_dir: Path = LAUNCHER_DIR) -> Path | None:
    """The library that Recomp loads: installed beside the launcher, or built in the source checkout."""
    for folder in ("brain-tumbler-multiplayer", "build-recomp"):
        library = launcher_dir.parent / folder / "libbraintumbler_recomp.so"
        if library.is_file():
            return library
    return None


def clear_build_cache(cache_home: Path | None = None) -> None:
    """Delete the downloaded source and compiled files. The finished build, game files and saves stay."""
    folder = decomp_repo_dir(cache_home)
    if folder.exists():
        shutil.rmtree(folder)
    # A build that stopped partway leaves its output here
    recomp_binary_path(cache_home).with_name("psychonauts.new").unlink(missing_ok=True)


def has_earlier_work(cache_home: Path | None = None, data_home: Path | None = None) -> bool:
    return any(path.exists() for path in (
        decomp_repo_dir(cache_home), recomp_binary_path(cache_home), build_commit_path(cache_home),
        extracted_game_data_dir(data_home),
    ))


def delete_earlier_work(
    source_path: Path | None, cache_home: Path | None = None, data_home: Path | None = None
) -> None:
    """Delete everything earlier builds made: the build cache, the finished build and the unpacked GOG
    files. Saves stay. The unpacked files stay too unless source_path is a working copy of the game
    somewhere else, because they could be the only copy."""
    clear_build_cache(cache_home)
    recomp_binary_path(cache_home).unlink(missing_ok=True)
    build_commit_path(cache_home).unlink(missing_ok=True)
    game_data = extracted_game_data_dir(data_home)
    kind, resolved = detect_source(source_path)
    exe = find_windows_exe(resolved) if kind == SourceKind.INSTALLED_FOLDER else None
    if (
        game_data.exists()
        and (kind == SourceKind.GOG_OFFLINE_INSTALLER or (exe is not None and is_supported_windows_exe(exe)))
        and not source_path.resolve().is_relative_to(game_data.resolve())
    ):
        shutil.rmtree(game_data)


def extracted_game_data_dir(data_home: Path | None = None) -> Path:
    base = data_home if data_home is not None else default_data_home()
    return base / "brain-tumbler" / "game-data"


def recomp_save_dir(data_home: Path | None = None) -> Path:
    base = data_home if data_home is not None else default_data_home()
    return base / "brain-tumbler" / "saves"


def find_windows_exe(path: Path) -> Path | None:
    if not path.exists():
        return None
    if path.is_file():
        return path if path.name.lower() == "psychonauts.exe" else None
    try:
        for entry in path.iterdir():
            if entry.is_file() and entry.name.lower() == "psychonauts.exe":
                return entry
    except OSError:
        return None
    return None


def find_gog_installer(path: Path) -> Path | None:
    if not path.exists():
        return None
    if path.is_file():
        low = path.name.lower()
        return path if low.startswith("setup_psychonauts") and low.endswith(".exe") else None
    try:
        for entry in sorted(path.iterdir()):
            if entry.is_file():
                low = entry.name.lower()
                if low.startswith("setup_psychonauts") and low.endswith(".exe"):
                    return entry
    except OSError:
        return None
    return None


def has_gog_parts(installer_exe: Path) -> bool:
    part1 = installer_exe.with_name(f"{installer_exe.stem}-1.bin")
    part2 = installer_exe.with_name(f"{installer_exe.stem}-2.bin")
    return part1.is_file() and part2.is_file()


def auto_detect_windows_source(home: Path | None = None, downloads: Path | None = None) -> Path | None:
    """Auto-detect a GOG offline installer or installed Windows Psychonauts folder in common locations."""
    base = home if home is not None else Path.home()
    candidates = (
        downloads if downloads is not None else base / "Downloads",
        base / "Desktop",
        base / "Documents",
        base / "Games" / "Psychonauts",
        base / "GOG Games" / "Psychonauts",
    )
    for folder in candidates:
        kind, resolved = detect_source(folder)
        if kind == SourceKind.GOG_OFFLINE_INSTALLER and resolved is not None:
            return resolved
        if kind == SourceKind.INSTALLED_FOLDER and resolved is not None:
            exe = find_windows_exe(resolved)
            if exe is not None and is_supported_windows_exe(exe):
                return resolved
    return None


def detect_source(path: Path | None) -> tuple[SourceKind, Path | None]:
    if path is None:
        return SourceKind.NONE, None
    exe = find_windows_exe(path)
    if exe is not None:
        return SourceKind.INSTALLED_FOLDER, exe.parent
    gog = find_gog_installer(path)
    if gog is not None:
        if has_gog_parts(gog):
            return SourceKind.GOG_OFFLINE_INSTALLER, gog
        return SourceKind.GOG_MISSING_PARTS, gog
    return SourceKind.NONE, None


def sha256_file(path: Path) -> str | None:
    try:
        h = hashlib.sha256()
        with path.open("rb") as f:
            for chunk in iter(lambda: f.read(1 << 20), b""):
                h.update(chunk)
        return h.hexdigest()
    except OSError:
        return None


def is_supported_windows_exe(path: Path) -> bool:
    return sha256_file(path) == EXPECTED_WINDOWS_EXE_SHA256


def missing_tools(
    include_innoextract: bool = False, search_path: str | None = None, include_dir: Path = Path("/usr/include")
) -> tuple[str, ...]:
    """What a build needs and this computer doesn't have: programs, then libraries."""
    if FLATPAK_TOOLS.is_dir():
        return ()

    def lacks(tool: str) -> bool:
        return shutil.which(tool, path=search_path) is None

    missing = [tool for tool in REQUIRED_TOOLS if lacks(tool)]
    # Debian leaves this out of Python, and the build script needs it to install two modules
    if find_spec("ensurepip") is None:
        missing.append("python venv")
    if include_innoextract:
        if lacks("innoextract"):
            missing.append("innoextract")
        # innoextract runs one of these for the .bin files, which are RAR archives
        if lacks("unar") and lacks("unrar"):
            missing.append("unar")
    missing += [name for name, (header, _, _) in REQUIRED_HEADERS.items() if not (include_dir / header).is_file()]
    return tuple(missing)


def install_command(missing: tuple[str, ...], search_path: str | None = None) -> str | None:
    """The command that installs what's missing, or None on a system whose package names aren't known."""
    if shutil.which("apt-get", path=search_path):
        command, names, column = "sudo apt install", DEBIAN_PACKAGES, 1
    elif shutil.which("pacman", path=search_path):
        command, names, column = "sudo pacman -S --needed", ARCH_PACKAGES, 2
    else:
        return None
    packages = [
        REQUIRED_HEADERS[item][column] if item in REQUIRED_HEADERS else names.get(item, item) for item in missing
    ]
    return " ".join([command, *dict.fromkeys(packages)])


def check_recomp_readiness(
    source_path: Path | None,
    cache_home: Path | None = None,
    data_home: Path | None = None,
    search_path: str | None = None,
) -> RecompReadiness:
    bin_path = recomp_binary_path(cache_home)
    game_data = extracted_game_data_dir(data_home)
    save_dir = recomp_save_dir(data_home)
    has_bin = bin_path.is_file() and os.access(bin_path, os.X_OK)
    kind, resolved = detect_source(source_path)
    has_exe = False
    needs_inno = kind in (SourceKind.GOG_OFFLINE_INSTALLER, SourceKind.GOG_MISSING_PARTS)
    if kind == SourceKind.INSTALLED_FOLDER and resolved is not None:
        exe = find_windows_exe(resolved)
        if exe is not None:
            has_exe = is_supported_windows_exe(exe)
    missing = missing_tools(include_innoextract=needs_inno, search_path=search_path)
    return RecompReadiness(
        source_kind=kind,
        source_path=resolved,
        has_supported_windows_exe=has_exe,
        has_cached_binary=has_bin,
        missing_tools=missing,
        cached_binary_path=bin_path,
        game_data_dir=game_data,
        save_dir=save_dir,
        build_outdated=is_build_outdated(cache_home),
    )


def parse_build_progress(line: str, current: tuple[float, str]) -> tuple[float, str]:
    """Parse build_recomp.sh / CMake stdout into a monotonic (fraction, stage) tuple."""
    frac, stage = current
    text = line.strip()
    if not text:
        return current
    if "Initializing psychonauts-decomp" in text or "Fetching pinned psychonauts-decomp" in text:
        return (max(frac, 0.10), "Fetching psychonauts-decomp...")
    if "Extracting GOG offline installer" in text:
        return (max(frac, 0.14), "Extracting GOG offline installer...")
    if "Using previously extracted GOG game data" in text:
        return (max(frac, 0.35), "Using extracted GOG game data...")
    if text.endswith("... OK.") or text.startswith('- "'):
        if 0.14 <= frac < 0.35:
            return (min(0.35, frac + 0.0008), "Extracting GOG game files...")
    if "Creating local Python virtual environment" in text or "Installing translator dependencies" in text:
        return (max(frac, 0.38), "Installing Python dependencies...")
    if text.startswith("Translating "):
        return (max(frac, 0.42), "Translating Psychonauts.exe into C...")
    if text.startswith("Translated ") and text.endswith("%"):
        num = text[len("Translated "):-1]
        if num.isdigit() and int(num) <= 100:
            return (max(frac, 0.42 + 0.08 * (int(num) / 100.0)), "Translating Psychonauts.exe into C...")
    if "Configuring and building native binary" in text:
        return (max(frac, 0.50), "Configuring native CMake build (SDL3)...")
    if "Built native recomp binary" in text:
        return (max(frac, 0.96), "Finalizing native binary...")
    if text.startswith("[") and "%]" in text:
        end = text.index("%]")
        num = text[1:end].strip()
        if num.isdigit():
            pct = int(num)
            if 0 <= pct <= 100:
                return (max(frac, 0.50 + 0.45 * (pct / 100.0)), "Compiling native binary...")
    return current


class BuildJob:
    """Lets another thread cancel a running build, with every program it started."""

    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._proc: subprocess.Popen | None = None
        self._cancelled = False

    @property
    def cancelled(self) -> bool:
        with self._lock:
            return self._cancelled

    def attach(self, proc: subprocess.Popen) -> None:
        with self._lock:
            self._proc = proc
            if self._cancelled:
                self._stop()

    def cancel(self) -> None:
        with self._lock:
            self._cancelled = True
            self._stop()

    def _stop(self) -> None:
        # The build has its own process group, so this doesn't reach the launcher
        if self._proc is not None and self._proc.poll() is None:
            try:
                os.killpg(self._proc.pid, signal.SIGTERM)
            except ProcessLookupError:
                pass


def build_environment(tools: Path = FLATPAK_TOOLS) -> dict[str, str] | None:
    """What build_recomp.sh needs to find the Flatpak's own tools. None elsewhere, to use the computer's."""
    if not tools.is_dir():
        return None
    env = os.environ.copy()
    env.update(
        PATH=f"{tools}/usr/bin:{env.get('PATH', '/usr/bin')}",
        LD_LIBRARY_PATH=f"{tools}/lib",
        PYTHONPATH=f"{tools}/python",
        GIT_EXEC_PATH=f"{tools}/usr/libexec/git-core",
        CMAKE_TOOLCHAIN_FILE=f"{tools}/toolchain.cmake",
        RECOMP_CC="gcc",
        RECOMP_CXX="g++",
    )
    return env


def build_recomp_local(
    source_path: Path,
    on_log: Callable[[str], None] | None = None,
    on_progress: Callable[[float, str], None] | None = None,
    job: BuildJob | None = None,
    cache_home: Path | None = None,
    data_home: Path | None = None,
) -> tuple[bool, str]:
    repo_dir = decomp_repo_dir(cache_home)
    out_bin = recomp_binary_path(cache_home)
    game_data = extracted_game_data_dir(data_home)
    script = (
        "set -euo pipefail\n"
        'DECOMP_DIR="$1"\n'
        'SOURCE_PATH="$2"\n'
        'OUT_BIN="$3"\n'
        'EXTRACT_DIR="$4"\n'
        'DECOMP_COMMIT="$5"\n'
        'IS_GOG_SOURCE="$6"\n'
        'MARKER="$EXTRACT_DIR/.extract-complete"\n'
        # An unpacking that was cancelled or failed can leave Psychonauts.exe without the rest
        'if [ "$IS_GOG_SOURCE" = 1 ] && [ ! -f "$MARKER" ]; then rm -rf "$EXTRACT_DIR"; fi\n'
        'mkdir -p "$(dirname "$DECOMP_DIR")" "$(dirname "$OUT_BIN")" "$EXTRACT_DIR"\n'
        'if [ ! -d "$DECOMP_DIR/.git" ]; then\n'
        '  echo "Initializing psychonauts-decomp..."\n'
        '  git init "$DECOMP_DIR"\n'
        '  git -C "$DECOMP_DIR" remote add origin https://github.com/coreydwillis/psychonauts-decomp.git\n'
        "fi\n"
        'echo "Fetching pinned psychonauts-decomp commit $DECOMP_COMMIT..."\n'
        'git -C "$DECOMP_DIR" fetch --depth 1 origin "$DECOMP_COMMIT"\n'
        'git -C "$DECOMP_DIR" checkout --force FETCH_HEAD\n'
        'bash "$DECOMP_DIR/recomp/build_recomp.sh" "$SOURCE_PATH" "$OUT_BIN.new" "$EXTRACT_DIR"\n'
        # Replaced in one step, so a cancelled build leaves the old one whole
        'mv -f "$OUT_BIN.new" "$OUT_BIN"\n'
        'if [ "$IS_GOG_SOURCE" = 1 ]; then touch "$MARKER"; fi\n'
    )
    proc = subprocess.Popen(
        [
            "bash", "-c", script, "--",
            str(repo_dir), str(source_path), str(out_bin), str(game_data), PINNED_DECOMP_COMMIT,
            "1" if detect_source(source_path)[0] == SourceKind.GOG_OFFLINE_INSTALLER else "0",
        ],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        errors="replace",
        start_new_session=True,
        env=build_environment(),
    )
    assert proc.stdout is not None
    if job is not None:
        job.attach(proc)
    progress = (0.02, "Starting Recomp build...")
    if on_progress:
        on_progress(*progress)
    for line in proc.stdout:
        if on_log:
            on_log(line)
        updated = parse_build_progress(line, progress)
        if updated != progress:
            progress = updated
            if on_progress:
                on_progress(*progress)
    proc.stdout.close()
    rc = proc.wait()
    if job is not None and job.cancelled:
        return False, "Build cancelled."
    if rc == 0:
        try:
            build_commit_path(cache_home).write_text(PINNED_DECOMP_COMMIT + "\n", encoding="utf-8")
        except OSError as error:
            return False, f"The build finished, but its version couldn't be saved: {error}"
        if on_progress:
            on_progress(1.0, "Recomp build complete!")
        return True, str(out_bin)
    return False, f"Build exited with status {rc}."


def game_folder(source_path: Path | None, data_home: Path | None = None) -> Path | None:
    """The Windows copy of the game that Recomp plays from. None when there isn't one."""
    kind, resolved = detect_source(source_path)
    if kind == SourceKind.INSTALLED_FOLDER:
        return resolved
    return extracted_game_data_dir(data_home) if kind == SourceKind.GOG_OFFLINE_INSTALLER else None


def options_environment(
    settings: DisplaySettings,
    fixes: ModernizationFixes,
    controls: ControlSettings,
    graphics: EnhancedGraphicsSettings,
    gameplay: GameplaySettings,
    cut_level: str = "",
) -> dict[str, str]:
    """Every option of the launcher's that isn't in a file. scripts/check_recomp_options.py checks that each is used."""
    env = build_graphics_env_vars(graphics)
    env["PSY_CAM_NO_AUTO_LEVEL"] = "0" if controls.auto_level_camera_pitch else "1"
    tweaks = build_tweak_list(gameplay, fixes)
    if cut_level:
        tweaks = f"cut_level_{cut_level},{tweaks}".rstrip(",")
    env["PSY_TWEAKS"] = tweaks
    env["PSY_RECOMP_FULLSCREEN"] = "1" if settings.fullscreen else "0"
    env["PSY_RECOMP_VSYNC"] = "1" if settings.vsync else "0"
    env["PSY_FRAME_LIMIT"] = str(settings.frame_limit)
    env["PSY_CTRL_SWAP_ABXY"] = "1" if controls.controller_swap_abxy else "0"
    return env


def play(
    source_path: Path,
    settings: DisplaySettings,
    fixes: ModernizationFixes,
    controls: ControlSettings,
    graphics: EnhancedGraphicsSettings,
    gameplay: GameplaySettings,
    cut_level: str = "",
    extra_args: list[str] | None = None,
    cache_home: Path | None = None,
    data_home: Path | None = None,
) -> subprocess.Popen:
    """Starts single player with the launcher's options, in a leftover level if there's one."""
    if supports_library(cache_home) and not find_library():
        raise RuntimeError("Part of Brain Tumbler is missing, so your options can't be used. Install it again.")
    if cut_level and not supports_library(cache_home):
        raise RuntimeError("Rebuild Recomp first. This build can't start the museum or leftover levels.")
    saves = recomp_save_dir(data_home)
    saves.mkdir(parents=True, exist_ok=True)
    apply_profile_fixes(fixes, data_dir=saves, game_dir=None, controls=controls)
    # The game looks in the save folder first, so its own folder isn't changed
    apply_controller_prompt_pack(saves, controls.controller_prompts)
    return launch_recomp(
        source_path,
        cache_home=cache_home,
        data_home=data_home,
        display_settings_ini=display_settings_text(settings),
        env_overrides=options_environment(settings, fixes, controls, graphics, gameplay, cut_level),
        extra_args=extra_args,
    )


def launch_recomp(
    source_path: Path,
    cache_home: Path | None = None,
    data_home: Path | None = None,
    display_settings_ini: str | None = None,
    env_overrides: dict[str, str] | None = None,
    extra_args: list[str] | None = None,
) -> subprocess.Popen:
    bin_path = recomp_binary_path(cache_home)
    if not (bin_path.is_file() and os.access(bin_path, os.X_OK)):
        raise FileNotFoundError("Build Recomp first.")
    runtime_game_dir = game_folder(source_path, data_home)
    if runtime_game_dir is None:
        raise ValueError("Choose a valid Windows Psychonauts folder or GOG offline installer first.")
    saves = recomp_save_dir(data_home)
    saves.mkdir(parents=True, exist_ok=True)
    if display_settings_ini is not None:
        (saves / "DisplaySettings.ini").write_text(display_settings_ini, encoding="utf-8")
    env = os.environ.copy()
    for name in ("RECOMP_PLUGIN", "BRAIN_TUMBLER_MULTIPLAYER"):
        env.pop(name, None)
    if env_overrides:
        env.update(env_overrides)
    library = find_library()
    if library is not None and supports_library(cache_home):
        env["RECOMP_PLUGIN"] = str(library)
    cmd = [str(bin_path), str(runtime_game_dir), str(saves)]
    if extra_args:
        cmd.extend(extra_args)
    return subprocess.Popen(cmd, cwd=str(runtime_game_dir), env=env)
