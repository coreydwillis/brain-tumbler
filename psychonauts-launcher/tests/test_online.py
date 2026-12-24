"""The front page's count of online players."""
from __future__ import annotations

import os
import re
import unittest
from pathlib import Path
from unittest import mock

from psychonauts_launcher.core import online
from tests.fake_psynet import FakePsyNet, full_list, lobby

ROOT = Path(__file__).resolve().parents[1]


class TestOnlinePlayers(unittest.TestCase):
    def setUp(self) -> None:
        patch = mock.patch.object(online, "ATTEMPT_SECONDS", 0.2)
        patch.start()
        self.addCleanup(patch.stop)

    def count(self, *lists: list[str]) -> int | None:
        with FakePsyNet(0, *lists) as server:
            return online.count_players(server.address)

    def test_adds_up_every_listed_room(self) -> None:
        self.assertEqual(self.count(full_list(3, 2, 0)), 5)
        self.assertEqual(self.count([lobby("A", 4, password=1), lobby("B", 1, version=99), "PSYRELAY1|LIST_END|2"]), 5)

    def test_no_rooms_is_zero_and_not_unknown(self) -> None:
        self.assertEqual(self.count(full_list()), 0)

    def test_end_marker_can_arrive_first_and_rooms_twice(self) -> None:
        rooms = full_list(3, 2)
        self.assertEqual(self.count([rooms[2], rooms[0], rooms[0], rooms[1]]), 5)

    def test_asks_again_when_a_room_is_lost(self) -> None:
        self.assertEqual(self.count(full_list(3, 2)[1:], full_list(3, 2)), 5)

    def test_unknown_without_a_complete_list(self) -> None:
        self.assertIsNone(self.count(full_list(3, 2)[1:]))
        self.assertIsNone(self.count(["PSYRELAY1|UNSUPPORTED_GAME|psychonauts"]))
        self.assertIsNone(self.count(["PSYRELAY1|LOBBY|A", "\x00|", lobby("A", -1), "PSYRELAY1|LIST_END|x"]))

    def test_unknown_when_the_server_is_down(self) -> None:
        with FakePsyNet(0, []) as server:
            address = server.address
        self.assertIsNone(online.count_players(address))

    def test_label(self) -> None:
        self.assertEqual([online.label(n) for n in (0, 1, 2)],
                         ["No players online", "1 player online", "2 players online"])

    def test_asks_more_often_while_nobody_is_online(self) -> None:
        self.assertEqual([online.refresh_seconds(n) for n in (0, 1, 5, None)], [10, 30, 30, 30])

    def test_every_app_waits_as_long(self) -> None:
        for name in ("psychonauts_launcher/core/online.py", "platforms/windows/launcher/OnlinePlayers.cs",
                     "platforms/macos/Sources/OnlinePlayers.swift"):
            text = (ROOT / name).read_text(encoding="utf-8")
            self.assertRegex(text, r"10 if players == 0 else 30|players == 0 \? 10 : 30", name)

    def test_server_address(self) -> None:
        self.assertEqual(online.parse_server("# ours\n\nplay.example.org:27779\n"), ("play.example.org", 27779))
        for bad in ("", "example.org", "example.org:0", "example.org:70000", "a b:1", "http://x:1"):
            self.assertIsNone(online.parse_server(bad), bad)
        with mock.patch.dict(os.environ, {"PSYCOOP_DIRECTORY": "127.0.0.1:5"}):
            self.assertEqual(online.find_server(), ("127.0.0.1", 5))
        with mock.patch.dict(os.environ, {"PSYCOOP_DIRECTORY": ""}), \
                mock.patch.object(online, "_found_server", None), \
                mock.patch("urllib.request.urlopen", side_effect=OSError):
            self.assertEqual(online.find_server(), online.parse_server(online.DEFAULT_SERVER))

    def test_every_app_uses_the_same_default_server(self) -> None:
        published = (ROOT.parent / "deploy/psynet.txt").read_text(encoding="utf-8").strip()
        for name in ("psychonauts_launcher/core/online.py", "platforms/windows/launcher/OnlinePlayers.cs",
                     "platforms/macos/Sources/OnlinePlayers.swift"):
            found = re.search(r'default_?server\s*=\s*"([^"]+)"', (ROOT / name).read_text(encoding="utf-8"), re.I)
            self.assertEqual(found and found[1], published, name)


if __name__ == "__main__":
    unittest.main()
