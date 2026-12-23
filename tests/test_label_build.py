"""Test builds must each show their own version, and still be offered newer releases."""

import importlib.util
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "psychonauts-launcher"))

from psychonauts_launcher.core.updater import is_version_outdated  # noqa: E402

spec = importlib.util.spec_from_file_location("label_build", ROOT / "scripts" / "label_build.py")
label_build = importlib.util.module_from_spec(spec)
spec.loader.exec_module(label_build)


class TestLabelBuild(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        for name in label_build.FILES:
            (self.root / name).parent.mkdir(parents=True, exist_ok=True)
            # GitHub labels its checkout before it runs this, so start from the plain version
            text = (ROOT / name).read_text(encoding="utf-8")
            (self.root / name).write_text(re.sub(r"\+\d+\.[0-9a-f]{7}", "", text, count=1), encoding="utf-8")

    def test_every_file_gets_the_same_label(self) -> None:
        product = self.root / next(iter(label_build.FILES))
        before = json.loads(product.read_text(encoding="utf-8"))["version"]
        version = label_build.label(self.root, "128", "7120afe0123")
        self.assertEqual(version, f"{before}+128.7120afe")
        for name in label_build.FILES:
            text = (self.root / name).read_text(encoding="utf-8")
            self.assertEqual(text.count("+128.7120afe"), 1, name)
        self.assertEqual(json.loads(product.read_text(encoding="utf-8"))["version"], version)
        with self.assertRaises(SystemExit):
            label_build.label(self.root, "129", "7120afe")

    def test_a_bad_label_changes_nothing(self) -> None:
        before = {name: (self.root / name).read_bytes() for name in label_build.FILES}
        for number, commit in (("", "7120afe"), ("1", ""), ("1", 'x"; true'), ("1.2", "7120afe")):
            with self.assertRaises(SystemExit):
                label_build.label(self.root, number, commit)
        for name in label_build.FILES:
            self.assertEqual((self.root / name).read_bytes(), before[name])

    def test_updates_ignore_the_label(self) -> None:
        self.assertFalse(is_version_outdated("v2.0.0-rc.1+128.7120afe", "v2.0.0-rc.1"))
        self.assertTrue(is_version_outdated("v2.0.0-rc.1+128.7120afe", "v2.0.0-rc.2"))
        self.assertTrue(is_version_outdated("v2.0.0-rc.1+128.7120afe", "v2.0.0"))
        self.assertFalse(is_version_outdated("v2.0.0+128.7120afe", "v2.0.0"))
        # Builds of the next version aren't offered this one's releases
        self.assertFalse(is_version_outdated("v2.1.0-alpha.0+128.7120afe", "v2.0.0"))
        self.assertTrue(is_version_outdated("v2.1.0-alpha.0+128.7120afe", "v2.1.0-beta.1"))

    def test_windows_and_mac_drop_the_label_too(self) -> None:
        # They read every digit after the dash, so the label would make a test version look newest
        cs = (ROOT / "psychonauts-launcher/platforms/windows/launcher/LauncherCore.cs").read_text(encoding="utf-8")
        swift = (ROOT / "psychonauts-launcher/platforms/macos/Sources/PsychonautsLauncherApp.swift").read_text(encoding="utf-8")
        self.assertRegex(cs, re.escape("TrimStart('v', 'V').Split('+')[0]"))
        self.assertRegex(swift, re.escape('of: "^[vV]|\\\\+.*$"'))


if __name__ == "__main__":
    unittest.main()
