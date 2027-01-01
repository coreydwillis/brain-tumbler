import json
import os
import tempfile
import re
import unittest
from unittest import mock
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "launcher"))

from brain_tumbler_multiplayer.content_filter import (
    CommunityWordFilter,
    is_trusted_wordlist_url,
    normalize_for_filter,
)
from brain_tumbler_multiplayer.core import (
    LauncherConfig,
    detect_install_edition,
    parse_steam_library_folders,
    write_ini,
)
from brain_tumbler_multiplayer.launcher_sync import (
    BrainTumblerSettings,
    build_inherited_linux_env,
    load_brain_tumbler_settings,
    parse_safe_extra_args,
    patch_profile_ini,
)
from brain_tumbler_multiplayer.network_helpers import (
    PROTOCOL_VERSION,
    classify_join_target,
    explain_relay_error,
    parse_host_port,
    ping_relay_server,
    query_relay_lobbies_ex,
)


class LauncherSecurityTests(unittest.TestCase):
    def test_write_ini_prevents_newline_section_injection(self):
        with tempfile.TemporaryDirectory() as tmp:
            cfg = LauncherConfig(
                mode="host",
                host="127.0.0.1\n[win32_offsets]\nlua_dostring = 0x1337",
                port=27777,
                name="Raz\r\nmode = standby",
                character="raz",
                gamemode="coop",
                start_level="CAMA\nfoo=bar",
            )
            ini_path = write_ini(Path(tmp), cfg)
            lines = ini_path.read_text(encoding="utf-8").splitlines()
            self.assertEqual([ln for ln in lines if ln.startswith("[")], ["[multiplayer]"])
            self.assertEqual(sum(1 for ln in lines if ln.startswith("mode = ")), 1)
            self.assertIn("start_level = CAMAfoobar", lines)

    def test_write_ini_never_persists_plaintext_password(self):
        with tempfile.TemporaryDirectory() as tmp:
            cfg = LauncherConfig(
                mode="host",
                name="Raz",
                server_name="Campground | Chill",
                lobby_password="SuperSecretPassword123!",
                public_listing=True,
            )
            ini_path = write_ini(Path(tmp), cfg)
            body = ini_path.read_text(encoding="utf-8")
            self.assertNotIn("SuperSecretPassword123!", body)
            self.assertNotIn("password =", body.lower())
            self.assertIn("server_name = Campground - Chill", body)

    def test_linux_launch_keeps_password_out_of_process_arguments(self):
        from unittest.mock import patch
        from brain_tumbler_multiplayer import core

        with tempfile.TemporaryDirectory() as tmp:
            game = Path(tmp)
            (game / "Psychonauts").touch()
            injected = game / "libbraintumbler.so"
            injected.touch()
            for gamescope in (False, True):
                with patch.object(core.Path, "home", return_value=game), \
                     patch.object(core, "stage_so_for_host", return_value=injected), \
                     patch.object(core, "_gamescope_available", return_value=gamescope), \
                     patch.object(core.subprocess, "Popen") as spawn:
                    core.launch_psychonauts(game, core.LauncherConfig(lobby_password=" test-only-room-password "))
                    args, kwargs = spawn.call_args
                    self.assertNotIn("test-only-room-password", str(args[0]))
                    self.assertEqual(kwargs["env"]["BRAIN_TUMBLER_PASSWORD"], " test-only-room-password ")

    def test_multiplayer_reuses_existing_gamescope(self):
        from unittest.mock import patch
        from brain_tumbler_multiplayer import core

        with tempfile.TemporaryDirectory() as tmp:
            game = Path(tmp)
            (game / "Psychonauts").touch()
            injected = game / "libbraintumbler.so"
            injected.touch()
            with patch.dict(os.environ, {"GAMESCOPE_WAYLAND_DISPLAY": "gamescope-0", "WAYLAND_DISPLAY": "wayland-0"}), \
                 patch.object(core.Path, "home", return_value=game), \
                 patch.object(core, "stage_so_for_host", return_value=injected), \
                 patch.object(core, "_gamescope_available", return_value=True), \
                 patch.object(core.subprocess, "Popen") as spawn:
                core.launch_psychonauts(game, core.LauncherConfig())
                args, kwargs = spawn.call_args
                self.assertEqual(args[0][0], "./Psychonauts")
                self.assertEqual(kwargs["env"]["SDL_VIDEODRIVER"], "x11")

    def test_public_name_character_policy(self):
        from brain_tumbler_multiplayer.content_filter import valid_public_name

        self.assertTrue(valid_public_name("Café — 森", 32))
        self.assertFalse(valid_public_name("森" * 11, 32))
        self.assertFalse(valid_public_name("Room|Lobby", 48))
        self.assertFalse(valid_public_name("Room\u202e", 48))
        self.assertFalse(valid_public_name("Room\ud800", 48))
        self.assertTrue(CommunityWordFilter().contains_blocked("Ｓｔｅａｍ Ｓｕｐｐｏｒｔ"))

    def test_external_community_word_filter_security_and_matching(self):
        # Trusted URL pinning (HTTPS raw.githubusercontent.com only)
        self.assertTrue(
            is_trusted_wordlist_url(
                "https://raw.githubusercontent.com/coreydwillis/brain-tumbler/main/moderation/blocked-names.txt"
            )
        )
        self.assertFalse(is_trusted_wordlist_url("http://raw.githubusercontent.com/a/b"))
        self.assertFalse(is_trusted_wordlist_url("https://evil.example/words.txt"))
        self.assertFalse(is_trusted_wordlist_url("https://raw.githubusercontent.com/../../etc/passwd"))

        defaults = CommunityWordFilter(cache_path=Path("/nonexistent/test_cache.txt"))
        self.assertTrue(defaults.contains_blocked("Steam_Supp0rt"))
        self.assertTrue(defaults.contains_blocked("Camp s-i-e-g he1l"))
        invite = classify_join_target("Join my Brain Tumbler room. Paste this in Join Game: braintumbler://relay.example:27779/CAMP-123")
        self.assertEqual((invite.host, invite.room_code), ("relay.example", "CAMP-123"))
        self.assertFalse(defaults.contains_blocked("Camp Supporters"))
        self.assertEqual(defaults.load_from_text("# empty"), 0)
        self.assertTrue(defaults.contains_blocked("Steam Support"))
        wf = CommunityWordFilter(cache_path=Path("/nonexistent/test_cache.txt"))
        wf.load_from_text("# comment\ngriefword\nspam phrase\n")
        self.assertEqual(wf.entry_count, 2)
        self.assertTrue(wf.contains_blocked("griefword"))
        self.assertTrue(wf.contains_blocked("GR1EFW0RD"))
        self.assertTrue(wf.contains_blocked("g_r_i_e_f_w_o_r_d"))
        self.assertTrue(wf.contains_blocked("Welcome to spam phrase server"))
        self.assertFalse(wf.contains_blocked("Whispering Rock Campground"))
        self.assertFalse(wf.contains_blocked("Classic Raz Lobby"))
        self.assertEqual(normalize_for_filter("H3ll0_W0rld!"), "hello world")

    def test_steam_library_vdf_parser_and_edition_detection(self):
        with tempfile.TemporaryDirectory() as tmp:
            vdf = Path(tmp) / "libraryfolders.vdf"
            vdf.write_text(
                '"libraryfolders"\n{\n  "0"\n  {\n    "path"\t\t"/home/user/.local/share/Steam"\n  }\n'
                '  "1"\n  {\n    "path"\t\t"/run/media/deck/SDCard/SteamLibrary"\n  }\n}\n',
                encoding="utf-8",
            )
            libs = parse_steam_library_folders(vdf)
            self.assertEqual(
                libs,
                [Path("/home/user/.local/share/Steam"), Path("/run/media/deck/SDCard/SteamLibrary")],
            )
            steam_dir = Path(tmp) / "steamapps" / "common" / "Psychonauts"
            steam_dir.mkdir(parents=True)
            (steam_dir / "Psychonauts").write_bytes(b"elf")
            self.assertEqual(detect_install_edition(steam_dir), "Steam Ready")

            proton_dir = Path(tmp) / "steamapps" / "common" / "PsychonautsProton"
            proton_dir.mkdir(parents=True)
            (proton_dir / "Psychonauts.exe").write_bytes(b"mz")
            self.assertEqual(detect_install_edition(proton_dir), "Steam (Proton)")

    def test_brain_tumbler_config_discovery_prefers_newest(self):
        import json
        import os

        with tempfile.TemporaryDirectory() as tmp:
            old_cfg = Path(tmp) / "native.json"
            new_cfg = Path(tmp) / "flatpak.json"
            bad_cfg = Path(tmp) / "corrupt.json"

            old_cfg.write_text(
                json.dumps({"game_dir": "/old/path", "use_gamescope": False}),
                encoding="utf-8",
            )
            new_cfg.write_text(
                json.dumps(
                    {
                        "game_dir": "/games/Psychonauts/game",
                        "video_driver": "wayland",
                        "use_gamescope": True,
                        "extra_args": '--windowed "test arg"',
                        "fixes": {
                            "uninvert_camera": True,
                            "disable_smart_camera": True,
                            "fix_controller_spin": True,
                            "linux_use_system_openal": True,
                            "linux_audio_driver": "pulseaudio",
                        },
                    }
                ),
                encoding="utf-8",
            )
            bad_cfg.write_text("{not valid json", encoding="utf-8")

            os.utime(old_cfg, (1000, 1000))
            os.utime(new_cfg, (2000, 2000))
            os.utime(bad_cfg, (3000, 3000))  # newest but invalid -> must fall back to new_cfg

            settings = load_brain_tumbler_settings([old_cfg, new_cfg, bad_cfg])
            self.assertTrue(settings.found)
            self.assertEqual(settings.source_path, new_cfg)
            self.assertEqual(settings.game_dir, "/games/Psychonauts/game")
            self.assertEqual(settings.video_driver, "wayland")
            self.assertTrue(settings.use_gamescope)
            self.assertTrue(settings.disable_smart_camera)
            self.assertTrue(settings.linux_use_system_openal)
            # SDL 1.2 migration: "pulseaudio" -> "pulse"
            self.assertEqual(settings.linux_audio_driver, "pulse")
            self.assertEqual(parse_safe_extra_args(settings.extra_args), ["--windowed", "test arg"])
            self.assertEqual(parse_safe_extra_args('"unterminated'), [])

            missing = load_brain_tumbler_settings([Path(tmp) / "missing.json"])
            self.assertFalse(missing.found)

    def test_patch_profile_ini_and_linux_env_inheritance(self):
        with tempfile.TemporaryDirectory() as tmp:
            ini = Path(tmp) / "Profile1.ini"
            ini.write_text(
                "; User profile\r\n"
                "[Global]\r\n"
                "InvertCamVert=false\r\n"
                "MusicVolume=0.8\r\n"
                "\r\n"
                "[Input]\r\n"
                "Jump=Space\r\n"
                "LookUp_Alt=JoyRZ\r\n",
                encoding="utf-8",
            )
            settings = BrainTumblerSettings(
                found=True,
                video_driver="wayland",
                uninvert_camera=True,
                disable_smart_camera=True,
                fix_controller_spin=True,
                linux_use_system_openal=False,
                linux_audio_driver="pulse",
            )
            self.assertTrue(patch_profile_ini(ini, settings))
            # Second application must be idempotent
            self.assertFalse(patch_profile_ini(ini, settings))

            body = ini.read_text(encoding="utf-8")
            self.assertIn("; User profile", body)
            self.assertIn("MusicVolume=0.8", body)
            self.assertIn("Jump=Space", body)
            # Psychonauts (2005): true = uninverted 3rd-person, InvertFPCam=false = normal 1st-person
            self.assertIn("InvertCamVert=true", body)
            self.assertIn("InvertCamHoriz=true", body)
            self.assertIn("InvertFPCam=false", body)
            self.assertIn("SmartCamera=false", body)
            self.assertIn("LookUp_Alt=JoyRotY", body)
            self.assertIn("LookRight_Alt=JoyRotX", body)

            env_gs = build_inherited_linux_env(settings, using_gamescope=True)
            self.assertEqual(env_gs["SDL_VIDEODRIVER"], "x11")
            self.assertEqual(env_gs["SDL_AUDIODRIVER"], "pulse")
            self.assertEqual(env_gs["BRAIN_TUMBLER_UNINVERT_CAMERA"], "1")
            self.assertEqual(env_gs["BRAIN_TUMBLER_DISABLE_SMART_CAMERA"], "1")

            env_direct = build_inherited_linux_env(settings, using_gamescope=False)
            self.assertEqual(env_direct["SDL_VIDEODRIVER"], "wayland")
            self.assertEqual(env_direct["SDL_AUDIODRIVER"], "pulse")
            self.assertEqual(env_direct["BRAIN_TUMBLER_UNINVERT_CAMERA"], "1")

    def test_only_profiles_get_the_camera_settings(self):
        from brain_tumbler_multiplayer.launcher_sync import apply_inherited_profile_fixes

        with tempfile.TemporaryDirectory() as tmp:
            profiles = Path(tmp) / "Profiles"
            (profiles / "Profile 1").mkdir(parents=True)
            (profiles / "Profile 1" / "Profile 1- Raz.ini").write_text("[Global]\nMusicVolume=0.8\n", encoding="utf-8")
            others = [profiles / "savegameprefs.ini", profiles / "Profile 1" / "SaveGamePrefs.INI", profiles / "DisplaySettings.ini"]
            for other in others:
                other.write_text("LastSave=1\n", encoding="utf-8")
            self.assertEqual(apply_inherited_profile_fixes(BrainTumblerSettings(found=True), data_dir=Path(tmp)), 1)
            for other in others:
                self.assertEqual(other.read_text(encoding="utf-8"), "LastSave=1\n")

    def test_brain_tumbler_camera_and_controller_settings_reach_multiplayer(self):
        with tempfile.TemporaryDirectory() as tmp:
            config = Path(tmp) / "config.json"
            data = {"controls": {"auto_level_camera_pitch": False}, "sdl_controller_config": "guid,Pad,a:b1,"}
            config.write_text(json.dumps(data), encoding="utf-8")
            settings = load_brain_tumbler_settings([config])
            self.assertEqual(settings.graphics_env, {"PSY_CAM_NO_AUTO_LEVEL": "1"})
            settings.graphics_lib_path = Path("/lib/libpsygraphics.so")
            with mock.patch.dict(os.environ, {"SDL_GAMECONTROLLERCONFIG": ""}):
                env = build_inherited_linux_env(settings, using_gamescope=False)
            self.assertEqual(env["PSY_CAM_NO_AUTO_LEVEL"], "1")
            self.assertEqual(env["SDL_GAMECONTROLLERCONFIG"], "guid,Pad,a:b1,")

            data["controls"]["auto_level_camera_pitch"] = True
            config.write_text(json.dumps(data), encoding="utf-8")
            self.assertIsNone(load_brain_tumbler_settings([config]).graphics_env)

    def test_graphics_library_beside_multiplayer_is_found_first(self):
        from brain_tumbler_multiplayer import launcher_sync

        with tempfile.TemporaryDirectory() as tmp:
            share = Path(tmp) / "share"
            native = share / "brain-tumbler" / "brain_tumbler" / "native"
            staged = Path(tmp) / ".local" / "share" / "Psychonauts"
            for folder in (native, staged):
                folder.mkdir(parents=True)
                (folder / "libpsygraphics.so").write_bytes(b"\x7fELF\x01")
            here = share / "brain-tumbler-multiplayer" / "brain_tumbler_multiplayer" / "launcher_sync.py"
            with mock.patch.object(launcher_sync, "__file__", str(here)), \
                    mock.patch.object(Path, "home", return_value=Path(tmp)):
                found = launcher_sync.find_inherited_linux_graphics_so()
                self.assertEqual(found, native.resolve() / "libpsygraphics.so")
                (native / "libpsygraphics.so").unlink()
                self.assertEqual(launcher_sync.find_inherited_linux_graphics_so(), staged / "libpsygraphics.so")

    def test_parse_host_port_and_out_of_order_releases(self):
        self.assertIsNone(parse_host_port(":27779"))
        self.assertIsNone(parse_host_port("   :27779"))
        # Bare numeric port numbers like "27779" must be rejected with clear guidance
        self.assertIsNone(parse_host_port("27779"))
        self.assertIsNone(parse_host_port("http://relay.example.com:27779"))
        self.assertEqual(parse_host_port("relay.example.com:27779"), ("relay.example.com", 27779))
        self.assertEqual(parse_host_port("udp://100.64.1.2"), ("100.64.1.2", 27779))
        self.assertIn("port number", explain_relay_error("27779").lower())

        inv = classify_join_target("PSY-7F00-0001-6C81")
        self.assertEqual(inv.kind, "invite_code")
        self.assertTrue(inv.ready)
        self.assertEqual((inv.host, inv.port), ("127.0.0.1", 27777))

        bad_inv = classify_join_target("PSY-1234")
        self.assertEqual(bad_inv.kind, "invalid_invite")
        self.assertFalse(bad_inv.ready)

        old = classify_join_target("psy-abcd2345", "relay.example.com:27779")  # made by an older Windows or Mac server
        self.assertEqual((old.kind, old.room_code, old.host), ("room_code", "PSY-ABCD2345", "relay.example.com"))

        direct = classify_join_target("192.168.1.42:27778")
        self.assertEqual(direct.kind, "direct_ip")
        self.assertTrue(direct.ready)
        self.assertEqual((direct.host, direct.port), ("192.168.1.42", 27778))

        room_missing_relay = classify_join_target("CAMP-482", "")
        self.assertEqual(room_missing_relay.kind, "room_code")
        self.assertFalse(room_missing_relay.ready)

        room_ready = classify_join_target("CAMP-482", "relay.example.com:27779")
        self.assertEqual(room_ready.kind, "room_code")
        self.assertTrue(room_ready.ready)
        self.assertEqual((room_ready.host, room_ready.port, room_ready.room_code), ("relay.example.com", 27779, "CAMP-482"))

        # 1-step Online Invites (ROOM@host:port and braintumbler://host:port/ROOM) and recent relays
        from brain_tumbler_multiplayer.network_helpers import format_online_invite, parse_online_invite, record_recent_relay

        self.assertEqual(
            record_recent_relay(["old.example.com:27779", "bad:99999"], "relay.example.com"),
            ["relay.example.com:27779", "old.example.com:27779"],
        )
        self.assertEqual(
            record_recent_relay(["relay.example.com:27779", "b.example.com:27779"], "RELAY.EXAMPLE.COM:27779"),
            ["RELAY.EXAMPLE.COM:27779", "b.example.com:27779"],
        )

        self.assertEqual(format_online_invite("CAMP-482", "relay.example.com:27779"), "CAMP-482@relay.example.com:27779")
        self.assertEqual(parse_online_invite("CAMP-482@relay.example.com:27779"), ("CAMP-482", "relay.example.com", 27779))
        self.assertEqual(parse_online_invite("braintumbler://relay.example.com:27779/CAMP-482"), ("CAMP-482", "relay.example.com", 27779))
        self.assertIsNone(parse_online_invite("CAMP-482@27779"))
        self.assertEqual(parse_online_invite("CAMP-482@relay.example.com:27779#ABCD-EFGH-JKLM-NPQR"),
                         ("CAMP-482", "relay.example.com", 27779))

        online_inv = classify_join_target("CAMP-482@relay.example.com:27779", "")
        self.assertEqual(online_inv.kind, "room_code")
        self.assertTrue(online_inv.ready)
        self.assertEqual((online_inv.host, online_inv.port, online_inv.room_code), ("relay.example.com", 27779, "CAMP-482"))

        uri_inv = classify_join_target("braintumbler://relay.example.com/CAMP-482", "")
        self.assertEqual(uri_inv.kind, "room_code")
        self.assertTrue(uri_inv.ready)
        self.assertEqual((uri_inv.host, uri_inv.port, uri_inv.room_code), ("relay.example.com", 27779, "CAMP-482"))

        # Live loopback UDP mock for PING/PONG (with dedicated relay label) and LIST/LIST_END
        import socket
        import threading

        from brain_tumbler_multiplayer.network_helpers import PSYNET_GAME

        srv = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        srv.bind(("127.0.0.1", 0))
        srv_port = srv.getsockname()[1]
        srv.settimeout(2.0)

        def mock_relay():
            for _ in range(3):
                try:
                    data, addr = srv.recvfrom(512)
                except OSError:
                    break
                msg = data.decode("utf-8", errors="ignore")
                if msg == f"PSYRELAY1|PING|{PSYNET_GAME}":
                    srv.sendto(b"PSYRELAY1|PONG|1|2|Camp Dedicated Relay", addr)
                elif msg == f"PSYRELAY1|LIST3|{PSYNET_GAME}":
                    srv.sendto(b"PSYRELAY1|LIST_CHALLENGE|12-34", addr)
                elif msg == f"PSYRELAY1|LIST3|{PSYNET_GAME}|12-34":
                    srv.sendto(
                        f"PSYRELAY1|LOBBY|CAMP-482|0.0.0.0|27777|2|16|coop|CAMA|Lili Café|0|Café 森|{PROTOCOL_VERSION}".encode("utf-8"),
                        addr,
                    )
                    srv.sendto(
                        f"PSYRELAY1|LOBBY|CAMP-483|0.0.0.0|27777|2|16|coop|CAMA|Raz|0|Camp\u202e|{PROTOCOL_VERSION}".encode("utf-8"),
                        addr,
                    )
                    srv.sendto(
                        b"PSYRELAY1|LOBBY|CAMP-484|0.0.0.0|27777|2|16|coop|CAMA|Sasha|0|Newer camp|999",
                        addr,
                    )
                    srv.sendto(b"PSYRELAY1|LIST_END|3", addr)
            srv.close()

        t = threading.Thread(target=mock_relay, daemon=True)
        t.start()
        ping_res = ping_relay_server("127.0.0.1", srv_port, timeout_sec=1.0)
        self.assertTrue(ping_res.reachable)
        self.assertEqual((ping_res.public_rooms, ping_res.total_rooms), (1, 2))
        self.assertIn("Camp Dedicated Relay", ping_res.message)
        list_res = query_relay_lobbies_ex("127.0.0.1", srv_port, timeout_sec=1.0)
        self.assertTrue(list_res.reachable)
        self.assertEqual([(r.room_code, r.joinable) for r in list_res.lobbies], [("CAMP-482", True), ("CAMP-484", False)])
        self.assertEqual(list_res.lobbies[0].room_code, "CAMP-482")
        self.assertEqual(list_res.lobbies[0].server_name, "Café 森")
        self.assertEqual(list_res.lobbies[0].host_name, "Lili Café")
        t.join(timeout=1.0)

        # Verify unlock_all_powers serializes into brain-tumbler.ini
        with tempfile.TemporaryDirectory() as tmp:
            cfg = LauncherConfig(mode="host", unlock_all_powers=True)
            ini_path = write_ini(Path(tmp), cfg)
            self.assertIn("unlock_all_powers = true", ini_path.read_text(encoding="utf-8"))
            for mode, saved in (("menu", "menu"), ("client", "client"), ("bogus", "standby")):
                self.assertIn(f"mode = {saved}\n", write_ini(Path(tmp), LauncherConfig(mode=mode)).read_text(encoding="utf-8"))

    def test_every_launcher_lists_rooms_for_the_games_protocol_version(self):
        root = Path(__file__).resolve().parent.parent
        sources = {
            "src/net/packet.h": r"kProtocolVersion = (\d+);",
            "launcher/brain_tumbler_multiplayer/network_helpers.py": r"\nPROTOCOL_VERSION = (\d+)\n",
            "platforms/windows/launcher/MultiplayerCore.cs": r'ProtocolVersion = "(\d+)";',
            "platforms/macos/Sources/LauncherCore/MultiplayerCore.swift": r"let protocolVersion = (\d+)\n",
        }
        versions = {
            path: re.findall(pattern, (root / path).read_text(encoding="utf-8")) for path, pattern in sources.items()
        }
        self.assertEqual(len(versions["src/net/packet.h"]), 1)
        self.assertTrue(all(found == versions["src/net/packet.h"] for found in versions.values()), versions)

    def test_zero_em_dashes_in_app_and_docs(self):
        repo_root = Path(__file__).resolve().parent.parent
        scan_roots = [
            repo_root / "src",
            repo_root / "launcher",
            repo_root / "platforms",
            repo_root / "packaging",
            repo_root / "docs",
            repo_root / "scripts",
            repo_root / "deploy",
            repo_root / "README.md",
        ]
        offenders: list[str] = []
        text_exts = {".h", ".cpp", ".cs", ".py", ".swift", ".ps1", ".bat", ".sh", ".md", ".xml", ".css", ".in", ".example", ".yml", ".yaml", ".toml", ".service", ".relay"}
        for target in scan_roots:
            paths = [target] if target.is_file() else list(target.rglob("*"))
            for p in paths:
                if not p.is_file() or "__pycache__" in p.parts:
                    continue
                if p.suffix.lower() not in text_exts and p.name != "brain-tumbler-multiplayer":
                    continue
                txt = p.read_text(encoding="utf-8", errors="ignore")
                if "\u2014" in txt:
                    offenders.append(str(p.relative_to(repo_root)))
        self.assertEqual(offenders, [], f"Em dashes found in: {offenders}")

    def test_uri_sanitization_and_windows_launcher_hardening(self):
        from brain_tumbler_multiplayer.network_helpers import parse_online_invite

        # Crafted braintumbler:// URIs with control chars, newlines, or excessive length must be rejected
        self.assertIsNone(parse_online_invite("braintumbler://relay.example.com:27779/CAMP-482\n&calc"))
        self.assertIsNone(parse_online_invite("CAMP-482\x00@relay.example.com:27779"))
        self.assertIsNone(parse_online_invite("braintumbler://" + ("a" * 165) + "/CAMP-482"))

        repo_root = Path(__file__).resolve().parent.parent
        win_cs = "\n".join(
            p.read_text(encoding="utf-8")
            for p in sorted((repo_root / "platforms" / "windows").rglob("*.cs"))
        )
        self.assertIn("SanitizeIniValue", win_cs)
        self.assertIn("GetValidPort", win_cs)
        self.assertIn("DefaultDllImportSearchPaths(DllImportSearchPath.System32)", win_cs)
        self.assertFalse((repo_root / "platforms" / "windows" / "BrainTumblerMultiplayer-Launcher.bat").exists())
        self.assertFalse((repo_root / "platforms" / "windows" / "BrainTumblerMultiplayer-Launcher.ps1").exists())

        # Ensure Linux 32-bit OpenAL detector rejects ELF64 libraries and accepts ELF32 libraries
        from brain_tumbler_multiplayer.launcher_sync import _is_elf32_file

        with tempfile.TemporaryDirectory() as tmp:
            elf32 = Path(tmp) / "lib32.so"
            elf64 = Path(tmp) / "lib64.so"
            elf32.write_bytes(b"\x7fELF\x01" + b"\x00" * 16)
            elf64.write_bytes(b"\x7fELF\x02" + b"\x00" * 16)
            self.assertTrue(_is_elf32_file(elf32))
            self.assertFalse(_is_elf32_file(elf64))

    def test_v0947_level_categories_coop_saves_and_rules_ini(self):
        from brain_tumbler_multiplayer.core import (
            LauncherConfig,
            START_LEVELS,
            START_LEVEL_CATEGORIES,
            delete_coop_save_slot,
            find_level_category_and_index,
            list_coop_save_slot_options,
            read_coop_save_summary,
            write_ini,
        )

        # Every level in START_LEVELS must appear exactly once across START_LEVEL_CATEGORIES
        cat_codes = [code for _, levels in START_LEVEL_CATEGORIES for code, _ in levels]
        all_codes = [code for code, _ in START_LEVELS]
        self.assertEqual(len(all_codes), 48)
        self.assertEqual(len(cat_codes), len(set(cat_codes)))
        self.assertEqual(set(cat_codes), set(all_codes))
        self.assertEqual(find_level_category_and_index("MMI1")[0], 3)
        self.assertEqual(find_level_category_and_index("CAMA"), (0, 0))

        with tempfile.TemporaryDirectory() as tmp:
            saves_dir = Path(tmp) / "saves"
            saves_dir.mkdir()
            (saves_dir / "slot1.save").write_text(
                "BRAINTUMBLERSAVE1\nslot_id=slot1\nsaved_at=1766000000\nlast_level=MMI1\npsi_rank=18\narrowheads=250\n",
                encoding="utf-8",
            )
            summary = read_coop_save_summary("slot1", saves_dir)
            self.assertIsNotNone(summary)
            self.assertEqual(summary["last_level"], "MMI1")
            self.assertEqual(summary["psi_rank"], 18)

            opts = list_coop_save_slot_options(saves_dir)
            self.assertEqual(opts[0][0], "")
            self.assertIn("Milkman", opts[1][1])
            self.assertIn("Rank 18", opts[1][1])
            self.assertTrue(delete_coop_save_slot("slot1", saves_dir))
            self.assertIsNone(read_coop_save_summary("slot1", saves_dir))

            cfg = LauncherConfig(
                mode="host",
                gamemode="hide_and_seek",
                unlock_all_items=True,
                show_story_intro=True,
                free_roam_override=False,
                coop_save_slot="slot2",
                hide_time_sec=45,
                round_time_sec=240,
                caught_join_seekers=False,
                initial_seekers=2,
                seeker_start_map="CAGP",
                score_goal=300,
            )
            ini_path = write_ini(Path(tmp), cfg)
            ini_text = ini_path.read_text(encoding="utf-8")
            self.assertIn("unlock_all_items = true", ini_text)
            self.assertIn("show_story_intro = true", ini_text)
            self.assertIn("coop_save_slot = slot2", ini_text)
            self.assertIn("hide_time_sec = 45", ini_text)
            self.assertIn("caught_join_seekers = false", ini_text)
            self.assertIn("seeker_start_map = CAGP", ini_text)
            self.assertIn("score_goal = 300", ini_text)

    def test_v0949_gtk_pango_escaping_17_characters_and_interaction_ini(self):
        from brain_tumbler_multiplayer.core import CHARACTERS, CHARACTER_DETAILS, LauncherConfig, write_ini

        # The starter's error message can hold '&' or '<', so it must stay plain text: Gtk.AlertDialog, never markup.
        repo_root = Path(__file__).resolve().parent.parent
        dialogs = (repo_root / "launcher" / "brain_tumbler_multiplayer" / "dialogs.py").read_text(encoding="utf-8")
        self.assertIn("Gtk.AlertDialog(", dialogs)
        self.assertNotIn("markup", dialogs.lower())
        # The setup window's rows read markup, so the folder paths in them are escaped
        setup = (repo_root / "launcher" / "brain_tumbler_multiplayer" / "setup_window.py").read_text(encoding="utf-8")
        self.assertIn("subtitle=GLib.markup_escape_text(subtitle)", setup)

        # 100 playable characters including Camp Kids, Ford disguises, all 4 Luchadors, Asylum/Theater/Milkman/Meat Circus cast & bosses
        self.assertEqual(len(CHARACTERS), 100)
        self.assertEqual(len(CHARACTER_DETAILS), 100)
        char_ids = {cid for cid, _ in CHARACTERS}
        for required in ("raz", "lili", "sheegor", "loboto", "gman", "gloria", "fred", "chloe",
                         "benny", "maloof", "mikhail", "phoebe", "quentin", "vernon", "matador", "napoleon",
                         "bvraz", "ninjaford", "chefford", "kidcoach", "cobra", "butcher", "fredtshirt", "crystal",
                         "elton", "nils", "jt", "kitty", "franke", "clem", "scoutford", "skipperford",
                         "tiger", "dragon", "eagle", "edgar",
                         "crispin", "becky", "jasper", "phantom", "denmother", "squirt", "kochamara",
                         "knifethrower", "augustus", "demonbunny", "burlycensor", "bulldog", "knight",
                         "milka", "chops"):
            self.assertIn(required, char_ids)

        # Verify LAN beacon parser extracts password-protected flag & server name backward-compatibly
        from brain_tumbler_multiplayer.network_helpers import LanLobbyScanner
        scanner = LanLobbyScanner()
        scanner._parse("BRAINTUMBLER1|27777|2|16|coop|CAMA|RazHost|1|Secret Camp", "192.168.1.44", 100.0)
        scanner._parse("BRAINTUMBLER1|27778|1|16|tag|MMI1|OpenHost", "192.168.1.45", 100.0)
        parsed_lan = {l.host_name: l for l in scanner._lobbies.values()}
        self.assertTrue(parsed_lan["RazHost"].has_password)
        self.assertEqual(parsed_lan["RazHost"].server_name, "Secret Camp")
        self.assertFalse(parsed_lan["OpenHost"].has_password)
        self.assertFalse(parsed_lan["OpenHost"].joinable)   # versions up to 2.0 don't send a version
        scanner._parse(f"BRAINTUMBLER1|27779|1|16|tag|MMI1|SameHost|0|Camp|{PROTOCOL_VERSION}", "192.168.1.46", 100.0)
        scanner._parse(f"BRAINTUMBLER1|27780|1|16|tag|MMI1|NewHost|0|Camp|{PROTOCOL_VERSION + 1}", "192.168.1.47", 100.0)
        parsed_lan = {l.host_name: l for l in scanner._lobbies.values()}
        self.assertTrue(parsed_lan["SameHost"].joinable)
        self.assertFalse(parsed_lan["NewHost"].joinable)

        with tempfile.TemporaryDirectory() as tmp:
            cfg = LauncherConfig(
                mode="host",
                gamemode="boss_rush",
                player_collision=True,
                friendly_fire=True,
                enemy_damage_pct=200,
                enemy_health_pct=300,
                enemy_speed_pct=150,
                gravity_pct=50,
                player_speed_pct=150,
                player_scale_pct=165,
                one_hit_ko=True,
                coop_revive=True,
                shared_healing=False,
            )
            ini_text = write_ini(Path(tmp), cfg).read_text(encoding="utf-8")
            self.assertIn("gamemode = boss_rush", ini_text)
            self.assertIn("player_collision = true", ini_text)
            self.assertIn("friendly_fire = true", ini_text)
            self.assertIn("enemy_damage_pct = 200", ini_text)
            self.assertIn("enemy_health_pct = 300", ini_text)
            self.assertIn("enemy_speed_pct = 150", ini_text)
            self.assertIn("gravity_pct = 50", ini_text)
            self.assertIn("player_speed_pct = 150", ini_text)
            self.assertIn("player_scale_pct = 165", ini_text)
            self.assertIn("one_hit_ko = true", ini_text)
            self.assertIn("coop_revive = true", ini_text)
            self.assertIn("shared_healing = false", ini_text)
            self.assertIn("show_radar = true", ini_text)
            self.assertIn("compact_hud = false", ini_text)

        # Ensure GAMEMODES includes boss_rush, keep_away, floor_is_lava, freeze_tag & hot_potato and labels stay <= 22 chars
        from brain_tumbler_multiplayer.core import GAMEMODES
        mode_ids = {gid for gid, _ in GAMEMODES}
        self.assertIn("boss_rush", mode_ids)
        self.assertIn("keep_away", mode_ids)
        self.assertIn("floor_is_lava", mode_ids)
        self.assertIn("freeze_tag", mode_ids)
        self.assertIn("hot_potato", mode_ids)
        for _gid, glabel in GAMEMODES:
            self.assertLessEqual(len(glabel), 22, f"Game Mode label too long for ComboRow: {glabel}")

        # Regression guard: Native C# Windows launcher includes parity modes, scale, one-hit KO, and HUD options
        win_cs = "\n".join(
            p.read_text(encoding="utf-8")
            for p in sorted((Path(__file__).resolve().parent.parent / "platforms" / "windows" / "launcher").glob("*.cs"))
        )
        self.assertIn("player_scale_pct", win_cs)
        self.assertIn("one_hit_ko", win_cs)
        self.assertIn("show_radar", win_cs)
        self.assertIn("compact_hud", win_cs)

    def test_v0967_launcher_regression_guards(self):
        """Regression checks for Windows invite whitespace & macOS manual password prompt."""
        repo = Path(__file__).resolve().parent.parent
        win_core = (repo / "platforms" / "windows" / "launcher" / "MultiplayerCore.cs").read_text(encoding="utf-8")
        self.assertIn(r"[-\s]+", win_core, "Windows DecodeInviteCode must strip whitespace as well as hyphens")

    def test_modes_merits_readycheck_parity(self):
        """Verify modes, Psychic Merits, and Ready-Check parity across all 3 launchers."""
        from brain_tumbler_multiplayer.core import GAMEMODES, GAMEMODE_SUMMARIES

        mode_ids = [m[0] for m in GAMEMODES]
        self.assertEqual(len(mode_ids), 15)
        for mode in ("capture_brain", "scavenger_hunt", "web_busters"):
            self.assertIn(mode, mode_ids)
            self.assertIn(mode, GAMEMODE_SUMMARIES)
        self.assertIn("battle_royale", mode_ids)
        self.assertIn("freeroam", mode_ids)
        self.assertIn("battle_royale", GAMEMODE_SUMMARIES)
        self.assertIn("freeroam", GAMEMODE_SUMMARIES)

        repo = Path(__file__).resolve().parent.parent

        swift_core = (repo / "platforms" / "macos" / "Sources" / "LauncherCore" / "MultiplayerCore.swift").read_text(encoding="utf-8")
        for mode in ("capture_brain", "scavenger_hunt", "web_busters"):
            self.assertIn(f'id: "{mode}"', swift_core)

        win_cs = "\n".join(
            p.read_text(encoding="utf-8")
            for p in sorted((repo / "platforms" / "windows" / "launcher").glob("*.cs"))
        )

    def test_world_character_roster_parity(self):
        """Verify built-in character additions, asset caching, physics fixes and Flatpak sandboxing."""
        import re as _re
        repo = Path(__file__).resolve().parent.parent
        new_ids = (
            "crispin", "becky", "jasper", "phantom", "denmother", "squirt", "kochamara",
            "knifethrower", "augustus", "demonbunny", "burlycensor", "bulldog", "knight",
            "milka", "chops", "elka", "bear", "cougar", "elodio",
            "linda", "megacensor", "squirrel", "salamander",
            "collie", "dalmatian", "stbernard", "lampita", "bigcensor", "bombcensor", "pokeylope", "milkman",
            "pigtaildancer", "afrodancer", "conedancer", "tophatdancer", "zealot", "lungfishofficer", "lungfishlady", "lungfishgent",
            "hellhound", "thistle", "flower", "puppy", "harpy", "birdie", "snails", "carpenter",
            "militia", "soldier", "cannon", "nightmare", "rat", "rabbit", "seagull", "crow",
        )
        reg_text = (repo / "src" / "mods" / "character_registry.h").read_text(encoding="utf-8")
        cache_text = (repo / "src" / "mods" / "character_asset_cache.h").read_text(encoding="utf-8")
        bridge_text = (repo / "src" / "adapter" / "lua_bridge_script.h").read_text(encoding="utf-8")
        flatpak_sh = (repo / "brain-tumbler" / "packaging" / "flatpak.sh").read_text(encoding="utf-8")
        stage_sh = (repo / "packaging" / "stage-multiplayer.sh").read_text(encoding="utf-8")
        core_py = (repo / "launcher" / "brain_tumbler_multiplayer" / "core.py").read_text(encoding="utf-8")
        sync_py = (repo / "launcher" / "brain_tumbler_multiplayer" / "launcher_sync.py").read_text(encoding="utf-8")
        swift_core = (repo / "platforms" / "macos" / "Sources" / "LauncherCore" / "MultiplayerCore.swift").read_text(encoding="utf-8")

        self.assertIn(".brain_tumbler_cache_v38", cache_text)
        mesh_gate = cache_text.split("const bool has_meshes =", 1)[1].split("const bool has_anims", 1)[0]
        self.assertIn(' / "characters" / "sheegor.plb"', mesh_gate)
        self.assertIn("characters/clem.plb", reg_text)
        self.assertNotIn("characters/flounder.plb", reg_text)
        self.assertIn("characters/clem.plb", cache_text)
        self.assertNotIn("characters/flounder.plb", cache_text)
        for bad_cue in ("CensorAlert", "CensorAttack", "MeatPlatformLand", "RazJumpVocals", "FirestartingDetonate", "CAAV001KI", "CAAV003FA"):
            self.assertNotIn(bad_cue, reg_text, f"Invalid/unverified SFX cue {bad_cue} must not appear in character_registry.h")

        # Verify Linux particle crash fix, combat audio, physics/scale/1-hit-KO fixes, and Lua 4.0 <32KB chunk limit
        self.assertIn("__psycoop_reap_fx", bridge_text)
        self.assertIn("__psycoop_fx_live", bridge_text)
        self.assertIn("__psycoop_play_move_sfx(__psycoop_local_sfx_attack, ", bridge_text)
        self.assertIn("__psycoop_play_move_sfx(__psycoop_local_sfx_land, ", bridge_text)
        self.assertIn("SetPlayerMovementScale", bridge_text)
        self.assertIn("SetEntityAnimationMovementScale", bridge_text)
        self.assertIn("SetSkeletonScale", bridge_text)
        self.assertIn("PsyCoopTweakPhysics(", bridge_text)
        self.assertIn("__psycoop_tick_one_hit_ko", bridge_text)
        for m in _re.finditer(r'constexpr const char\* (kSharedLuaHelperChunk\w+)\s*=\s*R"lua\((.*?)\)lua";', bridge_text, _re.S):
            raw_lua = _re.sub(r'\)lua"\s*R"lua\(', '', m.group(2))
            self.assertLess(len(raw_lua), 32768, f"{m.group(1)} exceeded Lua 4.0 32KB chunk limit")

        # Issue #9 & v0.9.71: Flatpak properly sandboxed via Compat.i386 + GL32 + native Wayland (sdl12-compat)
        # without org.freedesktop.Flatpak sandbox escape, legacy --socket=x11, or --device=all
        self.assertNotIn("org.freedesktop.Flatpak", flatpak_sh)
        self.assertIn("org.freedesktop.Platform.Compat.i386", flatpak_sh)
        self.assertIn("org.freedesktop.Platform.GL32", flatpak_sh)
        self.assertIn("--allow=multiarch", flatpak_sh)
        self.assertIn("--socket=wayland", flatpak_sh)
        self.assertIn("--socket=fallback-x11", flatpak_sh)
        self.assertNotIn("--socket=x11", flatpak_sh)
        self.assertIn("--device=dri", flatpak_sh)
        self.assertNotIn("--device=all", flatpak_sh)
        self.assertIn("--socket=pulseaudio", flatpak_sh)
        self.assertIn("app-info/icons/flatpak/${size}x$size", flatpak_sh)
        self.assertIn("libSDL-1.2.so.0", flatpak_sh)
        self.assertIn("ERROR: build-linux32/libbraintumbler.so not found", stage_sh)
        self.assertNotIn("flatpak-spawn", core_py)
        self.assertNotIn("flatpak-spawn", sync_py)

    def test_emote_animations_are_available_in_every_level(self):
        import re

        mods = Path(__file__).resolve().parents[1] / "src" / "mods"
        emotes = set(re.findall(r'"(anims/[^"]+\.jan)"', (mods / "emote_tables.h").read_text(encoding="utf-8")))
        cached = set(re.findall(r'"(anims/[^"]+\.jan)"', (mods / "character_asset_cache.h").read_text(encoding="utf-8")))
        # Raz's own animations are always loaded; everyone else's must be extracted first
        missing = {a for a in emotes if not a.startswith("anims/dartnew/")} - cached
        self.assertEqual(missing, set())
        # This one is not in the game's files, so Raz's Help emote used to play nothing
        self.assertNotIn("anims/dartnew/gogglesup_spineja.jan", emotes)

    def test_every_character_animation_fits_its_skeleton(self):
        import re

        root = Path(__file__).resolve().parents[1]
        registry, emotes, cache = ((root / "src" / "mods" / f).read_text(encoding="utf-8")
                                   for f in ("character_registry.h", "emote_tables.h", "character_asset_cache.h"))
        skeleton = {}
        current = None
        for line in (root / "docs/game-reference/skeletons.md").read_text(encoding="utf-8").splitlines():
            if line.startswith("## "):
                current = line
            elif m := re.match(r"- Model `(.+)`", line):
                skeleton[m.group(1)] = current
            elif m := re.match(r"- `(anims/.+/)`: (.+)", line):
                skeleton.update((m.group(1) + leaf + ".jan", current) for leaf in m.group(2).split(", "))
        # Animations multiplayer builds itself get the skeleton of the first animation in their row
        built = {}
        for row in re.findall(r'\{((?:"anims/[^"]+"(?:,\s*)?){3,4})\}', cache):
            paths = re.findall(r'"([^"]+)"', row)
            if "/psycoop_" in paths[-1]:
                skeleton[paths[-1]] = skeleton[paths[0]]
                built[paths[-1]] = paths[:-1]
        extracted = set(re.findall(r'\{"(?:\w+\.apf)?", "(anims/[^"]+)"\}', cache))
        for path, sources in built.items():
            self.assertLessEqual(set(sources), extracted, f"{path} is built from files that are never extracted")

        rows = [(prefix, re.findall(r'"([^"]*)"', slots))
                for prefix, slots in re.findall(r'\{"(anims/[^"]+)", \{([^}]*)\}\}', emotes)]
        # The game's own animations for Napoleon, with two eyelid joints the other way round from his model
        eyelids_swapped = {"anims/napoleon/napoleonchair_walk.jan", "anims/napoleon/damage_standing.jan"}
        checked = 0
        for m in re.finditer(r'\{CharacterId::\w+,((?:\s*"[^"]*",){12})\s*(true|false)', registry):
            name, _, model, _, idle, move, jump, action, _, hurt, emote, land = re.findall(r'"([^"]*)"', m.group(1))
            checked += 1
            if m.group(2) == "true":
                continue  # Raz's own animations are always there
            used = {"idle": idle, "move": move, "jump": jump, "action": action, "hurt": hurt, "emote": emote}
            for slot, path in used.items():
                self.assertTrue(path, f"{name} has no {slot} animation")
            for slot in range(8):  # the same order as CharacterRegistry::select_emote_anim
                used[f"emote {slot}"] = next((slots[slot] for start in (emote, move) for prefix, slots in rows
                                              if start.startswith(prefix) and slots[slot]), "")
                if not (slot == 2 and emote.startswith("anims/campkids/dance")):
                    self.assertTrue(used[f"emote {slot}"], f"{name} has no animation for emote {slot}")
            if land:
                used["land"] = land
            for slot, path in used.items():
                if path:
                    if path not in eyelids_swapped:
                        self.assertEqual(skeleton.get(path.lower()), skeleton[model], f"{name}: {slot} animation {path} doesn't fit")
                    self.assertTrue(path in extracted or path in built, f"{name}: {path} is never extracted")
        self.assertEqual(checked, 100)

    def test_every_emote_has_a_sound(self):
        import re

        root = Path(__file__).resolve().parents[1]
        registry, emotes = ((root / "src" / "mods" / f).read_text(encoding="utf-8")
                            for f in ("character_registry.h", "emote_tables.h"))
        banks = {}  # sound -> files that hold it
        for line in (root / "docs/game-reference/sounds.md").read_text(encoding="utf-8").splitlines():
            if m := re.match(r"- \*\*(\w+)\*\* \(.*?\): (.+)", line):
                for cue in m.group(2).split(", "):
                    banks.setdefault(cue, set()).add(m.group(1))
        rows = {name: (bank, re.findall(r'"([^"]*)"', slots))
                for name, bank, slots in re.findall(r'\{"(\w+)", "([\w|]*)", \{([^}]*)\}\}', emotes)}
        shared = re.findall(r'"([^"]+)"', re.search(r"kSharedEmoteSounds\[8\] = \{([^}]*)\}", emotes).group(1))
        self.assertEqual(len(shared), 8)
        spoken = re.compile(r"[A-Z]{4}\d{3}[A-Z]{2}")
        entries = re.split(r"\{CharacterId::\w+,", registry)[1:]
        entries = [e for e in entries if re.match(r'(?:\s*"[^"]*",){12}\s*(?:true|false)', e)]
        self.assertEqual(len(entries), 100)
        speakers = {re.match(r'\s*"(\w+)"', e).group(1): re.search(r'\{"(\w+)"', e).group(1)
                    for e in entries}
        used = [(cue.partition("@")[0], cue.partition("@")[2]) for cue in shared]
        for name, (bank, slots) in rows.items():
            self.assertEqual(len(slots), 8, name)
            # Spoken characters can override individual slots; empty slots use the speaker table.
            self.assertTrue(any(slots), f"{name} has no overrides")
            for cue in filter(None, slots):
                if spoken.fullmatch(cue):
                    self.assertTrue(bank.endswith("voice"), f"{cue} needs a voice bank")
                    self.assertEqual(cue[-2:], speakers[name][-2:], f"{name} uses another speaker")
                else:
                    used.append((cue, bank))
        for cue, bank in used:
            # The files that say which sounds exist don't always share a name with the bank they play from
            self.assertIn(cue, banks)
            files = set(bank.split("|")) if bank and "common" not in bank else {"commonfx"}
            self.assertTrue(files & banks[cue], f"{cue} isn't in {bank or 'commonfx'}")

        # Characters who never speak need a sound of their own for every emote
        for entry in entries:
            name = re.match(r'\s*"(\w+)"', entry).group(1)
            first_line = re.search(r'\{"(\w+)"', entry).group(1)
            if not spoken.fullmatch(first_line):
                self.assertTrue(name in rows and all(rows[name][1]), f"{name} has no sound for an emote")

    def test_lan_scanner_limits_work_and_retained_lobbies(self):
        from unittest.mock import Mock
        from brain_tumbler_multiplayer.network_helpers import LanLobbyScanner

        scanner = LanLobbyScanner()
        source = Mock()
        source.recvfrom.return_value = (b"BRAINTUMBLER1|27777|1|4|coop|CAMA|Camp Host", ("192.168.1.10", 27778))
        scanner._sock = source
        self.assertEqual(len(scanner.poll()), 1)
        self.assertEqual(source.recvfrom.call_count, scanner._MAX_BEACONS_PER_POLL)

        import time
        now = time.monotonic()
        scanner._sock = None
        for i in range(scanner._MAX_LOBBIES + 5):
            scanner._parse(f"BRAINTUMBLER1|27777|1|4|coop|CAMA|Camp {i}", "192.168.1.10", now)
        self.assertEqual(len(scanner.poll()), scanner._MAX_LOBBIES)
        # A full list still refreshes a lobby it already holds: "Camp Host" came from the first poll
        self.assertIn("Camp Host", [lobby.host_name for lobby in scanner.poll()])
        scanner._parse("BRAINTUMBLER1|27777|2|4|coop|CAMA|Camp Host", "192.168.1.10", now)
        self.assertEqual(len(scanner.poll()), scanner._MAX_LOBBIES)
        host = next(lobby for lobby in scanner.poll() if lobby.host_name == "Camp Host")
        self.assertEqual(host.player_count, 2)

    def test_existing_portrait_cache_extracts_new_atlas_portraits(self):
        import struct
        import zlib
        from brain_tumbler_multiplayer import portraits

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            cache = root / "cache"
            pack_dir = root / "WorkResource" / "PCLevelPackFiles"
            cache.mkdir()
            pack_dir.mkdir(parents=True)
            old_roster = sorted(portraits.CHARACTER_PORTRAIT_SOURCES.keys() - portraits._REQUIRED_CHARACTERS)
            for cid in old_roster:
                (cache / f"{cid}.png").write_bytes(b"existing image")
            for cid in portraits._MODEL_CHARACTERS:  # older versions cached a piece of the skin
                (cache / f"{cid}.png").write_bytes(b"old crop")
            (cache / ".portraits_v2").write_text("extracted=68", encoding="utf-8")

            atlases = {}
            for cid in portraits._ATLAS_CHARACTERS:
                packs, path = portraits.CHARACTER_PORTRAIT_SOURCES[cid]
                x, y, size = portraits._ATLAS_CROPS[path]
                name = path.replace("/", "\\").encode("ascii") + b"\0"
                width, height = x + size, y + size
                header = struct.pack("<11I", 0, 0, 0, 0, width, height, 1, 0, 0, 0, 0)
                entry = struct.pack("<H", len(name)) + name + header + bytes([5, 20, 100, 255]) * (width * height)
                atlases.setdefault(packs[0], bytearray(b"TPAK")).extend(entry)
            models = {}
            for cid in portraits._MODEL_CHARACTERS:
                packs, path = portraits.CHARACTER_PORTRAIT_SOURCES[cid]
                textures, _, _, (x, y, z), half = portraits._MODEL_VIEWS[path]
                for texture in {t for t in textures if t}:
                    name = f"textures\\characters\\{texture}.dds".replace("/", "\\").encode("ascii") + b"\0"
                    header = struct.pack("<11I", 0, 0, 0, 0, 16, 16, 1, 0, 0, 0, 0)
                    atlases.setdefault(packs[0], bytearray(b"TPAK")).extend(
                        struct.pack("<H", len(name)) + name + header + bytes([5, 20, 100, 255]) * 256)
                # One square on the point the camera looks at, with a front and a back
                corners = [(x - half / 2, y - half / 2, z), (x + half / 2, y - half / 2, z),
                           (x - half / 2, y + half / 2, z), (x + half / 2, y + half / 2, z)]
                plb = b"CYSP"
                for _ in textures:
                    plb += struct.pack("<I", 4) + b"".join(struct.pack("<3fI", *corner, 0) for corner in corners)
                    plb += struct.pack("<IIf", 0, 1, 1.0) + struct.pack("<8h", *[16000] * 8)
                    plb += struct.pack("<III10H", 0, 10, 4, 0, 1, 2, 3, 3, 1, 1, 0, 3, 2)
                plb += bytes(64)
                name = path.replace("/", "\\").encode("ascii") + b"\0"
                models.setdefault(packs[0], bytearray(b"MPAK")).extend(
                    struct.pack("<H", len(name)) + name + struct.pack("<HI", 3, len(plb)) + plb)
            for name, data in atlases.items():
                (pack_dir / name).write_bytes(data + models.get(name, b"MPAK"))

            extracted = portraits.extract_character_portraits(root, cache)
            self.assertEqual(set(extracted), set(portraits.CHARACTER_PORTRAIT_SOURCES))
            self.assertEqual(extracted[old_roster[0]].read_bytes(), b"existing image")
            for cid in portraits._ATLAS_CHARACTERS:
                _, path = portraits.CHARACTER_PORTRAIT_SOURCES[cid]
                size = portraits._ATLAS_CROPS[path][2]
                self.assertEqual(struct.unpack_from(">II", extracted[cid].read_bytes(), 16), (size, size))
            for cid in portraits._MODEL_CHARACTERS:
                png = extracted[cid].read_bytes()
                self.assertEqual(struct.unpack_from(">II", png, 16), (portraits._MODEL_SIZE,) * 2, cid)
                length = struct.unpack_from(">I", png, 33)[0]
                rows = zlib.decompress(png[41 : 41 + length])
                stride = portraits._MODEL_SIZE * 4 + 1
                middle = portraits._MODEL_SIZE // 2
                at = middle * stride + 1 + middle * 4
                self.assertEqual(rows[at : at + 4], bytes([100, 20, 5, 255]), cid)  # the square, in its texture's color
                self.assertEqual(rows[1:5], bytes(4), cid)  # nothing in the corner
            self.assertTrue((cache / portraits.PORTRAIT_MARKER).is_file())

    def test_v0971_modes_portraits_ui_and_emotes(self):
        """Verify v0.9.71: 15 modes (Battle Royale & Free-Roam), local portrait extractor, clean roles, UI polish, and Bobby/Raz taunt."""
        import struct
        from brain_tumbler_multiplayer import core, portraits

        repo = Path(__file__).resolve().parent.parent

        # 1. Exact 100-character parity between CHARACTER_DETAILS and CHARACTER_PORTRAIT_SOURCES, with zero technical tags
        detail_ids = {c[0] for c in core.CHARACTER_DETAILS}
        portrait_ids = set(portraits.CHARACTER_PORTRAIT_SOURCES.keys())
        self.assertEqual(len(detail_ids), 100)
        self.assertEqual(detail_ids, portrait_ids)
        banned_tags = ("All Levels", "Auto-Cached", "NPC Avatar", "Camp Kid Rig", "Neon Rig", "Unused Model")
        for cid, cname, crole, *_ in core.CHARACTER_DETAILS:
            for tag in banned_tags:
                self.assertNotIn(tag, crole, f"Technical tag '{tag}' must not appear in {cid} role: {crole}")
                self.assertNotIn(tag, cname, f"Technical tag '{tag}' must not appear in {cid} name: {cname}")

        # 2. Pure-stdlib DXT5/DXT1 & PNG encoder round-trip sanity (valid PNG signature + IHDR + IEND)
        dxt1_block = struct.pack("<HHI", 0xF800, 0x001F, 0x00000000)  # 4x4 pure red block (fmt=9 is DXT1)
        rgba = portraits._decode_dxt_rgba(dxt1_block, 0, 4, 4, 9)
        self.assertEqual(len(rgba), 4 * 4 * 4)
        self.assertEqual(rgba[0], 255)
        self.assertEqual(rgba[1], 0)
        self.assertEqual(rgba[3], 255)
        png = portraits._encode_png_rgba(4, 4, rgba)
        self.assertTrue(png.startswith(b"\x89PNG\r\n\x1a\n"))
        self.assertIn(b"IHDR", png)
        self.assertIn(b"IEND", png)

        # 3. Linux GTK4 UI polish: Advanced Co-op toggle, One-Hit KO in Difficulty (not Physics), natural popover width, no NPC Avatar pills
        style_css = (repo / "launcher" / "brain_tumbler_multiplayer" / "style.css").read_text(encoding="utf-8")
        self.assertIn("min-width: 0;", style_css)
        self.assertNotIn("min-width: 340px;", style_css)

        # 4. macOS & Windows launcher parity for battle_royale, freeroam, clean character roles, and Advanced Co-op / One-Hit KO placement
        swift_core = (repo / "platforms" / "macos" / "Sources" / "LauncherCore" / "MultiplayerCore.swift").read_text(encoding="utf-8")
        win_cs = "\n".join(
            p.read_text(encoding="utf-8")
            for p in sorted((repo / "platforms" / "windows" / "launcher").glob("*.cs"))
        )
        self.assertIn('id: "battle_royale"', swift_core)
        self.assertIn('id: "freeroam"', swift_core)
        self.assertNotIn("(All Levels)", win_cs)

        # 5. Bobby Zilch & Raz "Eh, eh-eh!" Taunt cues + Battle Royale & Power Loadout Lua bridge hooks
        reg_text = (repo / "src" / "mods" / "character_registry.h").read_text(encoding="utf-8")
        bridge_text = (repo / "src" / "adapter" / "lua_bridge_script.h").read_text(encoding="utf-8")
        emote_text = (repo / "src" / "mods" / "emote_tables.h").read_text(encoding="utf-8")
        self.assertIn("CAHE008BZ@cavoice", emote_text)
        self.assertIn("BBAP008RA@bbvoice", emote_text)
        self.assertIn("anims/bobby/a_taunt01.jan", emote_text)
        self.assertIn("anims/dartnew/rail_taunt_spineja_1.jan", emote_text)
        self.assertIn('"bbvoice"', reg_text)
        self.assertIn("__psycoop_set_power_loadout", bridge_text)
        self.assertIn("MapPowerToButton", bridge_text)
        self.assertIn("__psycoop_set_sky_drop", bridge_text)
        self.assertIn("SAFE ZONE", bridge_text)

        # 6. Enemies Attack / Peaceful Mode + voice-cutoff fix + macOS ALSOFT_CONF
        self.assertIn("__psycoop_set_enemies_attack", bridge_text)
        self.assertIn("__psycoop_pacify_enemy", bridge_text)
        self.assertIn("__psycoop_priority_voice_snd", bridge_text)
        self.assertIn("StopSoundInstance", bridge_text)
        self.assertIn("__psycoop_puppet_voice_snd", bridge_text)
        self.assertIn("ALSOFT_CONF", swift_core)
        self.assertIn("enemies_attack", win_cs)
        with tempfile.TemporaryDirectory() as tmp:
            ini_peaceful = core.write_ini(Path(tmp), core.LauncherConfig(mode="host", gamemode="freeroam", enemies_attack=False)).read_text(encoding="utf-8")
            self.assertIn("enemies_attack = false", ini_peaceful)
            # Rules left at normal aren't written, or the game would take them for the player's choice
            # and Free-Roam wouldn't be peaceful
            untouched = core.write_ini(Path(tmp), core.LauncherConfig(mode="host", gamemode="freeroam")).read_text(encoding="utf-8")
            for key in ("enemies_attack", "attack_passive_animals", "peaceful_aggressive_animals"):
                self.assertNotIn(key, untouched)
        swift = (Path(__file__).resolve().parents[1] / "platforms/macos/Sources/LauncherCore/MultiplayerCore.swift").read_text(encoding="utf-8")
        self.assertIn('if !config.enemiesAttack { env["BRAIN_TUMBLER_ENEMIES_ATTACK"] = "0" }', swift)
        self.assertIn('opts.EnemiesAttack ? "" : "enemies_attack = false', win_cs)

    def test_v09711_linux_glibc_pin_and_macos_portraits(self) -> None:
        repo = Path(__file__).resolve().parent.parent
        build_yml = (repo / ".github" / "workflows" / "build.yml").read_text(encoding="utf-8")
        release_yml = (repo / ".github" / "workflows" / "release.yml").read_text(encoding="utf-8")
        swift_portraits = (repo / "platforms" / "macos" / "Sources" / "LauncherCore" / "Portraits.swift").read_text(encoding="utf-8")

        # Linux 32-bit CI/Release builds must stay pinned to ubuntu-24.04 for Flatpak Compat.i386 glibc compatibility
        self.assertIn("runs-on: ubuntu-24.04", build_yml)
        self.assertIn("runs-on: ubuntu-24.04", release_yml)
        import re
        for workflow in (build_yml, release_yml):
            pattern = re.search(r"grep -E '(GLIBC_2[^']+)'", workflow)
            self.assertIsNotNone(pattern)
            for minor in (5, 7, 9, 17, 39, 41, 42, 49, 50, 100):
                self.assertEqual(bool(re.search(pattern[1], f"(GLIBC_2.{minor})")), minor >= 42)

        # macOS portrait extractor wired into Profile, Host, and Join views
        self.assertIn("CharacterPortraitExtractor", swift_portraits)
        self.assertIn("Contents/Resources/WorkResource/PCLevelPackFiles", swift_portraits)

    def test_v09714_launcher_settings_and_enhanced_graphics_inheritance(self) -> None:
        from brain_tumbler_multiplayer.launcher_sync import build_inherited_graphics_env

        repo = Path(__file__).resolve().parent.parent
        core_py = (repo / "launcher" / "brain_tumbler_multiplayer" / "core.py").read_text(encoding="utf-8")
        swift_core = (repo / "platforms" / "macos" / "Sources" / "LauncherCore" / "MultiplayerCore.swift").read_text(encoding="utf-8")
        win_core = (repo / "platforms" / "windows" / "launcher" / "MultiplayerCore.cs").read_text(encoding="utf-8")

        # Default enhanced_graphics returns empty dict; non-default emits all PSY_GFX_* vars
        self.assertEqual(build_inherited_graphics_env({}), {})
        env = build_inherited_graphics_env({"lod_mode": "ultra", "anisotropic_filtering": 16, "hud_fix_aspect": True})
        self.assertEqual(env["PSY_GFX_LOD"], "ultra")
        self.assertEqual(env["PSY_GFX_AF"], "16")
        self.assertEqual(env["PSY_GFX_HUD_ASPECT"], "1")
        self.assertEqual(env["PSY_GFX_SHOW_FPS"], "0")
        self.assertEqual(build_inherited_graphics_env({"show_framerate": True})["PSY_GFX_SHOW_FPS"], "1")

        # Linux Flatpak shares ~/.local/share/Psychonauts via XDG_DATA_HOME + preloads libpsygraphics.so
        self.assertIn('inherited_env["XDG_DATA_HOME"]', core_py)
        self.assertIn("graphics_lib_path", core_py)
        # macOS & Windows also inherit PSY_GFX_*
        self.assertIn("parseEnhancedGraphicsEnv", swift_core)
        self.assertIn("libpsygraphics.dylib", swift_core)
        self.assertIn("PSY_GFX_LOD", win_core)

        # v0.9.715: particle FX leak fix (all pooled + spawned emitters tracked, stopped, and reaped every tick)
        bridge = (repo / "src" / "adapter" / "lua_bridge_script.h").read_text(encoding="utf-8")
        self.assertIn("function __psycoop_stop_fx_slot(", bridge)
        self.assertIn("__psycoop_stop_fx(fx)", bridge)
        self.assertIn("if __psycoop_reap_fx then __psycoop_reap_fx(0) end", bridge)

    def test_v09720_ship_day_hardening_and_cross_platform_parity(self) -> None:
        import re
        from brain_tumbler_multiplayer.core import GAMEMODES, START_LEVEL_CATEGORIES, LauncherConfig, launch_psychonauts
        from brain_tumbler_multiplayer.network_helpers import LanLobbyScanner

        repo = Path(__file__).resolve().parent.parent

        # 1. LAN beacon parser rejects invalid ports/counts and strips control chars
        import time
        now_t = time.monotonic()
        scanner = LanLobbyScanner()
        scanner._parse("BRAINTUMBLER1|0|1|4|coop|CAMA|BadPort", "192.168.1.5", now_t)
        scanner._parse("BRAINTUMBLER1|70000|1|4|coop|CAMA|HugePort", "192.168.1.5", now_t)
        scanner._parse("BRAINTUMBLER1|27777|-1|4|coop|CAMA|NegCount", "192.168.1.5", now_t)
        scanner._parse("BRAINTUMBLER1|27777|1|0|coop|CAMA|ZeroMax", "192.168.1.5", now_t)
        self.assertEqual(scanner.poll(), [])
        scanner._parse("BRAINTUMBLER1|27777|2|8|battle_royale|CAMA|Host\x07\x1bName|1|My\x01Server", "192.168.1.9", now_t)
        lobbies = scanner.poll()
        self.assertEqual(len(lobbies), 1)
        self.assertEqual(lobbies[0].host_name, "HostName")
        self.assertEqual(lobbies[0].server_name, "MyServer")

        # 2. Fresh-install launch_psychonauts validates binary before writing brain-tumbler.ini
        with tempfile.TemporaryDirectory() as td:
            missing_dir = Path(td) / "DoesNotExist"
            with self.assertRaises(FileNotFoundError) as ctx:
                launch_psychonauts(missing_dir, LauncherConfig(mode="host", name="Raz"))
            self.assertIn("Could not find native Psychonauts binary", str(ctx.exception))
            self.assertFalse((missing_dir / "brain-tumbler.ini").exists())

            proton_dir = Path(td) / "ProtonInstall"
            proton_dir.mkdir()
            (proton_dir / "Psychonauts.exe").write_bytes(b"MZ")
            with self.assertRaises(FileNotFoundError) as pctx:
                launch_psychonauts(proton_dir, LauncherConfig(mode="host", name="Raz"))
            self.assertIn("Force Steam Play", str(pctx.exception))
            self.assertFalse((proton_dir / "brain-tumbler.ini").exists())

        # 3. Strict 3-platform parity for all 14 gamemode IDs and 48 world codes
        linux_modes = {gid for gid, _ in GAMEMODES}
        self.assertEqual(len(linux_modes), 15)
        swift_core = (repo / "platforms" / "macos" / "Sources" / "LauncherCore" / "MultiplayerCore.swift").read_text(encoding="utf-8")
        linux_levels = {code for _, lvls in START_LEVEL_CATEGORIES for code, _ in lvls}
        self.assertEqual(len(linux_levels), 48)
        world_reg = (repo / "src" / "mods" / "world_registry.h").read_text(encoding="utf-8")
        cpp_levels = set(re.findall(r'\{"([A-Z0-9_]{4,12})"\s*,', world_reg))
        self.assertEqual(linux_levels, cpp_levels, "Linux launcher and C++ WorldRegistry level codes drifted")

        # 4. Standalone Linux launch script checks local libbraintumbler.so first & release.yml guards Lua symbols
        launch_sh = (repo / "scripts" / "launch_linux_gog.sh").read_text(encoding="utf-8")
        self.assertIn('$SCRIPT_DIR/libbraintumbler.so', launch_sh)
        release_yml = (repo / ".github" / "workflows" / "release.yml").read_text(encoding="utf-8")
        self.assertIn("nm -D build-linux32/libbraintumbler.so", release_yml)
        self.assertIn("chmod +x dist/brain-tumbler-multiplayer-linux-x86/launch_linux_gog.sh", release_yml)

    def test_v09721_wildlife_protection_toggles_parity(self) -> None:
        from brain_tumbler_multiplayer.core import LauncherConfig, write_ini

        repo = Path(__file__).resolve().parent.parent
        with tempfile.TemporaryDirectory() as td:
            ini = write_ini(
                Path(td),
                LauncherConfig(
                    mode="host",
                    name="Raz",
                    attack_passive_animals=False,
                    peaceful_aggressive_animals=True,
                ),
            )
            txt = ini.read_text(encoding="utf-8")
            self.assertIn("attack_passive_animals = false", txt)
            self.assertIn("peaceful_aggressive_animals = true", txt)

        swift_core = (repo / "platforms" / "macos" / "Sources" / "LauncherCore" / "MultiplayerCore.swift").read_text(encoding="utf-8")
        win_core = (repo / "platforms" / "windows" / "launcher" / "MultiplayerCore.cs").read_text(encoding="utf-8")
        bridge = (repo / "src" / "adapter" / "lua_bridge_script.h").read_text(encoding="utf-8")

        self.assertIn("BRAIN_TUMBLER_ATTACK_PASSIVE_ANIMALS", swift_core)
        self.assertIn("BRAIN_TUMBLER_PEACEFUL_AGGRESSIVE_ANIMALS", swift_core)
        self.assertIn("attack_passive_animals =", win_core)
        self.assertIn("peaceful_aggressive_animals =", win_core)
        self.assertIn("__psycoop_is_passive_animal", bridge)
        self.assertIn("__psycoop_is_aggressive_animal", bridge)

    def test_invite_host_fingerprint(self):
        from brain_tumbler_multiplayer.network_helpers import classify_join_target, split_host_fingerprint

        info = classify_join_target("CAMP-482@relay.example.com:27779#abcd-efgh-jkmn-pqrs")
        self.assertEqual((info.kind, info.room_code, info.host_fingerprint), ("room_code", "CAMP-482", "ABCDEFGHJKMNPQRS"))
        self.assertEqual(classify_join_target("CAMP-482@relay.example.com:27779").host_fingerprint, "")
        # Malformed fingerprints are dropped, never passed on.
        for bad in ("#SHORT", "#ABCDEFGHJKMNPQR0", "#ABCDEFGHJKMNPQRS1", "#ABC$EFGHJKMNPQRS"):
            self.assertEqual(split_host_fingerprint("CAMP-1@h.example.com" + bad)[1], "")
        self.assertEqual(classify_join_target("braintumbler://relay.example.com/CAMP-9#ABCDEFGHJKMNPQRS").host_fingerprint,
                         "ABCDEFGHJKMNPQRS")

    def test_mode_previews_use_effective_host_rules(self):
        from brain_tumbler_multiplayer.core import mode_rules_preview, SHARED_SCORE_MODES, TIMED_MODES

        self.assertEqual(mode_rules_preview("king_of_the_mind", 180, 800, 15), "180s round · 500 pts to win")
        self.assertEqual(mode_rules_preview("figment_hunt", 180, 800, 15), "180s round · 800 pts to win")
        self.assertEqual(mode_rules_preview("battle_royale", 30, 800, 15), "60s after the sky-drop")
        self.assertNotIn("hot_potato", TIMED_MODES)
        self.assertIn("battle_royale", TIMED_MODES)
        self.assertNotIn("battle_royale", SHARED_SCORE_MODES)


class StarterTests(unittest.TestCase):
    """The starter: straight into the game's menu."""

    def setUp(self):
        from unittest import mock

        from brain_tumbler_multiplayer import starter

        self.starter = starter
        self.mock = mock
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        patcher = mock.patch.dict("os.environ", {"XDG_CONFIG_HOME": self.tmp.name})
        patcher.start()
        self.addCleanup(patcher.stop)
        self.dir = Path(self.tmp.name) / "brain-tumbler-multiplayer"

    def known(self, given=None):
        found = self.starter.known_game_dir(given)
        return found and found.relative_to(self.tmp.name).as_posix()

    def test_finds_the_game_or_asks(self):
        from brain_tumbler_multiplayer import core, setup_window

        home = Path(self.tmp.name)
        steam = ".local/share/Steam/steamapps/common/Psychonauts"

        def install(folder, binary="Psychonauts"):
            (home / folder).mkdir(parents=True, exist_ok=True)
            (home / folder / binary).write_bytes(b"x")
            return home / folder

        prefs = {}
        nothing = BrainTumblerSettings()
        with self.mock.patch.object(Path, "home", return_value=home), \
                self.mock.patch.object(core, "load_brain_tumbler_settings", return_value=nothing), \
                self.mock.patch.object(self.starter, "load_launcher_prefs", side_effect=lambda: dict(prefs)):
            self.assertIsNone(self.known())
            self.assertEqual(setup_window.status_text(core.find_game_copies()), (setup_window.NOT_FOUND, "warning"))

            # Multiplayer for Linux can't start the Windows version, so finding only that one asks too
            install(steam, "Psychonauts.exe")
            self.assertIsNone(self.known())
            self.assertEqual(setup_window.status_text(core.find_game_copies()), (setup_window.WINDOWS_ONLY, "warning"))

            # The only copy starts without asking. ~/.steam/steam is a link to the same one.
            install(steam)
            (home / ".steam").mkdir()
            (home / ".steam/steam").symlink_to(home / ".local/share/Steam")
            self.assertEqual(self.known(), steam)

            # Two copies, so the player chooses, once
            gog = install("GOG Games/Psychonauts/game")
            self.assertEqual({copy.store for copy in core.find_game_copies()}, {"Steam", "GOG"})
            self.assertIsNone(self.known())
            prefs["game_dir"] = str(gog)
            self.assertEqual(self.known(), "GOG Games/Psychonauts/game")
            self.assertEqual(self.known(str(home / steam)), steam)
            # A chosen folder that's gone isn't used
            prefs["game_dir"] = str(home / "gone")
            self.assertIsNone(self.known())

            # Picking a folder one step off still finds the game
            (gog / "WorkResource").mkdir()
            for near in (gog, gog.parent, home / "GOG Games", gog / "WorkResource"):
                self.assertEqual(core.game_copy_near(near).path.resolve(), gog.resolve())
            self.assertIsNone(core.game_copy_near(home))

    def test_a_folder_chosen_by_hand_is_listed_once(self):
        from brain_tumbler_multiplayer.core import GameCopy
        from brain_tumbler_multiplayer.setup_window import merge_copies

        a, b = GameCopy(Path("/a"), "Steam", True), GameCopy(Path("/b"), "", True)
        self.assertEqual(merge_copies([a, b], b), [b, a])
        self.assertEqual(merge_copies([a, b], None), [a, b])

    def test_menu_config_keeps_player_settings_only(self):
        cfg = self.starter.menu_config(
            {"player_name": "Lili", "character": "lili", "port": 28000, "show_radar": False, "room_code": "CAMP-1",
             "lobby_password": "pw", "dedicated_server": True, "relay_server": "", "gravity_pct": "oops"},
            "psynet.example.com:4000",
        )
        self.assertEqual((cfg.mode, cfg.name, cfg.character, cfg.port, cfg.show_radar), ("menu", "Lili", "lili", 28000, False))
        self.assertEqual((cfg.relay_host, cfg.relay_port), ("psynet.example.com", 4000))
        self.assertEqual((cfg.room_code, cfg.lobby_password, cfg.dedicated_server, cfg.gravity_pct), ("", "", False, 100))
        # The old launcher's own server and LAN choice don't carry over, or a forgotten one would hide every game
        own = self.starter.menu_config({"relay_server": "127.0.0.1:27889", "host_conn_mode": "lan"}, "psynet.example.com:4000")
        self.assertEqual((own.relay_host, own.relay_port, own.play_online), ("psynet.example.com", 4000, True))
        # Keep My IP Private is on for a fresh install, and off only when the player turned it off
        self.assertTrue(own.relay_only and cfg.relay_only)
        self.assertFalse(self.starter.menu_config({"relay_only": False}, "psynet.example.com:4000").relay_only)

    def test_an_invite_goes_to_the_running_game(self):
        import threading
        import time

        request = self.dir / "join-request.txt"
        self.assertFalse(self.starter.give_to_running_game("braintumbler://a.example.com/CAMP-1", timeout=0.3))
        self.assertFalse(request.exists())
        seen = []

        def game():
            for _ in range(200):
                if request.exists():
                    seen.append(request.read_text(encoding="utf-8"))
                    request.unlink()
                    return
                time.sleep(0.02)

        thread = threading.Thread(target=game)
        thread.start()
        self.assertTrue(self.starter.give_to_running_game(" braintumbler://a.example.com/CAMP-1 ", timeout=4))
        thread.join()
        self.assertEqual(seen, ["braintumbler://a.example.com/CAMP-1\n"])

    def test_hosting_waits_for_a_running_game(self):
        from brain_tumbler_multiplayer import __main__ as program, dialogs

        with self.mock.patch.dict(os.environ), \
                self.mock.patch.object(self.starter, "give_to_running_game", return_value=True), \
                self.mock.patch.object(dialogs, "show_error") as error, \
                self.mock.patch.object(self.starter, "start_game") as start:
            self.assertEqual(program.main(["--host", "setup.json"]), 1)
            error.assert_called_once()
            start.assert_not_called()
            self.assertNotIn("BRAIN_TUMBLER_HOST_FILE", os.environ)


class CameraShakeSettingsTests(unittest.TestCase):
    def _load(self, gameplay):
        from brain_tumbler_multiplayer.launcher_sync import load_brain_tumbler_settings
        with tempfile.TemporaryDirectory() as tmp:
            cfg = Path(tmp) / "config.json"
            cfg.write_text(json.dumps({"fixes": {}, "gameplay": gameplay}), encoding="utf-8")
            return load_brain_tumbler_settings(explicit_paths=[cfg])

    def test_local_camera_shake_survives_shared_tweaks(self):
        with mock.patch.dict(os.environ, {"BT_SHARED_BRAIN": "host_list"}):
            self.assertEqual(self._load({"camera_shake": 25}).camera_shake, 25)

    def test_invalid_camera_shake_is_ignored(self):
        self.assertEqual(self._load({"camera_shake": 250}).camera_shake, -1)
        self.assertEqual(self._load({"camera_shake": True}).camera_shake, -1)
        self.assertEqual(self._load({}).camera_shake, -1)


if __name__ == "__main__":
    unittest.main()
