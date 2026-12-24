"""Discord Join / Invite to Join: framing, invite checks, link registration and a live fake Discord."""

import json
import os
import re
import socket
import struct
import sys
import tempfile
import threading
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "launcher"))

from brain_tumbler_multiplayer import core, discord_join, network_helpers  # noqa: E402


def dispatch(evt: str, data: dict) -> str:
    return json.dumps({"cmd": "DISPATCH", "evt": evt, "data": data})


class DiscordFramingTests(unittest.TestCase):
    def test_round_trip_and_partial(self):
        a = discord_join.encode_frame(discord_join.OP_FRAME, {"a": 1})
        b = discord_join.encode_frame(discord_join.OP_PING, "{}")
        buf = bytearray(a[:5])
        self.assertEqual(discord_join.decode_frames(buf), [])
        buf.extend(a[5:] + b)
        self.assertEqual(
            discord_join.decode_frames(buf),
            [(discord_join.OP_FRAME, '{"a":1}'), (discord_join.OP_PING, "{}")],
        )
        self.assertEqual(buf, bytearray())

    def test_rejects_impossible_frames(self):
        with self.assertRaises(ValueError):
            discord_join.decode_frames(bytearray(struct.pack("<II", 1, 10_000_000)))
        with self.assertRaises(ValueError):
            discord_join.decode_frames(bytearray(struct.pack("<II", 9, 0)))


class DiscordPipeReadTests(unittest.TestCase):
    def test_short_pipe_reads_are_joined(self):
        frame = discord_join.encode_frame(discord_join.OP_FRAME, {"a": 1})

        class TrickleePipe:
            def __init__(self, data):
                self.data = data

            def read(self, n):
                part, self.data = self.data[: min(n, 3)], self.data[min(n, 3) :]
                return part

        c = discord_join._Conn()
        c.pipe = TrickleePipe(frame + frame)
        self.assertEqual(c.recv(1.0), [(discord_join.OP_FRAME, '{"a":1}')])
        self.assertEqual(c.recv(1.0), [(discord_join.OP_FRAME, '{"a":1}')])
        with self.assertRaises(OSError):
            c.recv(1.0)


class DiscordInviteTests(unittest.TestCase):
    def test_accepts_only_valid_psynet_invites(self):
        good = "braintumbler://psynet.example.com:27779/CAMP-482"
        self.assertEqual(discord_join.join_secret_from_event(dispatch("ACTIVITY_JOIN", {"secret": good})), good)
        self.assertEqual(
            discord_join.join_secret_from_event(dispatch("ACTIVITY_JOIN", {"secret": "CAMP-482@203.0.113.9:27779"})),
            "CAMP-482@203.0.113.9:27779",
        )
        # With the room's password in it, for hosts who include it. Even the longest one gets through whole.
        long = "braintumbler://" + "a" * 60 + ".example.com:27779/CAMP-482#ABCDEFGHJKMNPQRS." + "b" * 86
        self.assertEqual(discord_join.join_secret_from_event(dispatch("ACTIVITY_JOIN", {"secret": long})), long)
        for bad in (
            "https://evil.example.com/x",
            "braintumbler://evil.example.com:27779/../../etc",
            "braintumbler://bad host/CAMP-482",
            "braintumbler://psynet.example.com:27779/1234",
            "x" * 400,
            "",
        ):
            self.assertIsNone(discord_join.join_secret_from_event(dispatch("ACTIVITY_JOIN", {"secret": bad})), bad)
        self.assertIsNone(discord_join.join_secret_from_event(dispatch("ACTIVITY_SPECTATE", {"secret": good})))
        self.assertIsNone(discord_join.join_secret_from_event(json.dumps({"cmd": "SET_ACTIVITY", "data": {"secret": good}})))
        self.assertIsNone(discord_join.join_secret_from_event(dispatch("ACTIVITY_JOIN", {"secret": 42})))
        self.assertIsNone(discord_join.join_secret_from_event("not json"))

    def test_invite_password_stays_out_of_the_settings_file(self):
        fp = "ABCDEFGHJKMNPQRS"
        strip = network_helpers.without_invite_password
        self.assertEqual(strip(f"braintumbler://a.example.com:1/CAMP-482#{fp}.c2VjcmV0"), f"braintumbler://a.example.com:1/CAMP-482#{fp}")
        self.assertEqual(strip("CAMP-482@a.example.com#.c2VjcmV0"), "CAMP-482@a.example.com")
        for same in ("", "CAMP-482@a.example.com:1", f"CAMP-482@a.example.com#{fp}", "PSY-1.2"):
            self.assertEqual(strip(same), same)
        with tempfile.TemporaryDirectory() as d:
            cfg = core.LauncherConfig(join=f"braintumbler://a.example.com:1/CAMP-482#{fp}.c2VjcmV0")
            text = core.write_ini(Path(d), cfg).read_text(encoding="utf-8")
        self.assertIn(f"join = braintumbler://a.example.com:1/CAMP-482#{fp}\n", text)
        self.assertNotIn("c2VjcmV0", text)

    def test_app_id_and_launch_args(self):
        self.assertTrue(discord_join.is_valid_app_id("123456789012345678"))
        for bad in ("", "123", "12345678901234567x", "١٢٣٤٥٦٧٨٩٠١٢٣٤٥٦٧٨"):
            self.assertFalse(discord_join.is_valid_app_id(bad), bad)
        self.assertTrue(discord_join.is_discord_launch_arg("--discord-join"))
        self.assertTrue(discord_join.is_discord_launch_arg("discord-123456789012345678://"))
        self.assertFalse(discord_join.is_discord_launch_arg("braintumbler://psynet.example.com/CAMP-482"))

    def test_no_app_id_means_no_listener(self):
        self.assertIsNone(discord_join.start_listener(lambda _i: None, app_id=""))


@unittest.skipUnless(sys.platform.startswith("linux"), "Linux link registration")
class DiscordRegistrationTests(unittest.TestCase):
    def test_writes_hidden_desktop_entry(self):
        old = os.environ.pop("FLATPAK_ID", None)
        try:
            with tempfile.TemporaryDirectory() as td:
                path = discord_join.register_launch_handler("123456789012345678", home=Path(td))
                self.assertIsNotNone(path)
                text = path.read_text(encoding="utf-8")
                self.assertIn("MimeType=x-scheme-handler/discord-123456789012345678;", text)
                self.assertIn("--discord-join %u", text)
                self.assertIn("NoDisplay=true", text)
                self.assertIsNone(discord_join.register_launch_handler("", home=Path(td)))
                os.environ["FLATPAK_ID"] = "io.github.coreydwillis.brain-tumbler.Multiplayer"
                self.assertIsNone(discord_join.register_launch_handler("123456789012345678", home=Path(td)))
        finally:
            os.environ.pop("FLATPAK_ID", None)
            if old is not None:
                os.environ["FLATPAK_ID"] = old

    def test_exec_quoting(self):
        self.assertEqual(discord_join._desktop_exec(["/usr/bin/x", "--discord-join"]), "/usr/bin/x --discord-join")
        self.assertEqual(discord_join._desktop_exec(["/opt/My Games/x$y"]), '"/opt/My Games/x\\$y"')


@unittest.skipIf(sys.platform == "win32", "Unix socket fake")
class DiscordLiveListenerTests(unittest.TestCase):
    def test_subscribes_and_delivers_join(self):
        with tempfile.TemporaryDirectory() as td:
            old_env = {k: os.environ.get(k) for k in ("XDG_RUNTIME_DIR", "TMPDIR")}
            os.environ["XDG_RUNTIME_DIR"] = td
            os.environ.pop("TMPDIR", None)
            srv = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            srv.bind(os.path.join(td, "discord-ipc-0"))
            srv.listen(1)
            seen: dict = {}
            got: list[str] = []
            done = threading.Event()

            def fake_discord():
                c, _ = srv.accept()
                c.settimeout(5)
                buf = bytearray()

                def read_one():
                    while True:
                        frames = discord_join.decode_frames(buf)
                        if frames:
                            return frames[0]
                        chunk = c.recv(4096)
                        if not chunk:
                            return None
                        buf.extend(chunk)

                seen["handshake"] = read_one()
                c.sendall(discord_join.encode_frame(1, dispatch("READY", {"v": 1})))
                seen["subscribe"] = read_one()
                c.sendall(discord_join.encode_frame(1, dispatch("ACTIVITY_JOIN", {"secret": "https://evil.example.com"})))
                c.sendall(
                    discord_join.encode_frame(
                        1, dispatch("ACTIVITY_JOIN", {"secret": "braintumbler://psynet.example.com:27779/LAVA-1"})
                    )
                )
                done.wait(5)
                c.close()

            t = threading.Thread(target=fake_discord, daemon=True)
            t.start()

            def on_invite(inv):
                got.append(inv)
                done.set()

            listener = discord_join.start_listener(on_invite, app_id="123456789012345678")
            try:
                self.assertTrue(done.wait(10))
            finally:
                listener.stop()
                t.join(5)
                srv.close()
                for k, v in old_env.items():
                    if v is None:
                        os.environ.pop(k, None)
                    else:
                        os.environ[k] = v

            self.assertEqual(got, ["braintumbler://psynet.example.com:27779/LAVA-1"])
            self.assertEqual(seen["handshake"][0], discord_join.OP_HANDSHAKE)
            self.assertEqual(json.loads(seen["handshake"][1]), {"v": 1, "client_id": "123456789012345678"})
            sub = json.loads(seen["subscribe"][1])
            self.assertEqual((sub["cmd"], sub["evt"]), ("SUBSCRIBE", "ACTIVITY_JOIN"))


class DiscordSettingsTests(unittest.TestCase):
    def test_launching_keeps_discord_settings(self):
        from brain_tumbler_multiplayer.core import LauncherConfig, write_ini

        with tempfile.TemporaryDirectory() as td:
            ini = Path(td) / "brain-tumbler.ini"
            ini.write_text("[multiplayer]\nname = Old\ndiscord_presence = false\ndiscord_invites = maybe\n"
                           "discord_app_id = 123456789012345678\n", encoding="utf-8")
            for _ in range(2):  # kept across launches, and only once
                text = write_ini(Path(td), LauncherConfig(mode="host", name="Raz")).read_text(encoding="utf-8")
            self.assertEqual(text.count("discord_presence = false\n"), 1)
            self.assertEqual(text.count("discord_app_id = 123456789012345678\n"), 1)
            self.assertNotIn("maybe", text)
            self.assertNotIn("Old", text)
        windows = (ROOT / "platforms/windows/launcher/MultiplayerCore.cs").read_text(encoding="utf-8")
        self.assertIn("+ KeptIniSettings(iniPath)", windows)


class DiscordAppIdConsistencyTests(unittest.TestCase):
    """The game and all three launchers must use the same Discord application."""

    def _extract(self, rel: str, pattern: str) -> str:
        text = (ROOT / rel).read_text(encoding="utf-8")
        m = re.search(pattern, text)
        self.assertIsNotNone(m, f"{rel}: Discord app id constant not found")
        return m.group(1)

    def test_all_copies_match(self):
        ids = {
            "game": self._extract("src/net/discord_presence.h", r'kDefaultDiscordAppId\s*=\s*"(\d*)"'),
            "linux": discord_join.DISCORD_APP_ID,
            "windows": self._extract("platforms/windows/launcher/DiscordJoin.cs", r'AppId\s*=\s*"(\d*)"'),
            "macos": self._extract("platforms/macos/Sources/LauncherCore/DiscordJoin.swift", r'appId\s*=\s*"(\d*)"'),
        }
        self.assertEqual(len(set(ids.values())), 1, ids)
        if ids["game"]:
            self.assertTrue(discord_join.is_valid_app_id(ids["game"]))
            desktop = (ROOT / "brain-tumbler/packaging/io.github.coreydwillis.brain-tumbler.Multiplayer.desktop").read_text(encoding="utf-8")
            self.assertIn(f"x-scheme-handler/discord-{ids['game']};", desktop)


if __name__ == "__main__":
    unittest.main()
