#!/usr/bin/env python3
"""Puts what makes this Brain Tumbler ours into every file that needs it.

    python scripts/sync_product.py            writes the values from product.json
    python scripts/sync_product.py --check    fails when a file has another one

Someone who makes their own version changes brain-tumbler/platforms/shared/product.json and runs this.
See "Making Your Own Version" in CONTRIBUTING.md.

    game         the ID that PsyNet servers keep rooms apart by
    server       the PsyNet server used unless the player picks another
    repository   where updates, the current server address and the blocked names come from
    discordApp   the Discord application that shows as "Playing Brain Tumbler"
"""

from __future__ import annotations

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = "brain-tumbler"
PRODUCT = f"{APP}/platforms/shared/product.json"

FORMATS = {
    "game": r"[a-z0-9_-]{1,16}",
    "server": r"[A-Za-z0-9.-]{1,253}:[0-9]{1,5}",
    "repository": r"[A-Za-z0-9-]{1,39}/[A-Za-z0-9._-]{1,100}",
    "discordApp": r"[0-9]{17,20}",
}

RAW = r"raw\.githubusercontent\.com/({})/main/"
# Each file, what it holds, the text around it with {} for the value, and how often it's there
PLACES = [
    ("scripts/check_psynet.py", "game", r'PSYRELAY1\|(?:LIST3|MENU)\|({})["|]', 3),
    ("src/core/product.h", "game", r'kGameId = "({})"', 1),
    ("src/core/product.h", "server", r'define PSYNET_DEFAULT_SERVER "({})"', 1),
    ("src/core/product.h", "discordApp", r'kDiscordAppId = "({})"', 1),
    ("deploy/psynet.txt", "server", r"\A({})\n\Z", 1),
    ("deploy/dedicated/server.ini.example", "server", r"(?m)^directory = ({})$", 1),
    ("launcher/brain_tumbler_multiplayer/network_helpers.py", "game", r'PSYNET_GAME = "({})"', 1),
    ("launcher/brain_tumbler_multiplayer/starter.py", "server", r'DEFAULT_PSYNET_DIRECTORY = "({})"', 1),
    ("launcher/brain_tumbler_multiplayer/starter.py", "repository", RAW, 1),
    ("launcher/brain_tumbler_multiplayer/server.py", "server", r'DEFAULT_DIRECTORY = "({})"', 1),
    ("launcher/brain_tumbler_multiplayer/content_filter.py", "repository", RAW, 1),
    ("launcher/brain_tumbler_multiplayer/discord_join.py", "discordApp", r'DISCORD_APP_ID = "({})"', 1),
    ("platforms/windows/common/ProductInfo.cs", "repository", r'RepoSlug = "({})"', 1),
    ("platforms/windows/launcher/MultiplayerCore.cs", "game", r'PsyNetGame = "({})"', 1),
    ("platforms/windows/launcher/MultiplayerCore.cs", "server", r'CommunityDirectoryFallback = "({})"', 1),
    ("platforms/windows/launcher/MultiplayerCore.cs", "repository", RAW, 2),
    ("platforms/windows/launcher/DiscordJoin.cs", "discordApp", r'AppId = "({})"', 1),
    ("platforms/macos/Sources/LauncherCore/MultiplayerCore.swift", "game", r'psyNetGame = "({})"', 1),
    ("platforms/macos/Sources/LauncherCore/MultiplayerCore.swift", "repository", RAW, 1),
    ("platforms/macos/Sources/LauncherCore/DiscordJoin.swift", "discordApp", r'appId = "({})"', 1),
    ("platforms/macos/Sources/BrainTumblerMultiplayer/Starter.swift", "server", r'defaultPsyNetDirectory = "({})"', 1),
    ("platforms/macos/Sources/BrainTumblerMultiplayer/Starter.swift", "repository", RAW, 1),
    (f"{APP}/brain_tumbler/core/online.py", "game", r'"PSYRELAY1\|LIST3\|({})"', 1),
    (f"{APP}/brain_tumbler/core/online.py", "server", r'DEFAULT_SERVER = "({})"', 1),
    (f"{APP}/brain_tumbler/core/online.py", "repository", RAW, 1),
    (f"{APP}/brain_tumbler/core/updater.py", "repository", r'LAUNCHER_REPO = "({})"', 1),
    (f"{APP}/platforms/windows/common/ProductInfo.cs", "repository", r'RepoSlug = "({})"', 1),
    (f"{APP}/platforms/windows/launcher/OnlinePlayers.cs", "game", r'"PSYRELAY1\|LIST3\|({})"', 1),
    (f"{APP}/platforms/windows/launcher/OnlinePlayers.cs", "server", r'DefaultServer = "({})"', 1),
    (f"{APP}/platforms/windows/launcher/OnlinePlayers.cs", "repository", RAW, 1),
    (f"{APP}/platforms/windows/setup/Installer.cs", "discordApp", r'Classes\\discord-({})"', 1),
    (f"{APP}/platforms/macos/Sources/OnlinePlayers.swift", "game", r'"PSYRELAY1\|LIST3\|({})"', 1),
    (f"{APP}/platforms/macos/Sources/OnlinePlayers.swift", "server", r'defaultServer = "({})"', 1),
    (f"{APP}/platforms/macos/Sources/OnlinePlayers.swift", "repository", RAW, 1),
    (f"{APP}/platforms/macos/Sources/BrainTumblerApp.swift", "repository", r'static let repo = "({})"', 1),
    (f"{APP}/packaging/io.github.coreydwillis.brain-tumbler.Multiplayer.desktop", "discordApp",
     r"x-scheme-handler/discord-({})", 1),
]


def read_product(root: Path) -> dict[str, str]:
    product = json.loads((root / PRODUCT).read_text(encoding="utf-8"))
    values = {}
    for key, form in FORMATS.items():
        value = product.get(key)
        if key == "repository" and isinstance(value, str):
            value = value.removeprefix("https://github.com/")
        if not isinstance(value, str) or not re.fullmatch(form, value):
            raise SystemExit(f"{PRODUCT}: {key} isn't valid")
        if key == "server" and not 1 <= int(value.rpartition(":")[2]) <= 65535:
            raise SystemExit(f"{PRODUCT}: the port in server has to be from 1 to 65535")
        values[key] = value
    return values


def sync(root: Path, check: bool = False) -> list[str]:
    """Returns the files that had another value. With check, leaves them as they are."""
    values = read_product(root)
    changed = []
    for name, key, around, expected in PLACES:
        path = root / name
        text = path.read_bytes().decode("utf-8")
        pattern = re.compile(around.replace("{}", FORMATS[key]))
        found = list(pattern.finditer(text))
        if len(found) != expected:
            raise SystemExit(f"{name}: expected {expected} of {key}, found {len(found)}. Update PLACES in {__file__}")
        for match in reversed(found):
            text = text[: match.start(1)] + values[key] + text[match.end(1):]
        if any(match.group(1) != values[key] for match in found):
            if name not in changed:
                changed.append(name)
            if not check:
                path.write_bytes(text.encode("utf-8"))
    return changed


if __name__ == "__main__":
    if sys.argv[1:] not in ([], ["--check"]):
        raise SystemExit(__doc__)
    checking = sys.argv[1:] == ["--check"]
    files = sync(ROOT, checking)
    if files and checking:
        raise SystemExit("Run python scripts/sync_product.py and commit:\n" + "\n".join(files))
    print("\n".join(files) if files else "Every file has the values from product.json")
