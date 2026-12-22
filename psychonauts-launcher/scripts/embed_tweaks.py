#!/usr/bin/env python3
"""Turn shared/tweaks/tweaks.lua into the C string that the game hooks compile in."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT.parent / "shared" / "tweaks" / "tweaks.lua"
HEADER = ROOT / "native" / "shared" / "tweaks_lua.h"


def render(lua: str) -> str:
    """Return the header text, without the Lua comments and blank lines."""
    out = [
        "/* Generated from shared/tweaks/tweaks.lua by scripts/embed_tweaks.py. Do not edit. */",
        "static const char PSY_TWEAKS_LUA[] =",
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
    text = render(SOURCE.read_text(encoding="utf-8"))
    if "--check" in sys.argv[1:]:
        if not HEADER.is_file() or HEADER.read_text(encoding="utf-8") != text:
            print("tweaks_lua.h is out of date. Run python3 scripts/embed_tweaks.py", file=sys.stderr)
            return 1
        return 0
    HEADER.write_text(text, encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
