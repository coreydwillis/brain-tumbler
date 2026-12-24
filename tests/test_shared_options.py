"""The launcher and multiplayer have the same cheats, options and fixes. See shared/tweaks/README.md."""
import json
import re
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OPTIONS = json.loads((ROOT / "shared/tweaks/options.json").read_text(encoding="utf-8"))
RULES = (ROOT / "src/ui/menu_rules.h").read_text(encoding="utf-8")
SWITCHES = (ROOT / "src/core/shared_options.h").read_text(encoding="utf-8")


def rule_keys():
    table = RULES[RULES.index("std::vector<MenuRule> rules = {"):RULES.index("return rules;")]
    keys = set(re.findall(r'^\s*\{"[^"]+", "(\w+)"', table, re.MULTILINE))
    return keys | set(re.findall(r'\{"[^"]+", "(\w+)", "\w+", "/', SWITCHES))


class SharedOptions(unittest.TestCase):
    def test_every_launcher_option_is_a_host_rule(self):
        for option in OPTIONS["options"]:
            self.assertIn(option["multiplayer"], rule_keys(), option["name"])

    def test_every_host_rule_is_listed(self):
        listed = {option["multiplayer"] for option in OPTIONS["options"]}
        for group in OPTIONS["multiplayer_only"]:
            listed.update(group["multiplayer"])
        self.assertEqual(rule_keys(), listed)

    def test_the_choices_are_the_same(self):
        for option in OPTIONS["options"]:
            if "choices" in option:
                rule = re.search(rf'", "{option["multiplayer"]}".*?\}}\}}', RULES, re.DOTALL)[0]
                found = [[int(value), label] for value, label in re.findall(r'\{"(\d+)", "([^"]+)"\}', rule)]
                self.assertEqual(found, option["choices"], option["name"])

    def test_every_starter_can_set_the_switches(self):
        keys = re.findall(r'\{"[^"]+", "(\w+)", "\w+", "/', SWITCHES)
        self.assertEqual(len(keys), 4)
        for path in ("launcher/brain_tumbler_multiplayer/core.py", "platforms/windows/launcher/MultiplayerCore.cs",
                     "platforms/macos/Sources/LauncherCore/MultiplayerCore.swift", "src/core/config.h"):
            text = (ROOT / path).read_text(encoding="utf-8").lower()
            for key in keys:
                self.assertIn(key, text, path)

    def test_the_game_library_has_the_current_lua(self):
        subprocess.run([sys.executable, str(ROOT / "scripts/sync_tweaks.py"), "--check"], check=True)


if __name__ == "__main__":
    unittest.main()
