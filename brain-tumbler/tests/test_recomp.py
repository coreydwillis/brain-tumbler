"""Tests for Brain Tumbler Linux recomp helpers (installed folder + GOG offline installer)."""
import os
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

from brain_tumbler.core import recomp
from brain_tumbler.core.controls import ControlSettings
from brain_tumbler.core.fixes import ModernizationFixes
from brain_tumbler.core.gameplay import GameplaySettings
from brain_tumbler.core.graphics import EnhancedGraphicsSettings, build_graphics_env_vars
from brain_tumbler.core.settings import DisplaySettings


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

    def test_missing_tools_and_the_command_that_installs_them(self) -> None:
        installed = {*recomp.REQUIRED_TOOLS, "innoextract"}
        with (
            tempfile.TemporaryDirectory() as tmp,
            mock.patch.object(recomp.shutil, "which", lambda tool, path=None: tool if tool in installed else None),
            mock.patch.object(recomp, "find_spec", return_value=object()),
        ):
            include = Path(tmp)
            for header, _, _ in recomp.REQUIRED_HEADERS.values():
                (include / header).parent.mkdir(parents=True, exist_ok=True)
                (include / header).touch()
            self.assertEqual(recomp.missing_tools(False, include_dir=include), ())
            self.assertEqual(recomp.missing_tools(True, include_dir=include), ("unar",))
            installed.add("unrar")
            self.assertEqual(recomp.missing_tools(True, include_dir=include), ())
            (include / "shaderc/shaderc.h").unlink()
            self.assertEqual(recomp.missing_tools(True, include_dir=include), ("shaderc",))

            missing = ("pkg-config", "clang", "clang++", "python venv", "unar", "libxi", "libpulse")
            self.assertIsNone(recomp.install_command(missing))
            installed.add("pacman")
            self.assertEqual(recomp.install_command(missing), "sudo pacman -S --needed pkgconf clang python unarchiver libxi libpulse")
            installed.add("apt-get")
            self.assertEqual(recomp.install_command(missing), "sudo apt install pkg-config clang python3-venv unar libxi-dev libpulse-dev")

    def test_flatpak_builds_with_its_own_tools(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tools = Path(tmp)
            env = recomp.build_environment(tools)
            self.assertTrue(env["PATH"].startswith(f"{tools}/usr/bin:"))
            self.assertEqual((env["RECOMP_CC"], env["RECOMP_CXX"]), ("gcc", "g++"))
            self.assertIsNone(recomp.build_environment(tools / "missing"))
            with mock.patch.object(recomp, "FLATPAK_TOOLS", tools):
                self.assertEqual(recomp.missing_tools(True, search_path="", include_dir=tools), ())

    def test_auto_detect_uses_the_given_downloads_folder(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            dl = Path(tmp) / "Téléchargements"
            dl.mkdir()
            exe = dl / "setup_psychonauts_2.2.0.13.exe"
            for name in (exe.name, f"{exe.stem}-1.bin", f"{exe.stem}-2.bin"):
                (dl / name).write_bytes(b"x")
            self.assertIsNone(recomp.auto_detect_windows_source(home=Path(tmp)))
            self.assertEqual(recomp.auto_detect_windows_source(home=Path(tmp), downloads=dl), exe)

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

    def test_single_player_gets_every_option(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            cache, data, game = root / "cache", root / "data", root / "Windows copy"
            game.mkdir()
            (game / "Psychonauts.exe").write_bytes(b"exe")
            binary = recomp.recomp_binary_path(cache)
            binary.parent.mkdir(parents=True)
            library = root / "libbraintumbler_recomp.so"
            graphics = EnhancedGraphicsSettings(lod_mode="ultra", fov_override=95)

            def play(cut_level: str = "") -> dict[str, str]:
                with mock.patch.object(recomp, "find_library", return_value=library), mock.patch("subprocess.Popen") as popen:
                    recomp.play(
                        game, DisplaySettings(screen_width=2560, fullscreen=True), ModernizationFixes(),
                        ControlSettings(controller_prompts="playstation", controller_swap_abxy=True),
                        graphics, GameplaySettings(unlimited_lives=True), cut_level, cache_home=cache, data_home=data)
                return popen.call_args.kwargs["env"]

            with mock.patch.dict(os.environ, {"BRAIN_TUMBLER_MULTIPLAYER": "1", "RECOMP_PLUGIN": "/another"}):
                binary.write_bytes(b"\x7fELF RECOMP_PLUGIN\0 of an older build")
                binary.chmod(0o755)
                old = play()
                with self.assertRaisesRegex(RuntimeError, "Rebuild"):
                    play("museum")
                binary.write_bytes(b"\x7fELF " + recomp.PLUGIN_VERSION)
                binary.chmod(0o755)
                env = play()
                museum = play("museum")
                present, library = library, None
                with self.assertRaisesRegex(RuntimeError, "missing"):  # rather than without the options
                    play()
                library = present
            self.assertNotIn("RECOMP_PLUGIN", old)  # it would refuse to start
            self.assertEqual(env["RECOMP_PLUGIN"], str(library))
            self.assertNotIn("BRAIN_TUMBLER_MULTIPLAYER", env)
            for name, value in build_graphics_env_vars(graphics).items():
                self.assertEqual(env[name], value)
            self.assertEqual((env["PSY_CAM_NO_AUTO_LEVEL"], env["PSY_CTRL_SWAP_ABXY"]), ("1", "1"))
            self.assertEqual((env["PSY_RECOMP_FULLSCREEN"], env["PSY_RECOMP_VSYNC"]), ("1", "0"))
            self.assertEqual(env["PSY_TWEAKS"], "shared_brain,unlimited_lives,fix_raz_lines,fix_boyd_items,fix_fred_props,fix_cleaver_fire,fix_start_camera")
            self.assertEqual(museum["PSY_TWEAKS"], "cut_level_museum," + env["PSY_TWEAKS"])
            saves = recomp.recomp_save_dir(data)
            self.assertIn("ScreenWidth=2560", (saves / "DisplaySettings.ini").read_text(encoding="utf-8"))
            self.assertTrue((saves / "WorkResource/Textures/Icons/UI_Icons/button_a.tga").is_file())
            self.assertEqual([path.name for path in game.iterdir()], ["Psychonauts.exe"])

    def test_build_outdated_until_built_from_the_pinned_commit(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            cache = Path(td)
            self.assertFalse(recomp.is_build_outdated(cache))  # nothing built yet
            binary = recomp.recomp_binary_path(cache)
            binary.parent.mkdir(parents=True)
            binary.write_bytes(b"x")
            self.assertTrue(recomp.is_build_outdated(cache))
            recomp.build_commit_path(cache).write_text(recomp.PINNED_DECOMP_COMMIT + "\n")
            self.assertFalse(recomp.is_build_outdated(cache))
            source = recomp.decomp_repo_dir(cache)
            source.mkdir(parents=True)
            unfinished = binary.with_name("psychonauts.new")
            unfinished.write_bytes(b"x")
            recomp.clear_build_cache(cache)
            self.assertFalse(source.exists())
            self.assertFalse(unfinished.exists())
            self.assertTrue(binary.exists())

    def test_what_an_older_build_can_still_start(self) -> None:
        self.assertEqual(recomp.update_offer(supports_library=True, multiplayer=True).play_label, "Play This Build")
        self.assertEqual(recomp.update_offer(supports_library=True, cut_level=True).play_label, "Play This Build")
        self.assertEqual(recomp.update_offer(supports_library=False).play_label, "Play This Build")
        self.assertIn("gameplay options", recomp.update_offer(supports_library=False).text)
        self.assertEqual(recomp.update_offer(supports_library=False, cut_level=True).play_label, "")
        self.assertEqual(recomp.update_offer(supports_library=False, multiplayer=True).play_label, "")
        self.assertEqual(
            recomp.update_offer(supports_library=False, multiplayer=True, has_original=True).play_label, "Play the Original")

    @unittest.skipIf(os.name == "nt", "Recomp builds run on Linux and macOS")
    def test_cancel_stops_everything_the_build_started(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            tools = root / "bin"
            tools.mkdir()
            # Stands in for git: starts a program of its own and waits on it, as a compiler run does
            git = tools / "git"
            git.write_text("#!/bin/sh\necho working\nsleep 60 &\necho $! > \"$CHILD_FILE\"\nwait\n")
            git.chmod(0o755)
            child_file = root / "child"
            job = recomp.BuildJob()
            env = {"PATH": f"{tools}:{os.environ['PATH']}", "CHILD_FILE": str(child_file)}

            def on_log(line: str) -> None:
                if line.strip() == "working":
                    for _ in range(200):
                        if child_file.exists() and child_file.read_text().strip():
                            break
                        time.sleep(0.01)
                    job.cancel()

            with mock.patch.dict(os.environ, env):
                started = time.monotonic()
                ok, message = recomp.build_recomp_local(
                    root, on_log=on_log, job=job, cache_home=root / "cache", data_home=root / "data"
                )
            self.assertFalse(ok)
            self.assertEqual(message, "Build cancelled.")
            self.assertLess(time.monotonic() - started, 30)  # the output pipe closed, so the child is gone too
            self.assertFalse(recomp.build_commit_path(root / "cache").exists())

    @unittest.skipIf(os.name == "nt", "Recomp builds run on Linux and macOS")
    def test_build_fails_cleanly_when_its_version_cannot_be_saved(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            cache = root / "cache"
            tools = root / "bin"
            tools.mkdir()
            git = tools / "git"
            git.write_text("#!/bin/sh\nexit 0\n")
            git.chmod(0o755)
            script = recomp.decomp_repo_dir(cache) / "recomp" / "build_recomp.sh"
            script.parent.mkdir(parents=True)
            script.write_text('echo built > "$2"\n')
            recomp.build_commit_path(cache).mkdir(parents=True)  # a folder in the way, so the write fails
            with mock.patch.dict(os.environ, {"PATH": f"{tools}:{os.environ['PATH']}"}):
                ok, message = recomp.build_recomp_local(root, cache_home=cache, data_home=root / "data")
            self.assertFalse(ok)
            self.assertIn("version couldn't be saved", message)
            self.assertTrue(recomp.recomp_binary_path(cache).exists())

    def test_start_fresh_deletes_builds_but_not_saves_or_the_game(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            cache, data = Path(tmp) / "cache", Path(tmp) / "data"
            game = Path(tmp) / "game" / "Psychonauts.exe"
            save = recomp.recomp_save_dir(data) / "Profiles" / "save"
            unpacked = recomp.extracted_game_data_dir(data) / "Psychonauts.exe"
            made = [
                recomp.decomp_repo_dir(cache) / "file", recomp.recomp_binary_path(cache),
                recomp.build_commit_path(cache), recomp.recomp_binary_path(cache).with_name("psychonauts.new"),
            ]

            def fill() -> None:
                for path in (*made, unpacked, save, game):
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_bytes(b"x")

            self.assertFalse(recomp.has_earlier_work(cache, data))
            recomp.delete_earlier_work(None, cache, data)  # nothing there yet
            fill()
            self.assertTrue(recomp.has_earlier_work(cache, data))
            with mock.patch.object(recomp, "is_supported_windows_exe", return_value=True):
                recomp.delete_earlier_work(game.parent, cache, data)
            self.assertFalse(recomp.has_earlier_work(cache, data))
            self.assertFalse(any(path.exists() for path in (*made, unpacked)))
            self.assertTrue(save.exists() and game.exists())

            # The unpacked files could be the only copy if they were chosen, or nothing usable was
            fill()
            for chosen in (None, Path(tmp) / "gone", game.parent):
                recomp.delete_earlier_work(chosen, cache, data)
                self.assertTrue(unpacked.exists(), chosen)
            with mock.patch.object(recomp, "is_supported_windows_exe", return_value=True):
                for chosen in (unpacked.parent, unpacked):
                    recomp.delete_earlier_work(chosen, cache, data)
                    self.assertTrue(unpacked.exists(), chosen)
            self.assertFalse(any(path.exists() for path in made))

    def test_parse_build_progress_monotonic_stages(self) -> None:
        cur = (0.02, "Starting")
        lines = [
            "Fetching pinned psychonauts-decomp commit 496bc79...",
            "Extracting GOG offline installer setup_psychonauts_2.2.0.13.exe...",
            "  game/Psychonauts.exe (4150272 B)... OK.",
            "Translating /tmp/Psychonauts.exe into private local C...",
            "Translated 1%",
            "Translated 99%",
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
