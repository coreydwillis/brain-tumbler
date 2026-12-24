"""Finding and starting the multiplayer files that are installed with the launcher."""
from __future__ import annotations

import io
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from tests.isolation import IsolatedHome

from brain_tumbler.core import multiplayer
from brain_tumbler.core.cli_bridge import main as bridge_main
from brain_tumbler.core.controller_prompts import build_sdl_gamecontroller_config
from brain_tumbler.core.settings import load_launcher_config, save_launcher_config


class TestMultiplayer(IsolatedHome, unittest.TestCase):
    def test_finds_the_files_beside_the_launcher(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            launcher_dir = Path(folder) / "brain-tumbler"
            self.assertIsNone(multiplayer.find_multiplayer(launcher_dir))
            program = Path(folder) / "brain-tumbler-multiplayer" / "brain-tumbler-multiplayer"
            program.parent.mkdir()
            program.touch()
            self.assertEqual(multiplayer.find_multiplayer(launcher_dir), program)

    def test_finds_the_files_in_the_source(self) -> None:
        program = multiplayer.find_multiplayer()
        assert program is not None
        self.assertEqual(program.parent.name, "launcher")

    def test_start_command(self) -> None:
        with patch.object(multiplayer.subprocess, "Popen") as popen:
            multiplayer.launch(Path("brain-tumbler-multiplayer"), "/games/My Game")
        self.assertEqual(popen.call_args.args[0], ["brain-tumbler-multiplayer", "--game-dir", "/games/My Game"])

    def test_choice_is_saved(self) -> None:
        self.assertFalse(load_launcher_config()["multiplayer"])
        with patch("sys.stdout", io.StringIO()):
            self.assertEqual(bridge_main(["save", json.dumps({"multiplayer": True})]), 0)
        self.assertTrue(load_launcher_config()["multiplayer"])

    @unittest.skipUnless(sys.platform.startswith("linux"), "Windows uses its own controller file")
    def test_button_swap_is_saved_for_multiplayer(self) -> None:
        for swap in (False, True):
            save_launcher_config({"controls": {"controller_swap_abxy": swap}})
            self.assertEqual(
                load_launcher_config()["sdl_controller_config"], build_sdl_gamecontroller_config(swap_abxy=swap)
            )


if __name__ == "__main__":
    unittest.main()
