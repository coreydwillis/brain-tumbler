from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from psychonauts_launcher.core import flatpak


class TestFlatpak(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def _info(self, app_path: str) -> None:
        (self.root / ".flatpak-info").write_text(
            f"[Application]\nname=io.github.coreydwillis.PsychonautsLauncher\n\n[Instance]\napp-path={app_path}\n", encoding="utf-8"
        )

    def _file(self, path: str) -> None:
        (self.root / path).parent.mkdir(parents=True, exist_ok=True)
        (self.root / path).write_text("x", encoding="utf-8")

    def test_branch(self) -> None:
        self.assertEqual(flatpak.branch(self.root), "stable")
        (self.root / ".flatpak-info").write_text("[Instance]\nbranch=beta\napp-path=/x\n", encoding="utf-8")
        self.assertEqual(flatpak.branch(self.root), "beta")

    def test_progress_covers_every_part(self) -> None:
        self.assertEqual(flatpak.percent({}), 0)
        self.assertEqual(flatpak.percent({"n_ops": 2, "op": 1, "progress": 50}), 75)
        self.assertEqual(flatpak.percent({"n_ops": 1, "op": 1, "progress": 100}), 100)

    def test_update_problems_say_what_to_do(self) -> None:
        self.assertIn("app store", flatpak.update_problem("org.freedesktop.DBus.Error.NotSupported", "x"))
        self.assertIn("privacy settings", flatpak.update_problem("org.freedesktop.DBus.Error.AccessDenied", "x"))
        self.assertEqual(flatpak.update_problem("org.freedesktop.DBus.Error.Failed", "No space left"), "No space left")

    def test_missing_parts(self) -> None:
        self.assertEqual(flatpak.missing_parts(self.root), [])  # not a Flatpak
        self._info("/var/lib/flatpak/app")
        gl64, lib32 = "usr/lib/x86_64-linux-gnu/GL", "app/lib/i386-linux-gnu"
        self._file(f"{gl64}/default/lib/libGL.so")
        self.assertEqual(
            flatpak.missing_parts(self.root),
            ["org.freedesktop.Platform.Compat.i386//25.08", "org.freedesktop.Platform.GL32.default//25.08"],
        )
        self._file(f"{lib32}/ld-linux.so.2")
        self._file(f"{lib32}/GL/default/lib/libGL.so")
        self.assertEqual(flatpak.missing_parts(self.root), [])
        self._file(f"{gl64}/nvidia-580-95-05/lib/libGL.so")
        self.assertEqual(flatpak.missing_parts(self.root), ["org.freedesktop.Platform.GL32.nvidia-580-95-05//1.4"])


if __name__ == "__main__":
    unittest.main()
