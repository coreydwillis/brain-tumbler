import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "launcher"))

from brain_tumbler_multiplayer import recomp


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


if __name__ == "__main__":
    unittest.main()
