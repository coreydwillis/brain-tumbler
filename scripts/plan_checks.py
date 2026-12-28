#!/usr/bin/env python3
"""Decides what the CI Build workflow does for an event. docs/developer-guide.md explains when builds run.

It writes these outputs:

mode     full (all builds the change needs), quick (tests only, builds are held), or none
checks   the names that the last job reports. The four that main requires are only here in full mode, so a
         commit whose builds were held never has them and can't be merged.
linux, windows, macos, flatpak    whether the change can affect that system

Anything unexpected ends in an error or in building everything, never in fewer builds.
"""

from __future__ import annotations

import json
import os
import subprocess

LABEL = "build"
# The checks that main requires. Never use one of these names for another job: GitHub counts a skipped
# required check as passed.
REQUIRED = ("build-core-linux", "build-linux-preload-x86", "build-macos-x86_64", "build-win32")
HELD = "Builds wait for Ready for review or the build label"

TEXT = ("docs/", "assets/", "_layouts/", ".github/ISSUE_TEMPLATE/")
TEXT_FILES = ("_config.yml", ".github/CODEOWNERS", ".github/pull_request_template.md", ".github/release-notes.md")
# Files that only one system's builds read. The quick tests also read them, and always run.
ONLY = {
    "linux": ("packaging/stage-multiplayer.sh", "brain-tumbler/packaging/", "brain-tumbler/native/linux/", "src/adapter/linux_"),
    "macos": ("platforms/macos/", "brain-tumbler/platforms/macos/", "brain-tumbler/native/macos/", "src/adapter/macos_"),
    "windows": ("platforms/windows/", "brain-tumbler/platforms/windows/", "brain-tumbler/native/windows/"),
}
# The Flatpak manifest build and its update test take 16 minutes. A release changes the metainfo file, so it runs them.
FLATPAK = (
    "packaging/", "brain-tumbler/packaging/", "brain-tumbler/scripts/test_flatpak", "brain-tumbler/scripts/test_recomp_tools.py",
    "scripts/flatpak_repo.py", "brain-tumbler/scripts/ci_flatpak_build.sh", "scripts/plan_checks.py", ".github/workflows/build.yml", ".github/workflows/launcher.yml",
)


def is_text(status: str, name: str) -> bool:
    if name.startswith(TEXT) or name in TEXT_FILES:
        return True
    # The packages contain some of the other ones, so taking one away can break a build
    return name.endswith(".md") and status in ("A", "M")


def affected(files: list[tuple[str, str]] | None) -> dict[str, bool]:
    """What the changed files, as (status, name), can affect. None means it isn't known."""
    if files is None:
        return {"linux": True, "windows": True, "macos": True, "flatpak": True}
    names = [name for status, name in files if not is_text(status, name)]
    systems = {system: False for system in ("linux", "windows", "macos")}
    for name in names:
        only = [system for system, prefixes in ONLY.items() if name.startswith(prefixes)]
        for system in only or systems:
            systems[system] = True
    return {**systems, "flatpak": any(name.startswith(FLATPAK) for name in names)}


def plan(event_name: str, event: dict, files: list[tuple[str, str]] | None, tested: bool = False) -> dict:
    result: dict = {"mode": "full", "checks": list(REQUIRED), **affected(files)}
    if event_name != "pull_request":
        if tested:
            result.update(mode="none", checks=["Already tested in the pull request"])
        return result
    action = event["action"]
    if action == "labeled" and event["label"]["name"] != LABEL:
        result.update(mode="none", checks=["Nothing to do for this label"])
    elif not any(result[system] for system in ("linux", "windows", "macos")):
        pass  # Only text changed, so there's nothing to hold
    elif action == "labeled" or (action in ("opened", "reopened", "ready_for_review") and event["pull_request"]["draft"] is False):
        pass
    else:
        result.update(mode="quick", checks=[HELD])
    return result


def changed_files() -> list[tuple[str, str]]:
    """What the pull request changes, from the merge commit that GitHub checks out: main first, then the pull request."""
    git = ["git", "diff", "--name-status", "--no-renames", "-z", "HEAD^1...HEAD^2"]
    parts = subprocess.run(git, check=True, capture_output=True, text=True).stdout.split("\0")[:-1]
    return list(zip(parts[::2], parts[1::2]))


def main() -> None:
    event_name = os.environ["GITHUB_EVENT_NAME"]
    with open(os.environ["GITHUB_EVENT_PATH"], encoding="utf-8") as source:
        event = json.load(source)
    files = changed_files() if event_name == "pull_request" else None
    if files == []:
        files = None
    result = plan(event_name, event, files, os.environ.get("TESTED") == "true")
    lines = [f"{key}={value if isinstance(value, str) else json.dumps(value)}" for key, value in result.items()]
    print("\n".join(lines))
    with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as out:
        out.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
