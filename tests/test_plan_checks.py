"""CI Build may only report the checks that main requires after the builds a change needs. See scripts/plan_checks.py."""

import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import plan_checks  # noqa: E402

CODE = [("M", "src/core/session.cpp")]
TEXT = [("M", "README.md"), ("A", "docs/new.md"), ("D", "docs/old.md"), ("M", ".github/release-notes.md")]


def pull_request(action, draft, files, label=""):
    return plan_checks.plan("pull_request", {"action": action, "pull_request": {"draft": draft}, "label": {"name": label}}, files)


class Plan(unittest.TestCase):
    def test_builds_wait_for_a_word(self):
        for action, draft, label, mode in (
            ("opened", True, "", "quick"),
            ("reopened", True, "", "quick"),
            ("synchronize", True, "", "quick"),
            ("synchronize", False, "", "quick"),
            ("something new", False, "", "quick"),
            ("opened", False, "", "full"),
            ("reopened", False, "", "full"),
            ("ready_for_review", False, "", "full"),
            ("labeled", True, "build", "full"),
            ("labeled", False, "build", "full"),
            ("labeled", False, "bug", "none"),
        ):
            with self.subTest(action=action, draft=draft, label=label):
                result = pull_request(action, draft, CODE, label)
                self.assertEqual(result["mode"], mode)
                self.assertEqual(result["checks"] == list(plan_checks.REQUIRED), mode == "full")
                self.assertEqual(bool(set(result["checks"]) & set(plan_checks.REQUIRED)), mode == "full")

    def test_text_builds_nothing(self):
        for draft in (True, False):
            result = pull_request("synchronize", draft, TEXT)
            self.assertEqual(result["mode"], "full")
            self.assertFalse(any(result[name] for name in ("linux", "windows", "macos", "flatpak")))
        # Another label's run isn't a build, even for text
        self.assertEqual(pull_request("labeled", False, TEXT, "bug")["mode"], "none")

    def test_only_what_a_change_can_affect(self):
        def systems(*names, status="M"):
            found = plan_checks.affected([(status, name) for name in names])
            return " ".join(name for name, needed in found.items() if needed)

        self.assertEqual(systems("src/core/session.cpp"), "linux windows macos")
        self.assertEqual(systems("a file nobody thought of"), "linux windows macos")
        self.assertEqual(systems("platforms/macos/build.sh", "docs/museum.md"), "macos")
        self.assertEqual(systems("brain-tumbler/platforms/windows/build.ps1"), "windows")
        self.assertEqual(systems("brain-tumbler/platforms/shared/product.json"), "linux windows macos")
        self.assertEqual(systems("brain-tumbler/platforms/windows/build.ps1", "platforms/macos/build.sh"), "windows macos")
        self.assertEqual(systems("brain-tumbler/packaging/flatpak.sh"), "linux flatpak")
        self.assertEqual(systems(".github/workflows/build.yml"), "linux windows macos flatpak")
        # The packages contain it
        self.assertEqual(systems("CREDITS.md", status="D"), "linux windows macos")
        self.assertEqual(" ".join(name for name, needed in plan_checks.affected(None).items() if needed), "linux windows macos flatpak")

    def test_main(self):
        self.assertEqual(plan_checks.plan("push", {}, None)["mode"], "full")
        self.assertTrue(plan_checks.plan("push", {}, None)["flatpak"])
        self.assertEqual(plan_checks.plan("push", {}, None, tested=True)["mode"], "none")
        self.assertEqual(plan_checks.plan("workflow_dispatch", {}, None)["mode"], "full")


class RequiredNames(unittest.TestCase):
    def test_no_other_job_has_a_required_name(self):
        for workflow in (ROOT / ".github/workflows").glob("*.yml"):
            text = workflow.read_text(encoding="utf-8")
            for name in plan_checks.REQUIRED:
                self.assertNotRegex(text, rf"(?m)^  {name}:|^\s+(- )?(name|check):.*{name}", workflow.name)

    def test_same_names_everywhere(self):
        script = (ROOT / "scripts/already_tested.sh").read_text(encoding="utf-8")
        names = re.search(r"^required='\[(.+)\]'$", script, re.M)[1]
        self.assertEqual(tuple(name.strip(' "') for name in names.split(",")), plan_checks.REQUIRED)

    def test_the_report_always_runs(self):
        build = (ROOT / ".github/workflows/build.yml").read_text(encoding="utf-8")
        report = build[build.index("\n  report:"):]
        self.assertIn("\n    if: always()\n", report)
        self.assertIn("\n    needs: [plan, linux-core, linux-packages, launcher]\n", report)


if __name__ == "__main__":
    unittest.main()
