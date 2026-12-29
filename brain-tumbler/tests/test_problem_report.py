"""A problem report leaves out private details, in the same way on all three systems."""
from __future__ import annotations

import json
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.isolation import IsolatedHome

from brain_tumbler.core import problem_report
from brain_tumbler.core.controls import ControlSettings
from brain_tumbler.core.fixes import ModernizationFixes
from brain_tumbler.core.gameplay import GameplaySettings
from brain_tumbler.core.graphics import EnhancedGraphicsSettings
from brain_tumbler.core.settings import launcher_config_path

ROOT = Path(__file__).resolve().parents[1]
RULES = ROOT / "brain_tumbler/core/problem-report.json"
FILE = ROOT / "tests/problem-report.json"
EXAMPLE = json.loads(FILE.read_text(encoding="utf-8"))
EXPECTED = [
    *(after for _before, after in EXAMPLE["clean"]),
    EXAMPLE["without_names"],
    EXAMPLE["last_three"],
    EXAMPLE["changed"],
    "None",
    problem_report.INTRO + "\n" + EXAMPLE["report"],
]


def _csc() -> str | None:
    if found := shutil.which("mcs"):
        return found
    framework = Path(os.environ.get("WINDIR", "")) / "Microsoft.NET/Framework/v4.0.30319/csc.exe"
    return str(framework) if os.name == "nt" and framework.is_file() else None


class SameOnEverySystem(unittest.TestCase):
    maxDiff = None

    def test_linux(self) -> None:
        home = EXAMPLE["home"]
        pairs = {name: [tuple(p) for p in EXAMPLE[name]] for name in ("facts", "sections")}
        self.assertEqual([
            *(problem_report.clean(before, home) for before, _after in EXAMPLE["clean"]),
            problem_report.without_names(EXAMPLE["log"]),
            problem_report.last_lines(EXAMPLE["long"], 3),
            problem_report.changed_settings(EXAMPLE["config"]),
            problem_report.changed_settings({}),
            problem_report.compose(pairs["facts"], pairs["sections"], home),
        ], EXPECTED)

    @unittest.skipUnless(_csc(), "no C# compiler")
    def test_windows(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            program, out = Path(folder) / "report.exe", Path(folder) / "out.json"
            subprocess.run([
                _csc(), "/nologo", "/target:exe", f"/out:{program}", "/reference:System.Core.dll",
                f"/resource:{RULES},problem-report.json",
                str(ROOT / "platforms/windows/launcher/ProblemReport.cs"), str(ROOT / "platforms/windows/common/MiniJson.cs"),
                str(ROOT / "tests/native/ReadReport.cs"),
            ], check=True, capture_output=True, text=True)
            subprocess.run([*([] if os.name == "nt" else ["mono"]), str(program), str(FILE), str(out)], check=True)
            self.assertEqual(json.loads(out.read_text(encoding="utf-8")), EXPECTED)

    @unittest.skipUnless(os.name != "nt" and shutil.which("swiftc"), "no Swift compiler")
    def test_macos(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            program = Path(folder) / "report"
            subprocess.run([
                "swiftc", "-o", str(program), str(ROOT / "platforms/macos/Sources/ProblemReport.swift"),
                str(ROOT / "tests/native/read_report.swift"),
            ], check=True)
            done = subprocess.run([str(program), str(RULES), str(FILE)], check=True, capture_output=True)
            self.assertEqual(json.loads(done.stdout), EXPECTED)


class Rules(unittest.TestCase):
    def test_every_rule_has_an_example(self) -> None:
        for rule in problem_report.RULES["remove"]:
            find = re.compile(rule["find"], re.IGNORECASE)
            self.assertTrue(any(find.search(before) for before, _after in EXAMPLE["clean"]), rule)

    def test_what_is_left_out_stays_the_same_when_read_again(self) -> None:
        for _before, after in EXAMPLE["clean"]:
            self.assertEqual(problem_report.clean(after), after)

    def test_the_settings_are_a_new_install_s(self) -> None:
        controls = ControlSettings().to_dict()
        del controls["keyboard_bindings"], controls["gamepad_bindings"]
        self.assertEqual(problem_report.RULES["settings"], {
            "enhanced_graphics": EnhancedGraphicsSettings.recommended().to_dict(),
            "controls": controls,
            "gameplay": GameplaySettings().to_dict(),
            "fixes": ModernizationFixes().to_dict(),
        })

    def test_store_detects_pc_cd_variants(self) -> None:
        from unittest.mock import patch

        self.assertEqual(problem_report.store(""), "Not found")
        with tempfile.TemporaryDirectory() as tmp:
            game_dir = Path(tmp)
            self.assertEqual(problem_report.store(str(game_dir)), "Unknown store")
            (game_dir / "Psychonauts.exe").write_bytes(b"placeholder")
            with patch.object(problem_report, "_sha256_file", return_value=problem_report._PC_CD_UNPATCHED_EXE_SHA256):
                self.assertEqual(problem_report.store(str(game_dir)), "PC CD (unpatched)")
            with patch.object(problem_report, "_sha256_file", return_value=problem_report._PC_CD_104_EXE_SHA256):
                self.assertEqual(problem_report.store(str(game_dir)), "PC CD (1.04)")
            with patch.object(problem_report, "_sha256_file", return_value="0" * 64):
                self.assertEqual(problem_report.store(str(game_dir)), "Unknown store")

    def test_the_game_marks_its_log_the_same_way(self) -> None:
        source = ROOT.parent / "src"
        mark = re.search(r'kMark = "([^"]+)"', (source / "core/log_names.h").read_text(encoding="utf-8")).group(1)
        self.assertEqual(problem_report.RULES["session_without_names"], mark + " ---")
        for name in ("core/dll_main.cpp", "adapter/linux_preload_adapter.cpp", "adapter/macos_dylib_adapter.cpp",
                     "adapter/recomp_adapter.cpp"):
            text = (source / name).read_text(encoding="utf-8")
            self.assertIn('"\\n' + problem_report.RULES["session"] + '"', text, name)
            self.assertIn('<< LogNames::kMark << " ---\\n"', text, name)


@unittest.skipIf(os.name == "nt", "Linux's files")
class MadeOnLinux(IsolatedHome, unittest.TestCase):
    def test_a_whole_report(self) -> None:
        data = Path.home() / ".local/share"
        for folder in ("brain-tumbler-multiplayer", "Psychonauts"):
            (data / folder).mkdir(parents=True)
        (data / "brain-tumbler-multiplayer/brain-tumbler.log").write_text(EXAMPLE["log"], encoding="utf-8")
        (data / "Psychonauts/psygraphics.log").write_text(f"loaded from {Path.home()}/x\n", encoding="utf-8")
        launcher_config_path().write_text(json.dumps(EXAMPLE["config"]), encoding="utf-8")
        report = problem_report.make("9.9.9", EXAMPLE["config"], package="Flatpak")
        self.assertIn("Brain Tumbler: 9.9.9 (Flatpak)\n", report)
        self.assertIn("gameplay.gravity: 50\n", report)
        self.assertIn("Player 2 joined the game!", report)
        self.assertNotIn(str(Path.home()), report)
        self.assertNotRegex(report, r"(?i)\bsam\b")
        self.assertNotIn("secret", report)

    def test_without_any_logs(self) -> None:
        self.assertIn("Game: Not found", problem_report.make("9.9.9", {}))


if __name__ == "__main__":
    unittest.main()
