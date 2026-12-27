#!/usr/bin/env python3
"""Marks the build that follows as an official release.

The Release workflow runs this before it builds. It writes src/official_build.h, which Git ignores and
src/net/public_listing.cpp includes when it's there. Every other build is unofficial by itself.

It does nothing in a copy of the repository, or for anything but a release tag, so a copy's own
releases stay out of Brain Tumbler's public list until they have their own game ID or server.
"""

from __future__ import annotations

import os
import sys
from pathlib import Path

HOME = "coreydwillis/brain-tumbler"
HEADER = Path(__file__).resolve().parents[1] / "src" / "official_build.h"


def is_official(repository: str, ref: str) -> bool:
    return repository == HOME and ref.startswith("refs/tags/v")


if __name__ == "__main__":
    if len(sys.argv) != 1:
        raise SystemExit(__doc__)
    if is_official(os.environ.get("GITHUB_REPOSITORY", ""), os.environ.get("GITHUB_REF", "")):
        HEADER.write_text("#pragma once\n#define BRAIN_TUMBLER_OFFICIAL 1\n", encoding="ascii")
        print("This build is an official release")
    else:
        print("This build isn't an official release")
