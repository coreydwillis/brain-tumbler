#!/usr/bin/env python3
"""Turn the launcher's in-game scripts into the C strings that the game hooks compile in."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SHARED = ROOT / "native" / "shared"
# Script, header, name of the string
SCRIPTS = (
    (ROOT.parent / "shared" / "tweaks" / "tweaks.lua", SHARED / "tweaks_lua.h", "PSY_TWEAKS_LUA"),
    (SHARED / "museum.lua", SHARED / "museum_lua.h", "PSY_MUSEUM_LUA"),
)


def render(lua: str, source: str, name: str) -> str:
    """Return the header text, without the Lua comments and blank lines."""
    out = [
        f"/* Generated from {source} by scripts/embed_tweaks.py. Do not edit. */",
        f"static const char {name}[] =",
    ]
    for line in lua.splitlines():
        line = line.strip()
        if not line or line.startswith("--"):
            continue
        escaped = line.replace("\\", "\\\\").replace('"', '\\"')
        out.append(f'    "{escaped}\\n"')
    out[-1] += ";"
    return "\n".join(out) + "\n"


def main() -> int:
    check = "--check" in sys.argv[1:]
    for script, header, name in SCRIPTS:
        text = render(script.read_text(encoding="utf-8"), script.relative_to(ROOT.parent).as_posix(), name)
        if not check:
            header.write_text(text, encoding="utf-8", newline="\n")
        elif not header.is_file() or header.read_text(encoding="utf-8") != text:
            print(f"{header.name} is out of date. Run python3 scripts/embed_tweaks.py", file=sys.stderr)
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
