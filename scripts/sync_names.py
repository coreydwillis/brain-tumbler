"""Embed the reviewed list for offline launches, hosts and relay builds."""
import json
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[1]
lines = (root / "moderation/blocked-names.txt").read_text(encoding="utf8").splitlines()
entries = [x for x in lines if x and not x.startswith("#")]
if not entries or len(entries) != len(set(entries)) or not all(
    re.fullmatch("[a-z]+(?: [a-z]+)*", x) for x in entries
):
    sys.exit("Expected unique lowercase words or phrases")
literal = json.dumps("\n".join(entries))
for path in (
    "launcher/brain_tumbler_multiplayer/content_filter.py",
    "platforms/macos/Sources/LauncherCore/MultiplayerCore.swift",
    "platforms/windows/launcher/MultiplayerCore.cs",
    "src/net/content_filter.h",
):
    file = root / path
    source = file.read_text(encoding="utf8")
    result, count = re.subn(r'BUNDLED_NAMES = ".*?"', lambda _: "BUNDLED_NAMES = " + literal, source)
    if count != 1:
        sys.exit("Missing or duplicate list in " + path)
    if source != result:
        if "--check" in sys.argv:
            sys.exit("Run python scripts/sync_names.py and commit " + path)
        file.write_text(result, encoding="utf8")
