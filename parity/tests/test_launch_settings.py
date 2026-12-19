"""Compare the launch settings emitted by GTK with the native desktop writers."""
import configparser
from pathlib import Path
import re
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "launcher"))
from psycoopdx_launcher.core import LauncherConfig, write_ini


class LaunchSettingsTests(unittest.TestCase):
    def test_shared_launch_keys(self):
        with tempfile.TemporaryDirectory() as directory:
            ini = configparser.ConfigParser(interpolation=None)
            ini.read(write_ini(Path(directory), LauncherConfig()), encoding="utf-8")
            keys = set(ini["psycoopdx"])
        self.assertNotIn("password", keys)

        windows = (ROOT / "platforms/windows/launcher/PsyCoopCore.cs").read_text(encoding="utf-8")
        writer = windows.split("var iniLines = new[]", 1)[1].split("};", 1)[0]
        self.assertEqual(keys, set(re.findall(r'"([a-z_]+) = "', writer)))
        self.assertIn('psi.EnvironmentVariables["PSYCOOP_MULTIPLAYER"] = "1"', windows)

        aliases = {
            "character": "CHAR", "public_listing": "PUBLIC",
            "hub_warp_portal": "HUB_PORTAL", "free_roam_override": "FREE_ROAM",
            "coop_save_slot": "SAVE_SLOT", "hide_time_sec": "HIDE_TIME",
            "round_time_sec": "ROUND_TIME", "caught_join_seekers": "CAUGHT_SEEKERS",
            "seeker_start_map": "SEEKER_MAP", "tag_shield_sec": "TAG_SHIELD",
        }
        swift = (ROOT / "platforms/macos/Sources/LauncherCore/PsyCoopCore.swift").read_text(encoding="utf-8")
        for key in sorted(keys):
            with self.subTest(key=key):
                variable = aliases.get(key, key.upper())
                self.assertIn(f'env["PSYCOOP_{variable}"] =', swift)
