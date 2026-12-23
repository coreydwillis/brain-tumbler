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

    def test_an_update_replaces_the_copy_that_is_running(self) -> None:
        app = "app/io.github.coreydwillis.PsychonautsLauncher/x86_64/stable/abc/files"
        self._info(f"/var/lib/flatpak/{app}")
        self.assertEqual(
            flatpak.update_command("/home/raz/my updates/a.flatpak", self.root),
            "flatpak install --system -y --reinstall '/home/raz/my updates/a.flatpak'",
        )
        self._info(f"/home/raz/.local/share/flatpak/{app}")
        self.assertIn(" --user ", flatpak.update_command("a.flatpak", self.root))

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
