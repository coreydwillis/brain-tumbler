"""Finding, checking and starting PsyCoopDX from the launcher."""
from __future__ import annotations

import hashlib
import io
import json
import unittest
from pathlib import Path
from unittest.mock import patch

from tests.isolation import IsolatedHome

from psychonauts_launcher.core import multiplayer, updater
from psychonauts_launcher.core.cli_bridge import main as bridge_main
from psychonauts_launcher.core.multiplayer import ModStatus
from psychonauts_launcher.core.settings import load_launcher_config

PACKAGE = b"not a real package"
DIGEST = hashlib.sha256(PACKAGE).hexdigest()


def releases(digest: str = f"sha256:{DIGEST}") -> list[dict]:
    base = "https://github.com/coreydwillis/brain-tumbler/releases/download/v1.9.0/"
    names = ["PsyCoopDX_1.9.0_Linux.flatpak", "PsyCoopDX_1.9.0_Linux_amd64.deb"]
    return [
        {"tag_name": "v2.0.0-beta.1", "prerelease": True, "assets": []},
        {"tag_name": "v1.9.0",
         "assets": [{"name": n, "browser_download_url": base + n, "digest": digest} for n in names]},
        {"tag_name": "v1.8.0", "assets": []},
    ]


class FakeOpener:
    def __init__(self, body: bytes):
        self.body = body

    def open(self, _request, timeout=0):
        return io.BytesIO(self.body)


class TestMultiplayer(IsolatedHome, unittest.TestCase):
    def serve(self, body: bytes):
        return patch.object(updater, "_trusted_opener", return_value=FakeOpener(body))

    def release(self, suffix: str = ".flatpak", digest: str = f"sha256:{DIGEST}"):
        with self.serve(json.dumps(releases(digest)).encode()):
            found = multiplayer.latest_mod_release(suffix)
        assert found is not None
        return found

    def make_flatpak(self, version: str) -> None:
        share = Path.home() / ".local/share/flatpak/app" / multiplayer.MOD_APP_ID / "current/active/files/share/metainfo"
        share.mkdir(parents=True)
        (share / f"{multiplayer.MOD_APP_ID}.metainfo.xml").write_text(
            f'<component><releases><release version="{version}"/><release version="1.2.0"/></releases></component>',
            encoding="utf-8",
        )

    def test_finds_an_installed_flatpak_and_its_version(self) -> None:
        with patch.object(multiplayer.shutil, "which", return_value=None):
            self.assertFalse(multiplayer.mod_status(flatpak=False).installed)
            self.make_flatpak("1.10.0")
            self.assertEqual(multiplayer.mod_status(flatpak=False), ModStatus("flatpak", "1.10.0"))
        self.assertEqual(multiplayer.mod_status(flatpak=True), ModStatus("flatpak", "1.10.0"))

    def test_newest_stable_release_for_this_system(self) -> None:
        release = self.release(".deb")
        self.assertEqual((release.tag, release.asset_name), ("v1.9.0", "PsyCoopDX_1.9.0_Linux_amd64.deb"))
        self.assertEqual(release.sha256, DIGEST)
        self.assertTrue(multiplayer.is_outdated(ModStatus("native", "1.8.0"), release))
        self.assertFalse(multiplayer.is_outdated(ModStatus("native", "1.9.0"), release))
        self.assertFalse(multiplayer.is_outdated(ModStatus(), release))
        self.assertEqual(self.release("").asset_url, "")

    def test_package_kind_follows_the_system(self) -> None:
        def on(*commands):
            return patch.object(multiplayer.shutil, "which", side_effect=lambda c: f"/usr/bin/{c}" if c in commands else None)

        with on("flatpak", "apt-get"):
            self.assertEqual(multiplayer.package_suffix(ModStatus(), flatpak=False), ".flatpak")
            self.assertEqual(multiplayer.package_suffix(ModStatus("native", "1.8.0"), flatpak=False), ".deb")
        with on("apt-get"):
            self.assertEqual(multiplayer.package_suffix(ModStatus(), flatpak=False), ".deb")
        with on("pacman"):
            self.assertEqual(multiplayer.package_suffix(ModStatus(), flatpak=False), "")
            self.assertEqual(multiplayer.package_suffix(ModStatus(), flatpak=True), ".flatpak")

    def test_only_a_matching_download_is_kept(self) -> None:
        with patch.object(multiplayer, "is_flatpak", return_value=True):
            with self.serve(PACKAGE):
                package = multiplayer.install_mod(self.release_unserved())
            assert package is not None
            self.assertEqual(package.read_bytes(), PACKAGE)
            self.assertIn(str(package), multiplayer.install_command(package))
            with self.serve(b"something else"), self.assertRaisesRegex(RuntimeError, "doesn't match"):
                multiplayer.install_mod(self.release_unserved())
            self.assertEqual(list(package.parent.glob("PsyCoopDX_*")), [])
        with self.assertRaisesRegex(RuntimeError, "no PsyCoopDX download"):
            multiplayer.install_mod(self.release(digest=""))

    def release_unserved(self):
        found = updater.parse_latest_release(
            releases(), "", include_prereleases=False, asset_suffix=".flatpak",
            asset_prefixes=("psycoopdx",), repo=multiplayer.MOD_REPO,
        )
        assert found is not None
        return found

    def test_a_release_too_old_for_the_flatpak_is_refused(self) -> None:
        old = updater.ReleaseUpdate("v1.8.0", "", "", "", "PsyCoopDX_1.8.0_Linux.flatpak", "https://github.com/x", sha256=DIGEST)
        with patch.object(multiplayer, "is_flatpak", return_value=True):
            with self.assertRaisesRegex(RuntimeError, "isn't out yet"):
                multiplayer.install_mod(old)
        multiplayer.check_release_starts(old, flatpak=False)

    def test_start_command(self) -> None:
        self.assertEqual(
            multiplayer.mod_command(ModStatus("native"), "/games/My Game"),
            ["psycoopdx-launcher", "--game-dir", "/games/My Game"],
        )
        self.assertEqual(
            multiplayer.mod_command(ModStatus("flatpak"), "/games/P"),
            ["flatpak", "run", "--filesystem=/games/P", multiplayer.MOD_APP_ID, "--game-dir", "/games/P"],
        )
        self.assertTrue(multiplayer.needs_newer_mod(ModStatus("flatpak", "1.8.0"), flatpak=True))
        self.assertFalse(multiplayer.needs_newer_mod(ModStatus("flatpak", "1.9.0"), flatpak=True))
        self.assertFalse(multiplayer.needs_newer_mod(ModStatus("flatpak", "1.8.0"), flatpak=False))

    def test_an_unreadable_version_is_asked_about(self) -> None:
        self.assertTrue(multiplayer.version_unknown(ModStatus("flatpak"), flatpak=True))
        self.assertFalse(multiplayer.version_unknown(ModStatus("flatpak", "1.9.0"), flatpak=True))
        self.assertFalse(multiplayer.version_unknown(ModStatus("flatpak"), flatpak=False))
        self.assertFalse(multiplayer.version_unknown(ModStatus(""), flatpak=True))

    def test_choice_is_saved(self) -> None:
        self.assertFalse(load_launcher_config()["multiplayer"])
        with patch("sys.stdout", io.StringIO()):
            self.assertEqual(bridge_main(["save", json.dumps({"multiplayer": True})]), 0)
        self.assertTrue(load_launcher_config()["multiplayer"])


if __name__ == "__main__":
    unittest.main()
