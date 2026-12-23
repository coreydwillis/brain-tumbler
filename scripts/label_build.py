#!/usr/bin/env python3
"""Adds a build number to Brain Tumbler's version, so no two test builds look the same.

    python scripts/label_build.py 128 7120afe

2.1.0-alpha.0 becomes 2.1.0-alpha.0+128.7120afe in every file that a build reads. Run it on a fresh
checkout before building, and don't commit the result. Releases aren't labelled: their own version
is already different each time.

Update checks ignore everything after the +.
"""

from __future__ import annotations

import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = "psychonauts-launcher"
# The first version in each file is the current one
FILES = {
    f"{APP}/platforms/shared/product.json": r'"version": "([^"]+)"',
    f"{APP}/psychonauts_launcher/__init__.py": r'(?m)^VERSION = "([^"]+)"',
    f"{APP}/packaging/io.github.coreydwillis.PsychonautsLauncher.metainfo.xml": r'<release version="([^"]+)"',
}


def label(root: Path, number: str, commit: str) -> str:
    if not re.fullmatch(r"\d+", number) or not re.fullmatch(r"[0-9a-f]{7,40}", commit):
        raise SystemExit("Give the build number and the commit, such as: 128 7120afe")
    found = {}
    for name, pattern in FILES.items():
        text = (root / name).read_bytes().decode("utf-8")
        match = re.search(pattern, text)
        if not match:
            raise SystemExit(f"No version found in {name}")
        found[name] = (text, match)
    versions = {match.group(1) for _, match in found.values()}
    if len(versions) != 1:
        raise SystemExit(f"These files don't have the same version: {', '.join(FILES)}")
    version = versions.pop()
    if "+" in version:
        raise SystemExit(f"{version} already has a build number")
    version += f"+{number}.{commit[:7]}"
    for name, (text, match) in found.items():
        (root / name).write_bytes((text[: match.start(1)] + version + text[match.end(1) :]).encode("utf-8"))
    return version


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    version = label(ROOT, sys.argv[1], sys.argv[2])
    print(version)
    # Later steps of the workflow use it to name the downloads
    if env := os.environ.get("GITHUB_ENV"):
        with open(env, "a", encoding="utf-8") as out:
            out.write(f"BRAIN_TUMBLER_VERSION={version}\n")
