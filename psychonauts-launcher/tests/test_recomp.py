"""Tests for Brain Tumbler Linux recomp helpers (installed folder + GOG offline installer)."""
import tempfile
import unittest
from pathlib import Path

from psychonauts_launcher.core import recomp


class RecompTests(unittest.TestCase):
    def test_engine_mode_parse(self) -> None:
        self.assertEqual(recomp.EngineMode.parse("native"), recomp.EngineMode.NATIVE)
        self.assertEqual(recomp.EngineMode.parse("recomp"), recomp.EngineMode.RECOMP)
        self.assertEqual(recomp.EngineMode.parse("RECOMP"), recomp.EngineMode.RECOMP)
        self.assertEqual(recomp.EngineMode.parse("other"), recomp.EngineMode.NATIVE)
        self.assertEqual(recomp.EngineMode.parse(None), recomp.EngineMode.NATIVE)

    def test_detect_gog_offline_installer_and_missing_parts(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            exe = root / "setup_psychonauts_2.2.0.13.exe"
            exe.write_bytes(b"installer")
            kind, path = recomp.detect_source(root)
            self.assertEqual(kind, recomp.SourceKind.GOG_MISSING_PARTS)
            self.assertEqual(path, exe)

            part1 = root / "setup_psychonauts_2.2.0.13-1.bin"
            part1.write_bytes(b"part1")
            # Still incomplete until -2.bin is present
            kind_partial, _ = recomp.detect_source(root)
            self.assertEqual(kind_partial, recomp.SourceKind.GOG_MISSING_PARTS)

            part2 = root / "setup_psychonauts_2.2.0.13-2.bin"
            part2.write_bytes(b"part2")
            kind2, path2 = recomp.detect_source(root)
            self.assertEqual(kind2, recomp.SourceKind.GOG_OFFLINE_INSTALLER)
            self.assertEqual(path2, exe)

            # Selecting the .exe directly works too
            kind3, path3 = recomp.detect_source(exe)
            self.assertEqual(kind3, recomp.SourceKind.GOG_OFFLINE_INSTALLER)
            self.assertEqual(path3, exe)

    def test_readiness_requires_innoextract_for_gog_installer(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            gog_dir = root / "gog"
            gog_dir.mkdir()
            (gog_dir / "setup_psychonauts_2.2.0.13.exe").write_bytes(b"exe")
            (gog_dir / "setup_psychonauts_2.2.0.13-1.bin").write_bytes(b"bin1")
            (gog_dir / "setup_psychonauts_2.2.0.13-2.bin").write_bytes(b"bin2")
            empty_bin = root / "empty_bin"
            empty_bin.mkdir()

            r = recomp.check_recomp_readiness(
                gog_dir,
                cache_home=root / "cache",
                data_home=root / "data",
                search_path=str(empty_bin),
            )
            self.assertEqual(r.source_kind, recomp.SourceKind.GOG_OFFLINE_INSTALLER)
            self.assertIn("innoextract", r.missing_tools)
            self.assertFalse(r.can_build)
            self.assertFalse(r.can_launch)

    def test_auto_detect_gog_installer_in_downloads(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            fake_home = Path(tmp)
            dl = fake_home / "Downloads"
            dl.mkdir()
            exe = dl / "setup_psychonauts_2.2.0.13.exe"
            exe.write_bytes(b"exe")
            (dl / "setup_psychonauts_2.2.0.13-1.bin").write_bytes(b"bin1")
            (dl / "setup_psychonauts_2.2.0.13-2.bin").write_bytes(b"bin2")
            detected = recomp.auto_detect_windows_source(home=fake_home)
            self.assertEqual(detected, exe)

    def test_launch_recomp_writes_display_settings_and_passes_env_and_args(self) -> None:
        import os
        from unittest import mock

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            cache = root / "cache"
            data = root / "data"
            game = root / "gog"
            game.mkdir()
            (game / "setup_psychonauts_2.2.0.13.exe").write_bytes(b"exe")
            (game / "setup_psychonauts_2.2.0.13-1.bin").write_bytes(b"bin1")
            (game / "setup_psychonauts_2.2.0.13-2.bin").write_bytes(b"bin2")

            bin_path = recomp.recomp_binary_path(cache)
            bin_path.parent.mkdir(parents=True, exist_ok=True)
            bin_path.write_text("#!/bin/sh\nexit 0\n", encoding="utf-8")
            os.chmod(bin_path, 0o755)
            recomp.extracted_game_data_dir(data).mkdir(parents=True, exist_ok=True)

            ini = "[DisplaySettings]\nScreenWidth=2560\nScreenHeight=1440\nFullScreen=true\n"
            with mock.patch("subprocess.Popen") as popen:
                recomp.launch_recomp(
                    game,
                    cache_home=cache,
                    data_home=data,
                    display_settings_ini=ini,
                    env_overrides={"PSY_RECOMP_FULLSCREEN": "1", "PSY_TWEAKS": "fix_raz_lines"},
                    extra_args=["-windowed"],
                )
            saves = recomp.recomp_save_dir(data)
            self.assertEqual((saves / "DisplaySettings.ini").read_text(encoding="utf-8"), ini)
            popen.assert_called_once()
            cmd = popen.call_args.args[0]
            self.assertEqual(cmd[-1], "-windowed")
            env = popen.call_args.kwargs["env"]
            self.assertEqual(env["PSY_RECOMP_FULLSCREEN"], "1")
            self.assertEqual(env["PSY_TWEAKS"], "fix_raz_lines")

    def test_parse_build_progress_monotonic_stages(self) -> None:
        cur = (0.02, "Starting")
        lines = [
            "Fetching pinned psychonauts-decomp commit 496bc79...",
            "Extracting GOG offline installer setup_psychonauts_2.2.0.13.exe...",
            "  game/Psychonauts.exe (4150272 B)... OK.",
            "Translating /tmp/Psychonauts.exe into private local C...",
            "Configuring and building native binary in /tmp/out...",
            "[ 20%] Building C object CMakeFiles/guest.dir/guest_00.c.o",
            "[ 80%] Building C object CMakeFiles/guest.dir/guest_50.c.o",
            "Built native recomp binary: /tmp/psychonauts",
        ]
        prev = 0.0
        for line in lines:
            cur = recomp.parse_build_progress(line, cur)
            self.assertGreater(cur[0], prev)
            prev = cur[0]
        self.assertGreaterEqual(cur[0], 0.95)


if __name__ == "__main__":
    unittest.main()
