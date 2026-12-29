import hashlib
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "launcher"))

from brain_tumbler_multiplayer import core, discord_join, recomp, starter
from brain_tumbler_multiplayer.__main__ import main


class RecompLauncherTests(unittest.TestCase):
    def test_engine_mode_parse(self):
        self.assertEqual(recomp.EngineMode.parse("native"), recomp.EngineMode.NATIVE)
        self.assertEqual(recomp.EngineMode.parse("recomp"), recomp.EngineMode.RECOMP)
        self.assertEqual(recomp.EngineMode.parse("  RECOMP "), recomp.EngineMode.RECOMP)
        self.assertEqual(recomp.EngineMode.parse(None), recomp.EngineMode.NATIVE)
        self.assertEqual(recomp.EngineMode.parse("bogus"), recomp.EngineMode.NATIVE)

    def test_find_windows_exe_and_sha256(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.assertIsNone(recomp.find_windows_exe(root))

            exe = root / "psychonauts.exe"
            exe.write_bytes(b"abc")
            self.assertEqual(recomp.find_windows_exe(root), exe)
            self.assertEqual(recomp.find_windows_exe(exe), exe)
            self.assertEqual(
                recomp.sha256_file(exe),
                "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
            )
            self.assertFalse(recomp.is_supported_windows_exe(exe))

    def test_paths_and_commands(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            cache_home = base / "cache"
            data_home = base / "data"
            bin_path = recomp.recomp_binary_path(cache_home)
            save_dir = recomp.recomp_save_dir(data_home)
            self.assertEqual(bin_path, cache_home / "brain-tumbler" / "recomp" / "psychonauts")
            self.assertEqual(save_dir, data_home / "brain-tumbler" / "saves")

            game_dir = base / "Psychonauts"
            build_cmd = recomp.build_recomp_command(base / "decomp", game_dir, bin_path)
            self.assertEqual(
                build_cmd,
                ["bash", str(base / "decomp" / "recomp" / "build_recomp.sh"), str(game_dir), str(bin_path)],
            )

            launch_cmd = recomp.launch_recomp_command(bin_path, game_dir, save_dir, ["-windowed"])
            self.assertEqual(launch_cmd, [str(bin_path), str(game_dir), str(save_dir), "-windowed"])

    def test_readiness_with_empty_path(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            status = recomp.check_recomp_readiness(
                None, cache_home=base / "cache", data_home=base / "data", search_path=str(base)
            )
            self.assertFalse(status.has_supported_windows_exe)
            self.assertFalse(status.has_cached_binary)
            self.assertFalse(status.can_launch)
            self.assertFalse(status.can_build)
            self.assertEqual(status.missing_tools, recomp.REQUIRED_TOOLS)


    def make_recomp(self, base, build=b"build RECOMP_PLUGIN_VERSION=3 end"):
        """A stand-in for a finished build and a Windows copy. Returns the copy's folder."""
        binary = recomp.recomp_binary_path(base / "cache")
        binary.parent.mkdir(parents=True)
        binary.write_bytes(build)
        binary.chmod(0o755)
        game = base / "Windows copy"
        game.mkdir()
        (game / "Psychonauts.exe").write_bytes(b"abc")
        patch = mock.patch.object(recomp, "EXPECTED_WINDOWS_EXE_SHA256", hashlib.sha256(b"abc").hexdigest())
        patch.start()
        self.addCleanup(patch.stop)
        return game

    def test_multiplayer_plays_in_recomp_when_it_can(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            game = self.make_recomp(base)

            def folder(mode="recomp", source=str(game)):
                return recomp.multiplayer_game_dir(mode, source, base / "cache", base / "data")

            self.assertEqual(folder(), game)
            self.assertIsNone(folder(mode="native"))
            self.assertIsNone(folder(source=""))
            unpacked = recomp.extracted_game_data_dir(base / "data")
            unpacked.mkdir(parents=True)
            (unpacked / "Psychonauts.exe").write_bytes(b"abc")
            self.assertEqual(folder(source=str(base / "setup_psychonauts.exe")), unpacked)

            recomp.recomp_binary_path(base / "cache").write_bytes(b"built before RECOMP_PLUGIN\0 had this version")
            self.assertIsNone(folder())

    def test_display_settings(self):
        with tempfile.TemporaryDirectory() as tmp:
            ini = Path(tmp) / "DisplaySettings.ini"
            self.assertEqual(recomp.display_environment(ini), {})
            ini.write_text("[DisplaySettings]\nFullScreen=true\nVSync=false\nGammaCorrection=1.25\n")
            self.assertEqual(recomp.display_environment(ini), {
                "PSY_RECOMP_FULLSCREEN": "1", "PSY_RECOMP_VSYNC": "0"})
            ini.write_text("FrameLimit=144\n")
            self.assertEqual(recomp.display_environment(ini)["PSY_FRAME_LIMIT"], "144")
            ini.write_text("FrameLimit=999\n")
            self.assertEqual(recomp.display_environment(ini)["PSY_FRAME_LIMIT"], "0")

    def test_launch_loads_multiplayer_and_leaves_the_game_folder_alone(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            game = self.make_recomp(base)
            library = base / core.RECOMP_LIBRARY
            display = base / "elsewhere.ini"
            display.write_text("VSync=false\n")
            home = {"HOME": str(base), "XDG_CACHE_HOME": str(base / "cache"), "XDG_DATA_HOME": str(base / "data"),
                    "PSYCHONAUTS_INI_PATH": str(display)}
            with mock.patch.dict(os.environ, home), \
                    mock.patch.object(core, "stage_so_for_host", return_value=library), \
                    mock.patch.object(core.subprocess, "Popen") as popen:
                core.launch_recomp(game, core.LauncherConfig(mode="host", name="Raz", lobby_password="secret"))
            command, env = popen.call_args.args[0], popen.call_args.kwargs["env"]
            saves = recomp.recomp_save_dir(base / "data")
            self.assertEqual(command[:3], [str(recomp.recomp_binary_path(base / "cache")), str(game), str(saves)])
            self.assertEqual(env["RECOMP_PLUGIN"], str(library))
            self.assertEqual(env["BRAIN_TUMBLER_MULTIPLAYER"], "1")   # without it, the library runs single player
            self.assertEqual(env["BRAIN_TUMBLER_MODE"], "host")
            self.assertEqual((saves / "DisplaySettings.ini").read_text(), "VSync=false\n")
            self.assertEqual(env["PSY_RECOMP_VSYNC"], "0")
            self.assertEqual(env["BRAIN_TUMBLER_PASSWORD"], "secret")
            self.assertNotIn("secret", " ".join(command))
            self.assertEqual([p.name for p in game.iterdir()], ["Psychonauts.exe"])

    def test_a_folder_that_was_asked_for_wins(self):
        asked, windows = Path("/games/asked for"), Path("/games/Windows copy")
        with mock.patch.multiple(starter, recomp_game_dir=mock.Mock(return_value=windows),
                                 known_game_dir=mock.Mock(return_value=asked), start_game=mock.Mock(return_value=None)), \
                mock.patch.object(discord_join, "register_launch_handler"):
            main([])
            starter.start_game.assert_called_with(windows, None, in_recomp=True)
            main(["--game-dir", str(asked)])
            starter.start_game.assert_called_with(asked, None, in_recomp=False)


if __name__ == "__main__":
    unittest.main()
