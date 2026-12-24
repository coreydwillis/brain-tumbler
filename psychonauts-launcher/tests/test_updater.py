"""Unit tests for GitHub Releases update checker and self-updater."""
from __future__ import annotations

import json
import tempfile
import unittest
import zipfile
from dataclasses import replace
from pathlib import Path
from unittest import mock

from psychonauts_launcher.core.updater import (
    _download_asset,
    ReleaseUpdate,
    _build_windows_updater_script,
    _safe_extract_zip,
    can_self_install,
    check_for_update,
    describe_update,
    is_trusted_github_url,
    is_version_outdated,
    parse_latest_release,
    parse_semver_tuple,
    safe_asset_filename,
    wants_test_versions,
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
        self.assertTrue(is_trusted_github_url("https://github.com/coreydwillis/brain-tumbler/releases"))
        self.assertTrue(is_trusted_github_url("https://objects.githubusercontent.com/some-asset"))
        self.assertFalse(is_trusted_github_url("http://github.com/coreydwillis/brain-tumbler/releases"))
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
                "html_url": "https://github.com/coreydwillis/brain-tumbler/releases/tag/v0.3.0",
                "prerelease": False,
                "assets": [
                    {
                        "name": "Psychonauts_Launcher_0.3.0_Linux.flatpak",
                        "browser_download_url": "https://github.com/coreydwillis/brain-tumbler/releases/download/v0.3.0/Psychonauts_Launcher_0.3.0_Linux.flatpak",
                        "digest": "sha256:" + "a" * 64,
                    },
                    {
                        "name": "Psychonauts_Launcher_0.3.0_macOS.dmg",
                        "browser_download_url": "https://github.com/coreydwillis/brain-tumbler/releases/download/v0.3.0/Psychonauts_Launcher_0.3.0_macOS.dmg",
                        "digest": "sha256:" + "a" * 64,
                    },
                    {
                        "name": "Psychonauts_Launcher_0.3.0_Windows_Setup.exe",
                        "browser_download_url": "https://evil.example.com/Psychonauts_Launcher_0.3.0_Windows_Setup.exe",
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
        win_upd = parse_latest_release(releases, "v0.2.0", asset_suffix="_windows_setup.exe")
        self.assertIsNotNone(win_upd)
        assert win_upd is not None
        self.assertEqual(win_upd.asset_url, "")
        self.assertFalse(can_self_install(win_upd, os_name="windows"))

        trusted_win = ReleaseUpdate(
            tag="v0.3.0",
            title="Psychonauts Launcher 0.3.0",
            notes="",
            html_url="https://github.com/coreydwillis/brain-tumbler/releases/tag/v0.3.0",
            asset_name="Psychonauts_Launcher_0.3.0_Windows_Setup.exe",
            asset_url="https://github.com/coreydwillis/brain-tumbler/releases/download/v0.3.0/Psychonauts_Launcher_0.3.0_Windows_Setup.exe",
            sha256="a" * 64,
        )
        self.assertTrue(can_self_install(trusted_win, os_name="windows"))
        self.assertFalse(can_self_install(replace(trusted_win, sha256=""), os_name="windows"))

        # Up-to-date returns None
        self.assertIsNone(parse_latest_release(releases, "v0.3.0", asset_suffix=".flatpak"))

    def test_other_apps_in_the_repository_are_not_updates(self) -> None:
        base = "https://github.com/coreydwillis/brain-tumbler/releases/download/v9.0.0/"
        names = ["PsyCoopDX_9.0.0_Linux.flatpak", "Brain_Tumbler_9.0.0_Linux.flatpak"]
        assets = [{"name": n, "browser_download_url": base + n} for n in names]
        found = parse_latest_release([{"tag_name": "v9.0.0", "assets": assets}], "v2.0.0", asset_suffix=".flatpak")
        assert found is not None
        self.assertEqual(found.asset_name, names[1])
        # A newer release with only the other app's files doesn't hide this one.
        newer = {"tag_name": "v10.0.0", "assets": assets[:1]}
        found = parse_latest_release([newer, {"tag_name": "v9.0.0", "assets": assets}], "v2.0.0", asset_suffix=".flatpak")
        assert found is not None
        self.assertEqual(found.tag, "v9.0.0")

    def test_only_test_versions_are_offered_test_versions(self) -> None:
        listed = json.dumps([{"tag_name": "v2.0.0-rc.2", "prerelease": True, "assets": []}]).encode()
        with mock.patch("psychonauts_launcher.core.updater._trusted_opener") as opener:
            opener.return_value.open.return_value.__enter__.return_value.read.return_value = listed
            found = check_for_update("v2.0.0-rc.1")
            assert found is not None
            self.assertEqual(found.tag, "v2.0.0-rc.2")
            self.assertIsNone(check_for_update("v1.9.9"))
            self.assertIsNone(check_for_update("v2.0.0"))

    def test_player_can_choose_test_versions(self) -> None:
        # Until they choose, it depends on the version they run
        self.assertFalse(wants_test_versions({}, "2.0.0"))
        self.assertTrue(wants_test_versions({}, "2.0.0-rc.1"))
        self.assertTrue(wants_test_versions({"test_versions": True}, "2.0.0"))
        self.assertFalse(wants_test_versions({"test_versions": False}, "2.0.0-rc.1"))

        listed = json.dumps([
            {"tag_name": "v2.0.2", "prerelease": True, "assets": []},
            {"tag_name": "v2.0.1", "prerelease": False, "assets": []},
        ]).encode()
        with mock.patch("psychonauts_launcher.core.updater._trusted_opener") as opener:
            opener.return_value.open.return_value.__enter__.return_value.read.return_value = listed
            test = check_for_update("v2.0.0", include_prereleases=True)
            official = check_for_update("v2.0.0", include_prereleases=False)
            assert test is not None and official is not None
            self.assertEqual(describe_update(test), "Brain Tumbler v2.0.2 (test version) is available")
            self.assertEqual(describe_update(official), "Brain Tumbler v2.0.1 is available")
            # Turning it off never goes back to an older version
            self.assertIsNone(check_for_update("v2.0.2", include_prereleases=False))

    def test_safe_extract_zip_limits_unpacked_size(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            zpath = Path(tmp) / "big.zip"
            with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as zf:
                zf.writestr("big.bin", b"0" * 2048)
            with mock.patch("psychonauts_launcher.core.updater.MAX_UPDATE_BYTES", 1024), zipfile.ZipFile(zpath) as zf:
                with self.assertRaises(RuntimeError):
                    _safe_extract_zip(zf, Path(tmp) / "dest")
            self.assertFalse((Path(tmp) / "dest" / "big.bin").exists())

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

    def test_flatpak_sandbox_and_appstream_completeness(self) -> None:
        repo = Path(__file__).resolve().parent.parent
        flatpak_sh = (repo / "packaging" / "flatpak.sh").read_text(encoding="utf-8")
        metainfo = (repo / "packaging" / "io.github.coreydwillis.PsychonautsLauncher.metainfo.xml").read_text(encoding="utf-8")
        settings_py = (repo / "psychonauts_launcher" / "core" / "settings.py").read_text(encoding="utf-8")
        fixes_py = (repo / "psychonauts_launcher" / "core" / "fixes.py").read_text(encoding="utf-8")
        updater_py = (repo / "psychonauts_launcher" / "core" / "updater.py").read_text(encoding="utf-8")

        self.assertNotIn("org.freedesktop.Flatpak", flatpak_sh)
        self.assertNotIn("flatpak-spawn", settings_py)
        self.assertNotIn("flatpak-spawn", fixes_py)
        self.assertNotIn("flatpak-spawn", updater_py)
        self.assertIn("org.freedesktop.Platform.Compat.i386", flatpak_sh)
        self.assertIn("org.freedesktop.Platform.GL32", flatpak_sh)
        self.assertIn("--socket=wayland", flatpak_sh)
        self.assertIn("--socket=fallback-x11", flatpak_sh)
        self.assertNotIn("--socket=x11", flatpak_sh)
        self.assertIn("--device=dri", flatpak_sh)
        self.assertNotIn("--device=all", flatpak_sh)
        # The two sizes that a downloaded .flatpak file shows in an app store
        self.assertIn("for size in 64 128", flatpak_sh)
        self.assertIn("app-info/icons/flatpak/${size}x$size", flatpak_sh)
        self.assertIn("libSDL-1.2.so.0", flatpak_sh)
        self.assertIn('type="vcs-browser"', metainfo)
        self.assertIn('type="bugtracker"', metainfo)
        self.assertIn('type="homepage"', metainfo)

    def test_update_without_a_checksum_is_refused(self) -> None:
        for sha256 in ("", "abc123", "z" * 64):
            upd = ReleaseUpdate("v9.0.0", "", "", "", "x.dmg", "https://github.com/x/x.dmg", sha256=sha256)
            with tempfile.TemporaryDirectory() as tmp, self.assertRaisesRegex(RuntimeError, "no checksum"):
                _download_asset(upd, Path(tmp) / "x.dmg")


if __name__ == "__main__":
    unittest.main()
