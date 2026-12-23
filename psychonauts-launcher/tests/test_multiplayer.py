"""Finding and starting the multiplayer files that are installed with the launcher."""
from __future__ import annotations

import io
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from tests.isolation import IsolatedHome

from psychonauts_launcher.core import multiplayer
from psychonauts_launcher.core.cli_bridge import main as bridge_main
from psychonauts_launcher.core.settings import load_launcher_config


class TestMultiplayer(IsolatedHome, unittest.TestCase):
    def test_finds_the_files_beside_the_launcher(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            launcher_dir = Path(folder) / "psychonauts-launcher"
            self.assertIsNone(multiplayer.find_multiplayer(launcher_dir))
            program = Path(folder) / "psycoopdx" / "psycoopdx-launcher"
            program.parent.mkdir()
            program.touch()
            self.assertEqual(multiplayer.find_multiplayer(launcher_dir), program)

    def test_finds_the_files_in_the_source(self) -> None:
        program = multiplayer.find_multiplayer()
        assert program is not None
        self.assertEqual(program.parent.name, "launcher")

    def test_start_command(self) -> None:
        with patch.object(multiplayer.subprocess, "Popen") as popen:
            multiplayer.launch(Path("/usr/share/psycoopdx/psycoopdx-launcher"), "/games/My Game")
        self.assertEqual(popen.call_args.args[0],
                         ["/usr/share/psycoopdx/psycoopdx-launcher", "--game-dir", "/games/My Game"])

    def test_choice_is_saved(self) -> None:
        self.assertFalse(load_launcher_config()["multiplayer"])
        with patch("sys.stdout", io.StringIO()):
            self.assertEqual(bridge_main(["save", json.dumps({"multiplayer": True})]), 0)
        self.assertTrue(load_launcher_config()["multiplayer"])


if __name__ == "__main__":
    unittest.main()
