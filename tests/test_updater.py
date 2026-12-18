"""Unit tests for GitHub Releases update checker and self-updater."""
from __future__ import annotations

import tempfile
import unittest
import zipfile
from pathlib import Path

from psychonauts_launcher.core.updater import (
    ReleaseUpdate,
    _build_windows_updater_script,
    _safe_extract_zip,
    can_self_install,
    is_trusted_github_url,
    is_version_outdated,
    parse_latest_release,
    parse_semver_tuple,
    safe_asset_filename,
)


class TestUpdater(unittest.TestCase):
    def test_semver_comparison(self) -> None:
        self.assertTrue(is_version_outdated("v0.2.0", "v0.3.0"))
        self.assertTrue(is_version_outdated("0.2.0-beta.1", "0.2.0"))
        self.assertTrue(is_version_outdated("v0.2.0-alpha.1", "v0.2.0-beta.1"))
        self.assertFalse(is_version_outdated("v0.3.0", "v0.3.0"))
        self.assertFalse(is_version_outdated("v0.3.0", "v0.2.9"))
        self.assertEqual(parse_semver_tuple("not-a-version"), (0, 0, 0, 0, 0))

    def test_trusted_github_url_validation(self) -> None:
        self.assertTrue(is_trusted_github_url("https://github.com/coreydwillis/psychonauts-launcher/releases"))
        self.assertTrue(is_trusted_github_url("https://objects.githubusercontent.com/some-asset"))
        self.assertFalse(is_trusted_github_url("http://github.com/coreydwillis/psychonauts-launcher/releases"))
        self.assertFalse(is_trusted_github_url("https://evil.example.com/github.com/file.flatpak"))
        self.assertFalse(is_trusted_github_url(""))

    def test_safe_asset_filename(self) -> None:
        self.assertEqual(safe_asset_filename("Psychonauts_Launcher_0.3.0_Linux.flatpak", "fb"), "Psychonauts_Launcher_0.3.0_Linux.flatpak")
        self.assertEqual(safe_asset_filename("../evil.flatpak", "fb"), "fb")
        self.assertEqual(safe_asset_filename("dir/file.flatpak", "fb"), "fb")
        self.assertEqual(safe_asset_filename(".hidden", "fb"), "fb")

    def test_parse_latest_release_selects_platform_asset_and_skips_drafts(self) -> None:
        releases = [
            {"tag_name": "v9.9.9", "draft": True, "assets": []},
            {
                "tag_name": "v0.3.0",
                "name": "Psychonauts Launcher 0.3.0",
                "body": "Modernization fixes",
                "html_url": "https://github.com/coreydwillis/psychonauts-launcher/releases/tag/v0.3.0",
                "prerelease": False,
                "assets": [
                    {
                        "name": "Psychonauts_Launcher_0.3.0_Linux.flatpak",
                        "browser_download_url": "https://github.com/coreydwillis/psychonauts-launcher/releases/download/v0.3.0/Psychonauts_Launcher_0.3.0_Linux.flatpak",
                    },
                    {
                        "name": "Psychonauts_Launcher_0.3.0_macOS.dmg",
                        "browser_download_url": "https://github.com/coreydwillis/psychonauts-launcher/releases/download/v0.3.0/Psychonauts_Launcher_0.3.0_macOS.dmg",
                    },
                    {
                        "name": "Psychonauts_Launcher_0.3.0_Windows.zip",
                        "browser_download_url": "https://evil.example.com/Psychonauts_Launcher_0.3.0_Windows.zip",
                    },
                ],
            },
        ]

        linux_upd = parse_latest_release(releases, "v0.2.0", asset_suffix=".flatpak")
        self.assertIsNotNone(linux_upd)
        assert linux_upd is not None
        self.assertEqual(linux_upd.tag, "v0.3.0")
        self.assertTrue(linux_upd.asset_name.endswith(".flatpak"))
        self.assertTrue(can_self_install(linux_upd, os_name="linux", flatpak=True))
        self.assertFalse(can_self_install(linux_upd, os_name="linux", flatpak=False))

        mac_upd = parse_latest_release(releases, "v0.2.0", asset_suffix=".dmg")
        self.assertIsNotNone(mac_upd)
        assert mac_upd is not None
        self.assertTrue(can_self_install(mac_upd, os_name="macos"))

        # Untrusted Windows asset URL must be rejected
        win_upd = parse_latest_release(releases, "v0.2.0", asset_suffix=".zip")
        self.assertIsNotNone(win_upd)
        assert win_upd is not None
        self.assertEqual(win_upd.asset_url, "")
        self.assertFalse(can_self_install(win_upd, os_name="windows"))

        # Up-to-date returns None
        self.assertIsNone(parse_latest_release(releases, "v0.3.0", asset_suffix=".flatpak"))

    def test_safe_extract_zip_blocks_zip_slip(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            zpath = Path(tmp) / "bad.zip"
            with zipfile.ZipFile(zpath, "w") as zf:
                zf.writestr("../../outside.txt", "nope")
            with zipfile.ZipFile(zpath, "r") as zf:
                with self.assertRaises(RuntimeError):
                    _safe_extract_zip(zf, Path(tmp) / "dest")

    def test_windows_updater_script_escapes_quotes(self) -> None:
        script = _build_windows_updater_script(
            Path("C:/Users/O'Brien/Update"),
            Path("C:/Program Files/O'Brien/Launcher"),
        )
        self.assertIn("O''Brien", script)
        self.assertIn("PsychonautsLauncher.exe", script)


if __name__ == "__main__":
    unittest.main()
