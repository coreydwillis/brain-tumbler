"""Linux static-recompilation (recomp) engine helpers for Brain Tumbler / multiplayer.

Allows Linux users to choose between the original Linux version and a locally built
static recompilation generated from their own Steam/GOG Windows Psychonauts.exe.
"""
from __future__ import annotations

import hashlib
import os
import shutil
from dataclasses import dataclass
from enum import Enum
from pathlib import Path

EXPECTED_WINDOWS_EXE_SHA256 = "cec69da17e9a5a385f88b8667f9370bf25198a12604a4c251459f68ca077a7e3"
REQUIRED_TOOLS = ("python3", "cmake", "clang", "clang++")


class EngineMode(str, Enum):
    NATIVE = "native"
    RECOMP = "recomp"

    @classmethod
    def parse(cls, value: str | None) -> "EngineMode":
        if not value:
            return cls.NATIVE
        low = value.strip().lower()
        return cls.RECOMP if low == cls.RECOMP.value else cls.NATIVE


@dataclass(frozen=True)
class RecompReadiness:
    has_supported_windows_exe: bool
    has_cached_binary: bool
    missing_tools: tuple[str, ...]
    cached_binary_path: Path
    save_dir_path: Path

    @property
    def can_launch(self) -> bool:
        return self.has_supported_windows_exe and self.has_cached_binary

    @property
    def can_build(self) -> bool:
        return self.has_supported_windows_exe and not self.missing_tools


def find_windows_exe(path: Path) -> Path | None:
    """Locate Psychonauts.exe (case-insensitive) inside a folder, or accept the file directly."""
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


def sha256_file(path: Path) -> str | None:
    """Stream lowercase hex SHA-256 digest of a file."""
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


def default_cache_home() -> Path:
    xdg = os.environ.get("XDG_CACHE_HOME")
    if xdg:
        return Path(xdg)
    return Path.home() / ".cache"


def default_data_home() -> Path:
    xdg = os.environ.get("XDG_DATA_HOME")
    if xdg:
        return Path(xdg)
    return Path.home() / ".local" / "share"


def recomp_binary_path(cache_home: Path | None = None) -> Path:
    base = cache_home if cache_home is not None else default_cache_home()
    return base / "brain-tumbler" / "recomp" / "psychonauts"


def recomp_save_dir(data_home: Path | None = None) -> Path:
    base = data_home if data_home is not None else default_data_home()
    return base / "brain-tumbler" / "saves"


def missing_toolchain_tools(search_path: str | None = None) -> tuple[str, ...]:
    missing: list[str] = []
    for tool in REQUIRED_TOOLS:
        if shutil.which(tool, path=search_path) is None:
            missing.append(tool)
    return tuple(missing)


def check_recomp_readiness(
    windows_game_dir: Path | None,
    cache_home: Path | None = None,
    data_home: Path | None = None,
    search_path: str | None = None,
) -> RecompReadiness:
    bin_path = recomp_binary_path(cache_home)
    save_dir = recomp_save_dir(data_home)
    has_bin = bin_path.is_file() and os.access(bin_path, os.X_OK)
    has_exe = False
    if windows_game_dir is not None:
        exe = find_windows_exe(windows_game_dir)
        if exe is not None:
            has_exe = is_supported_windows_exe(exe)
    missing = missing_toolchain_tools(search_path=search_path)
    return RecompReadiness(
        has_supported_windows_exe=has_exe,
        has_cached_binary=has_bin,
        missing_tools=missing,
        cached_binary_path=bin_path,
        save_dir_path=save_dir,
    )


def build_recomp_command(
    decomp_repo: Path,
    windows_game_dir: Path,
    output_binary: Path,
) -> list[str]:
    script = decomp_repo / "recomp" / "build_recomp.sh"
    return ["bash", str(script), str(windows_game_dir), str(output_binary)]


def launch_recomp_command(
    binary_path: Path,
    windows_game_dir: Path,
    save_dir: Path,
    extra_args: list[str] | None = None,
) -> list[str]:
    cmd = [str(binary_path), str(windows_game_dir), str(save_dir)]
    if extra_args:
        cmd.extend(extra_args)
    return cmd
