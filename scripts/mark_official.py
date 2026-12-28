#!/usr/bin/env python3
"""Marks the build that follows as an official release. Only the Release workflow runs this.

    python scripts/mark_official.py                                  before building
    python scripts/mark_official.py --done --in LIBRARY --not-in FILE ...   before uploading

The first writes src/official_build.h, which Git ignores and src/net/public_listing.cpp includes when
it's there. Every other build is unofficial by itself.

- Only release tags of coreydwillis/brain-tumbler are official, so a copy's releases stay out of our
  public list until they have their own game ID or server.
- The environment variable PSYNET_RELEASE_KEY holds the private key that official releases sign their
  rooms with, as <number>:<64 hex digits>. Without it, the build can't sign, and
  tests/test_public_listing.cpp stops it when servers know a key for the game. A copy with its own game
  can use its own key the same way.

The second checks that the key is in the libraries that need it and in none of the other files, and
removes the header again. Neither ever prints the key.
"""

from __future__ import annotations

import argparse
import os
import re
from pathlib import Path

HOME = "coreydwillis/brain-tumbler"
HEADER = Path(__file__).resolve().parents[1] / "src" / "official_build.h"


def is_official(repository: str, ref: str) -> bool:
    return repository == HOME and ref.startswith("refs/tags/v")


def check_tag(ref: str, tag: str) -> None:
    """A release started by hand on main would publish main's code, unofficial, under the tag's name."""
    if tag and ref != f"refs/tags/{tag}":
        raise SystemExit(f"This runs on {ref or 'no tag'}, not on the tag {tag}. "
                         "Start it again, and choose the tag under Use workflow from")


def header(repository: str, ref: str, key: str) -> str:
    if not ref.startswith("refs/tags/v"):
        return ""
    lines = []
    if is_official(repository, ref):
        lines.append("#define BRAIN_TUMBLER_OFFICIAL 1")
    if key:
        if not re.fullmatch(r"[1-9][0-9]{0,4}:[0-9a-f]{64}", key):
            raise SystemExit("The secret PSYNET_RELEASE_KEY isn't <number>:<64 hex digits>. "
                             "Make it again with make_game_key.py from psynet-server")
        # The same text as the secret, so GitHub hides it if a compiler ever shows this line
        lines.append(f'#define BRAIN_TUMBLER_RELEASE_KEY "{key}"')
    return "\n".join(["#pragma once", *lines, ""]) if lines else ""


def finish(path: Path, inside: list[Path], outside: list[Path]) -> None:
    text = path.read_text(encoding="ascii") if path.exists() else ""
    path.unlink(missing_ok=True)
    found = re.search(r'RELEASE_KEY "\d+:([0-9a-f]{64})"', text)
    if not found:
        print("This build has no release key")
        return
    forms = (found[1].encode("ascii"), found[1].encode("utf-16-le"), bytes.fromhex(found[1]))
    for file in inside:
        if forms[0] not in file.read_bytes():
            raise SystemExit(f"{file.name} doesn't have the release key, so it couldn't sign its rooms")
    for file in outside:
        data = file.read_bytes()
        if any(form in data for form in forms):
            raise SystemExit(f"{file.name} has the release key in it, and must not be shared")
    print(f"The release key is in {', '.join(file.name for file in inside)} and nowhere else")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--done", action="store_true", help="check the files and remove the header")
    parser.add_argument("--in", dest="inside", nargs="+", type=Path, default=[], help="libraries that need the key")
    parser.add_argument("--not-in", dest="outside", nargs="+", type=Path, default=[], help="files that must not have it")
    args = parser.parse_args()
    if args.done:
        finish(HEADER, args.inside, args.outside)
        return
    ref = os.environ.get("GITHUB_REF", "")
    check_tag(ref, os.environ.get("RELEASE_TAG", ""))
    text = header(os.environ.get("GITHUB_REPOSITORY", ""), ref,
                  os.environ.get("PSYNET_RELEASE_KEY", "").strip())
    HEADER.unlink(missing_ok=True)
    if text:
        HEADER.write_text(text, encoding="ascii")
    print("Official release" if "OFFICIAL" in text else "Not an official release",
          "with a release key" if "RELEASE_KEY" in text else "without a release key")


if __name__ == "__main__":
    main()
