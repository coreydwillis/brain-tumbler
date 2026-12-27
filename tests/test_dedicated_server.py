"""brain-tumbler-server: settings, game config, room codes, console spool and the CLI."""

import io
import json
import os
import re
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "launcher"))

from brain_tumbler_multiplayer import server  # noqa: E402
from brain_tumbler_multiplayer.core import LauncherConfig, write_ini  # noqa: E402
from brain_tumbler_multiplayer.network_helpers import parse_online_invite  # noqa: E402


class SettingsTests(unittest.TestCase):
    def test_ini_cli_and_rules(self):
        with tempfile.TemporaryDirectory() as td:
            ini = Path(td) / "server.ini"
            ini.write_text(
                "[server]\nname = Camp 24/7\npassword = hunter2\ngamemode = freeroam\n"
                "public = no\nport = 27800\ndirectory = psynet.example.com:27790\n"
                "[rules]\nfriendly_fire = true\nround_time_sec = 240\nmode = client\ndedicated_server = 0\nnot_a_rule = 1\n",
                encoding="utf-8",
            )
            st = server.load_settings(ini, {"name": "Override Name", "port": None})
        self.assertEqual(st.name, "Override Name")
        self.assertEqual((st.password, st.gamemode, st.public, st.port), ("hunter2", "freeroam", False, 27800))
        cfg = server.build_config(st, Path("/tmp/console"))
        # The server owns these, whatever [rules] says
        self.assertEqual(cfg.mode, "host")
        self.assertTrue(cfg.dedicated_server and cfg.dedicated_host)
        self.assertEqual(cfg.server_console, str(Path("/tmp/console")))
        self.assertEqual((cfg.relay_host, cfg.relay_port), ("psynet.example.com", 27790))
        self.assertTrue(cfg.friendly_fire)
        self.assertEqual(cfg.round_time_sec, 240)
        self.assertFalse(cfg.public_listing)
        self.assertEqual(cfg.name, "Server")
        self.assertEqual(cfg.server_name, "Override Name")
        unknown = server.apply_rules(LauncherConfig(), {"mode": "client", "not_a_rule": "1", "score_goal": "x"})
        self.assertEqual(sorted(unknown), ["mode", "not_a_rule", "score_goal"])

    def test_hosting_setup(self):
        with tempfile.TemporaryDirectory() as td:
            folder = Path(td)
            ini = folder / "server.ini"
            ini.write_text("[server]\nname = Ini Name\nport = 27800\npassword = ini\nhosting = camp.json\n", encoding="utf-8")
            setup = {"format": "brain-tumbler-hosting", "version": 1, "game_mode": "freeze_tag", "room_name": "Camp",
                     "who_can_join": "friends", "password": " hunter 2 ", "port": 99, "rules": {"gravity_pct": 50}}
            (folder / "camp.json").write_text(json.dumps(setup), encoding="utf-8")
            st = server.load_settings(ini, {"gamemode": "coop", "hosting": None})
            # The setup wins over server.ini, and the command line wins over both. A port nobody can use is left out
            self.assertEqual((st.name, st.password, st.gamemode, st.public, st.port), ("Camp", " hunter 2 ", "coop", False, 27800))
            given = json.loads(server.write_hosting(st, folder / "state").read_text(encoding="utf-8"))
            self.assertNotIn("password", given)
            self.assertEqual((given["game_mode"], given["who_can_join"], given["port"]), ("coop", "friends", 27800))
            self.assertEqual(given["rules"], {"gravity_pct": 50})

            setup["who_can_join"] = "network"
            (folder / "camp.json").write_text(json.dumps(setup), encoding="utf-8")
            st = server.load_settings(None, {"hosting": str(folder / "camp.json")})
            self.assertEqual((st.directory, st.gamemode), ("", "freeze_tag"))
            self.assertEqual(server.build_config(st, folder).relay_host, "")
            setup.update(game_mode="nope", start_level="NOPE", room_name="a" * 49, room_code="abc", who_can_join="all")
            (folder / "camp.json").write_text(json.dumps(setup), encoding="utf-8")
            with redirect_stderr(io.StringIO()) as said:
                st = server.load_settings(ini, {})
            self.assertEqual((st.gamemode, st.start_level, st.name), ("freeroam", "CAMA", "Ini Name"))
            self.assertEqual((st.room_code, st.public, st.directory), ("", True, server.ServerSettings().directory))
            self.assertEqual(said.getvalue().count("left out"), 5)
            for bad in ("nonsense", "[]", '{"format": "other", "version": 1}',
                        '{"format": "brain-tumbler-hosting", "version": 2}',
                        '{"format": "brain-tumbler-hosting", "version": true}'):
                (folder / "camp.json").write_text(bad, encoding="utf-8")
                with self.assertRaises(SystemExit):
                    server.load_settings(ini, {})

    def test_lan_only_and_bad_directory(self):
        st = server.ServerSettings(directory="")
        cfg = server.build_config(st, Path("/tmp/c"))
        self.assertEqual((cfg.relay_host, cfg.room_code), ("", ""))
        with self.assertRaises(SystemExit):
            server.build_config(server.ServerSettings(directory="bad host:1"), Path("/tmp/c"))
        with self.assertRaises(SystemExit):
            server.build_config(server.ServerSettings(name="bad\u202ename"), Path("/tmp/c"))

    def test_room_codes(self):
        for _ in range(50):
            code = server.make_room_code()
            self.assertTrue(any(c.isdigit() for c in code))
            self.assertIsNotNone(parse_online_invite(f"{code}@psynet.example.com:27779"), code)
            self.assertEqual(len(code.split("-")[1]), 8)
        with tempfile.TemporaryDirectory() as td:
            first = server.persistent_room_code(Path(td), "")
            self.assertEqual(server.persistent_room_code(Path(td), ""), first)
            self.assertEqual(server.persistent_room_code(Path(td), "MY-ROOM"), "MY-ROOM")

    def test_headless_choice(self):
        self.assertTrue(server.wants_headless("yes", {}))
        self.assertFalse(server.wants_headless("no", {}))
        if sys.platform.startswith("linux"):
            self.assertTrue(server.wants_headless("auto", {}))
            self.assertFalse(server.wants_headless("auto", {"DISPLAY": ":0"}))

    def test_default_directory_matches_launcher(self):
        text = (ROOT / "launcher/brain_tumbler_multiplayer/starter.py").read_text(encoding="utf-8")
        m = re.search(r'DEFAULT_PSYNET_DIRECTORY = "([^"]+)"', text)
        self.assertEqual(m.group(1), server.DEFAULT_DIRECTORY)


class ConsoleTests(unittest.TestCase):
    def test_spool_files_and_status(self):
        with tempfile.TemporaryDirectory() as td:
            c = server.Console(Path(td) / "console")
            c.prepare()
            (c.folder / "stale.cmd").write_text("/kick everyone\n", encoding="utf-8")
            c.prepare()
            self.assertEqual(list(c.folder.glob("*.cmd")), [])
            if os.name == "posix":  # Windows has no such permission bits
                self.assertEqual(c.folder.stat().st_mode & 0o777, 0o700)
            self.assertTrue(c.send("/mode lava\n"))
            self.assertTrue(c.send("hi\x1b[31m all"))
            self.assertFalse(c.send("   "))
            files = sorted(c.folder.glob("*.cmd"))
            self.assertEqual([f.read_text(encoding="utf-8") for f in files], ["/mode lava\n", "hi[31m all\n"])
            self.assertEqual(list(c.folder.glob("*.tmp")), [])
            self.assertIsNone(c.read_status())
            (c.folder / "status.json").write_text(
                json.dumps({"players": 2, "max_players": 15, "names": ["Lili", "Raz"], "mode": "coop"}), encoding="utf-8"
            )
            self.assertEqual(server.describe_status(c.read_status()), "2/15 players (Lili, Raz), mode coop")
            self.assertEqual(server.describe_status({}), "0/15 players (nobody yet), mode ?")

    def test_ini_carries_server_settings(self):
        with tempfile.TemporaryDirectory() as td:
            cfg = LauncherConfig(dedicated_server=True, server_console="/srv/console\nmode = client")
            text = write_ini(Path(td), cfg).read_text(encoding="utf-8")
        self.assertIn("dedicated_server = 1\n", text)
        self.assertIn("server_console = /srv/consolemode = client\n", text)   # no newline injection
        self.assertEqual(text.count("\nmode ="), 1)


@unittest.skipUnless(sys.platform.startswith("linux"), "brain-tumbler-server is Linux-only")

class SupervisorTests(unittest.TestCase):
    def test_virtual_screen_stops_when_launch_fails(self):
        with tempfile.TemporaryDirectory() as tmp:
            console = server.Console(Path(tmp) / "spool")
            sup = server.Supervisor(server.ServerSettings(), Path(tmp), LauncherConfig(), console, headless=True)
            sup.screen = mock.Mock(display=":99")
            with mock.patch.object(server, "launch_psychonauts", side_effect=FileNotFoundError("no game")):
                with redirect_stdout(io.StringIO()):
                    self.assertEqual(sup.run(), 1)
            sup.screen.stop.assert_called_once()

class CliTests(unittest.TestCase):
    def test_print_config_send_and_status(self):
        with tempfile.TemporaryDirectory() as td:
            with mock.patch.object(server, "STATE_DIR", Path(td)):
                out = io.StringIO()
                with redirect_stdout(out):
                    self.assertEqual(server.main(["--print-config", "--password", "pw", "--name", "Test Camp"]), 0)
                shown = json.loads(out.getvalue())
                self.assertTrue(shown["dedicated_server"])
                self.assertEqual(shown["lobby_password"], "(set)")
                self.assertTrue(re.match(r"^[A-Z]+-[A-Z0-9]{8}$", shown["room_code"]))

                self.assertEqual(server.main(["--send", "/mode tag"]), 1)   # no server running yet
                con = server.Console(Path(td) / "console")
                con.prepare()
                self.assertEqual(server.main(["--send", "/mode tag"]), 1)   # folder left from a stopped run
                self.assertTrue(con.mark_running(os.getpid()))
                with redirect_stdout(io.StringIO()):
                    self.assertEqual(server.main(["--send", "/mode tag"]), 0)
                cmds = list((Path(td) / "console").glob("*.cmd"))
                self.assertEqual([p.read_text(encoding="utf-8") for p in cmds], ["/mode tag\n"])
                out = io.StringIO()
                with redirect_stdout(out):
                    self.assertEqual(server.main(["--status"]), 0)
                self.assertIn("No status yet", out.getvalue())
                # A second server refuses to start while the first is live, and leaves its files alone
                status = con.folder / "status.json"
                status.write_text('{"players": 1}', encoding="utf-8")
                with mock.patch.object(server.sys, "platform", "linux"), \
                        mock.patch.object(server, "resolve_game_dir", side_effect=AssertionError("must not launch")):
                    self.assertEqual(server.main([]), 1)
                self.assertEqual((con.folder / "server.pid").read_text(encoding="utf-8"), f"{os.getpid()}\n")
                self.assertEqual(con.read_status(), {"players": 1})
                self.assertEqual(len(list((Path(td) / "console").glob("*.cmd"))), 1)
                self.assertTrue(con.is_live())
                # Starting up clears an earlier run's lines, but not one sent since this server took the lock
                (con.folder / f"{1:020d}-000001.cmd").write_text("/kick 1\n", encoding="utf-8")
                con.prepare()
                self.assertEqual([p.read_text(encoding="utf-8") for p in con.folder.glob("*.cmd")], ["/mode tag\n"])
                con.mark_stopped()
                if server.fcntl:   # a leftover file naming a running process isn't a running server
                    (con.folder / "server.pid").write_text(f"{os.getpid()}\n", encoding="utf-8")
                    self.assertFalse(con.is_live())
                    (con.folder / "server.pid").unlink()
                self.assertFalse(con.is_live())
                self.assertEqual(server.main(["--status"]), 1)

    def test_room_code_matches_what_the_game_uses(self):
        with tempfile.TemporaryDirectory() as td:
            with self.assertRaises(SystemExit):
                server.persistent_room_code(Path(td), "MY ROOM")
            self.assertEqual(server.persistent_room_code(Path(td), "MY-ROOM_1"), "MY-ROOM_1")

    def test_lan_mode_ignores_relay_rules(self):
        st = server.ServerSettings()
        st.directory = ""
        st.rules = {"relay_host": "evil.example", "relay_port": "1", "room_code": "X", "friendly_fire": "true"}
        cfg = server.build_config(st, Path("/tmp/c"))
        self.assertEqual((cfg.relay_host, cfg.room_code), ("", ""))


if __name__ == "__main__":
    unittest.main()
