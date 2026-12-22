#!/usr/bin/env python3
"""Put shared/tweaks/tweaks.lua into the game library. --check fails if that's out of date."""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
LUA = ROOT / "shared/tweaks/tweaks.lua"
HEADER = ROOT / "src/adapter/shared_tweaks_lua.h"
# The launcher may be loaded in the same game, so this copy gets its own names.
PREFIX = ("PsyLauncher", "PsyCoopTweak")
SEGMENT = 14000  # Microsoft's compiler refuses a longer literal, but joins neighbours
LIMIT = 32768  # the game's Lua, see docs/developer-guide.md


def render(lua: str) -> str:
    lua = lua[:lua.index("function PsyLauncherTick()")]  # only the launcher uses it
    lines = [line.strip() for line in lua.replace(*PREFIX).splitlines()]
    segments = [""]
    for line in lines:
        if not line or line.startswith("--"):
            continue
        if len(segments[-1]) + len(line) > SEGMENT:
            segments.append("")
        segments[-1] += line + "\n"
    if sum(map(len, segments)) >= LIMIT:
        sys.exit("tweaks.lua is too long to load at once")
    body = "\n".join(f'R"lua({segment})lua"' for segment in segments)
    return (
        "// Generated from shared/tweaks/tweaks.lua by scripts/sync_tweaks.py. Do not edit.\n"
        "#pragma once\n\nnamespace psycoop {\n\n"
        f"constexpr const char* kSharedTweaksLua =\n{body};\n\n}} // namespace psycoop\n"
    )


def main() -> int:
    text = render(LUA.read_text(encoding="utf-8"))
    if "--check" in sys.argv[1:]:
        if not HEADER.is_file() or HEADER.read_text(encoding="utf-8") != text:
            print("Run python3 scripts/sync_tweaks.py", file=sys.stderr)
            return 1
        return 0
    HEADER.write_text(text, encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
