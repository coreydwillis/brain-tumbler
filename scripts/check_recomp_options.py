#!/usr/bin/env python3
"""Fails when a launcher sends an option that nothing in Recomp uses, so that it can't be ignored without anyone noticing.

Options go to the game as environment variables that start with PSY_. Recomp's own drawing uses some of them, and
src/adapter/recomp_options.cpp the rest. This also checks that Recomp and our library agree on how they work together.

Usage: check_recomp_options.py FOLDER, with the psychonauts-decomp version that the launchers build
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LAUNCHERS = {
    "brain-tumbler/brain_tumbler": "*.py",
    "brain-tumbler/platforms/windows/launcher": "*.cs",
    "brain-tumbler/platforms/macos/Sources": "*.swift",
    "launcher/brain_tumbler_multiplayer": "*.py",
    "platforms/windows/launcher": "*.cs",
    "platforms/macos/Sources": "*.swift",
}
# Sent for the original game only, with the reason
ORIGINAL_ONLY = {
    "PSY_VIDEO_4_3": "the Bink blit hook currently supports native Windows only",
    "PSY_CTRL_HOTPLUG": "the Windows version misses controllers that are plugged in later, and Recomp doesn't",
    "PSY_WAYLAND_FIX_TEXTINPUT": "the Linux version's old SDL turns on the on-screen keyboard, and Recomp has its own SDL",
}
VERSIONED = (
    "brain-tumbler/brain_tumbler/core/recomp.py",
    "brain-tumbler/platforms/macos/Sources/RecompEngine.swift",
    "launcher/brain_tumbler_multiplayer/recomp.py",
    "platforms/macos/Sources/LauncherCore/RecompEngine.swift",
)


def names(text: str) -> set[str]:
    return set(re.findall(r'"(PSY_[A-Z0-9_]*[A-Z0-9])', text))


def main() -> int:
    runtime = Path(sys.argv[1]) / "recomp" / "runtime"
    problems = []

    sent: dict[str, str] = {}
    for folder, pattern in LAUNCHERS.items():
        found: set[str] = set()
        for path in sorted((ROOT / folder).rglob(pattern)):
            found |= names(path.read_text(encoding="utf-8"))
        if not found:
            problems.append(f"no options found in {folder}, so this script needs an update")
        for name in found:
            sent.setdefault(name, folder)
    used = names((ROOT / "src/adapter/recomp_options.cpp").read_text(encoding="utf-8"))
    for path in runtime.glob("*.c"):
        used |= names(path.read_text(encoding="utf-8"))
    for name in sorted(set(sent) - used - set(ORIGINAL_ONLY)):
        problems.append(f"{sent[name]} sends {name}, and nothing in Recomp uses it")
    for name in sorted(set(ORIGINAL_ONLY) - set(sent)):
        problems.append(f"{name} isn't sent any more, so take it out of ORIGINAL_ONLY")

    header = (ROOT / "src/adapter/recomp_plugin.h").read_text(encoding="utf-8")
    if header != (runtime / "plugin.h").read_text(encoding="utf-8"):
        problems.append("src/adapter/recomp_plugin.h and Recomp's plugin.h are different")
    version = re.search(r"#define (RECOMP_PLUGIN_VERSION) (\d+)", header)
    for path in VERSIONED:
        if not version or f'"{version[1]}={version[2]}"' not in (ROOT / path).read_text(encoding="utf-8"):
            problems.append(f"{path} looks for builds with another plugin version")

    for problem in problems:
        print(f"FAILED: {problem}")
    if not problems:
        print(f"ok: Recomp uses all {len(set(sent) - set(ORIGINAL_ONLY))} options that the launchers send")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
