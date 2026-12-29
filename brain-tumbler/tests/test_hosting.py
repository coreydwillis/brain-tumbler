"""The Hosting tab's setups: the shared file, import and export."""
from __future__ import annotations

import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from tests.isolation import IsolatedHome

from brain_tumbler.core import hosting, multiplayer

SAMPLE = Path(__file__).with_name("hosting-setup-mistakes.json")


class TestHosting(IsolatedHome, unittest.TestCase):
    def test_defaults_are_the_game_defaults(self) -> None:
        setup = hosting.load()
        self.assertEqual(setup, hosting.defaults())
        self.assertEqual((setup["game_mode"], setup["who_can_join"]), ("freeroam", "anyone"))
        self.assertFalse(setup["rules"]["enemies_attack"])  # the Hangout is peaceful
        for rule in hosting.OPTIONS["rules"]:
            self.assertTrue(hosting.valid_rule(rule, rule["normal"]), rule["key"])
            for value, _label in rule.get("choices", []):
                self.assertTrue(hosting.valid_rule(rule, value), rule["key"])

    def test_saved_without_the_password(self) -> None:
        setup = hosting.defaults()
        hosting.set_mode(setup, "freeze_tag")
        setup["rules"]["gravity_pct"] = 50
        setup["room_code"] = "CAMP-RAZ"
        hosting.save(setup)
        self.assertEqual(hosting.load(), setup)
        self.assertNotIn("password", json.loads(hosting.hosting_path().read_text(encoding="utf-8")))
        # Not even one still in the setup it was read with
        setup, _ = hosting.read(SAMPLE.with_name("hosting-setup-password.json"))
        self.assertEqual(setup["password"], "CANARY-7731")
        hosting.save(setup)
        self.assertNotIn("CANARY", hosting.hosting_path().read_text(encoding="utf-8"))

    def test_export_leaves_out_private_settings(self) -> None:
        setup = hosting.defaults() | {"room_code": "CAMP-RAZ", "room_name": "Café"}
        shared = json.loads(hosting.export_text(setup, with_room_code=False))
        self.assertNotIn("password", shared)
        self.assertNotIn("room_code", shared)
        self.assertEqual(shared["room_name"], "Café")
        back, skipped = hosting.parse(hosting.export_text(setup, "secret"))
        self.assertEqual((back.pop("password"), skipped), ("secret", []))
        self.assertEqual(back, setup)

    def test_mode_change_moves_untouched_rules(self) -> None:
        setup = hosting.defaults()
        setup["rules"]["attack_passive_animals"] = True
        hosting.set_mode(setup, "freeze_tag")
        self.assertTrue(setup["rules"]["enemies_attack"])
        hosting.set_mode(setup, "freeroam")
        self.assertFalse(setup["rules"]["enemies_attack"])

    def test_explicit_wildlife_choices_survive_mode_switches(self) -> None:
        setup = hosting.defaults()
        hosting.set_rule_value(setup, "attack_passive_animals", True)
        hosting.set_rule_value(setup, "attack_passive_animals", False)
        hosting.set_rule_value(setup, "peaceful_aggressive_animals", False)
        hosting.set_rule_value(setup, "peaceful_aggressive_animals", True)
        hosting.set_mode(setup, "coop")
        hosting.set_mode(setup, "freeze_tag")
        self.assertFalse(setup["rules"]["attack_passive_animals"])
        self.assertTrue(setup["rules"]["peaceful_aggressive_animals"])

    def test_animal_defaults_follow_mode(self) -> None:
        setup = hosting.defaults()
        for mode in hosting.OPTIONS["modes"]:
            hosting.set_mode(setup, mode["id"])
            coop = mode["id"] == "coop"
            self.assertEqual(setup["rules"]["attack_passive_animals"], coop, mode["id"])
            self.assertEqual(setup["rules"]["peaceful_aggressive_animals"], not coop, mode["id"])
        hosting.set_mode(setup, "coop")
        setup["rules"]["attack_passive_animals"] = False
        hosting.set_mode(setup, "freeze_tag")
        self.assertFalse(setup["rules"]["attack_passive_animals"])

    def test_mistakes_are_left_out(self) -> None:
        """tests/test_hosting_file.cpp and the Windows check read the same file."""
        current = hosting.defaults() | {"room_code": "KEEP-ME", "port": 28000}
        setup, skipped = hosting.read(SAMPLE, current)
        expected = json.loads(SAMPLE.read_text(encoding="utf-8"))["expected_skipped"]
        self.assertEqual(sorted(skipped), sorted([*expected, "expected_skipped"]))
        self.assertEqual((setup["room_code"], setup["port"], setup["game_mode"]), ("KEEP-ME", 28000, "freeroam"))
        self.assertEqual((setup["rules"]["enemy_health_pct"], setup["rules"]["gravity_pct"]), (175, 100))

    def test_files_that_cannot_be_used(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            file = Path(folder) / "setup.json"
            for text in ("", "nope", "[]", "{}", '{"format": "brain-tumbler-hosting"}',
                         '{"format": "brain-tumbler-hosting", "version": 2}', "[" * 100000,
                         '{"format": "brain-tumbler-hosting", "version": NaN}', " " * (hosting.MAX_FILE + 1)):
                file.write_text(text, encoding="utf-8")
                with self.assertRaises(hosting.HostingError):
                    hosting.read(file)
            file.write_bytes(b"\xff\xfe{}")
            with self.assertRaises(hosting.HostingError):
                hosting.read(file)
            with self.assertRaises(hosting.HostingError):
                hosting.read(Path(folder) / "missing.json")
        infinite = '{"format": "brain-tumbler-hosting", "version": 1, "port": 1e999, "rules": {"gravity_pct": 1e999}}'
        self.assertEqual(hosting.parse(infinite)[1], ["port", "gravity_pct"])

    def test_start_command(self) -> None:
        with patch.object(multiplayer.subprocess, "Popen") as popen:
            multiplayer.launch(Path("brain-tumbler-multiplayer"), "/games/My Game", Path("/tmp/hosting.json"), "secret")
        command = popen.call_args.args[0]
        self.assertEqual(command, ["brain-tumbler-multiplayer", "--game-dir", "/games/My Game", "--host", str(Path("/tmp/hosting.json"))])
        self.assertEqual(popen.call_args.kwargs["env"]["BRAIN_TUMBLER_HOST_PASSWORD"], "secret")


if __name__ == "__main__":
    unittest.main()
