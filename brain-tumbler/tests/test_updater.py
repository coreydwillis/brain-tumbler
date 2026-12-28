"""Unit tests for the GitHub Releases update checker."""
from __future__ import annotations

import json
import unittest
from pathlib import Path
from unittest import mock

from brain_tumbler.core.updater import (
    LAUNCHER_REPO,
    ReleaseUpdate,
    can_self_install,
    check_for_update,
    describe_update,
    install_update,
    is_trusted_github_url,
    is_version_outdated,
    parse_latest_release,
    parse_semver_tuple,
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

    def test_parse_latest_release_skips_drafts(self) -> None:
        releases = [
            {"tag_name": "v9.9.9", "draft": True, "assets": []},
            {
                "tag_name": "v0.3.0",
                "name": "Brain Tumbler 0.3.0",
                "body": "Modernization fixes",
                "html_url": "https://github.com/coreydwillis/brain-tumbler/releases/tag/v0.3.0",
                "prerelease": False,
                "assets": [{"name": "Brain_Tumbler_0.3.0_Linux.flatpak"}],
            },
        ]

        found = parse_latest_release(releases, "v0.2.0")
        assert found is not None
        self.assertEqual((found.tag, found.title, found.notes), ("v0.3.0", "Brain Tumbler 0.3.0", "Modernization fixes"))
        self.assertEqual(found.html_url, releases[1]["html_url"])
        # A link to anywhere else isn't opened
        releases[1]["html_url"] = "https://evil.example.com/releases"
        found = parse_latest_release(releases, "v0.2.0")
        assert found is not None
        self.assertEqual(found.html_url, f"https://github.com/{LAUNCHER_REPO}/releases")

        # Up-to-date returns None
        self.assertIsNone(parse_latest_release(releases, "v0.3.0"))

    def test_other_apps_in_the_repository_are_not_updates(self) -> None:
        names = ["PsyCoopDX_9.0.0_Linux.flatpak", "Brain_Tumbler_9.0.0_Linux.flatpak"]
        assets = [{"name": n} for n in names]
        found = parse_latest_release([{"tag_name": "v9.0.0", "assets": assets}], "v2.0.0")
        assert found is not None
        # A newer release with only the other app's files doesn't hide this one.
        newer = {"tag_name": "v10.0.0", "assets": assets[:1]}
        found = parse_latest_release([newer, {"tag_name": "v9.0.0", "assets": assets}], "v2.0.0")
        assert found is not None
        self.assertEqual(found.tag, "v9.0.0")

    def test_only_test_versions_are_offered_test_versions(self) -> None:
        listed = json.dumps([{"tag_name": "v2.0.0-rc.2", "prerelease": True, "assets": []}]).encode()
        with mock.patch("brain_tumbler.core.updater._trusted_opener") as opener:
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
        with mock.patch("brain_tumbler.core.updater._trusted_opener") as opener:
            opener.return_value.open.return_value.__enter__.return_value.read.return_value = listed
            test = check_for_update("v2.0.0", include_prereleases=True)
            official = check_for_update("v2.0.0", include_prereleases=False)
            assert test is not None and official is not None
            self.assertEqual(describe_update(test), "Brain Tumbler v2.0.2 (test version) is available")
            self.assertEqual(describe_update(official), "Brain Tumbler v2.0.1 is available")
            # Turning it off never goes back to an older version
            self.assertIsNone(check_for_update("v2.0.2", include_prereleases=False))

    def test_flatpak_sandbox_and_appstream_completeness(self) -> None:
        repo = Path(__file__).resolve().parent.parent
        flatpak_sh = (repo / "packaging" / "flatpak.sh").read_text(encoding="utf-8")
        metainfo = (repo / "packaging" / "io.github.coreydwillis.brain-tumbler.metainfo.xml").read_text(encoding="utf-8")
        settings_py = (repo / "brain_tumbler" / "core" / "settings.py").read_text(encoding="utf-8")
        fixes_py = (repo / "brain_tumbler" / "core" / "fixes.py").read_text(encoding="utf-8")
        updater_py = (repo / "brain_tumbler" / "core" / "updater.py").read_text(encoding="utf-8")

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

    def test_only_the_flatpak_updates_itself(self) -> None:
        update = ReleaseUpdate("v9.0.0", "", "", "")
        with mock.patch("brain_tumbler.core.updater.own_flatpak.install_update") as install:
            for flatpak in (False, True):
                with mock.patch("brain_tumbler.core.updater.is_flatpak", return_value=flatpak):
                    self.assertEqual(can_self_install(), flatpak)
                    if flatpak:
                        install_update(update)
                    else:
                        self.assertRaises(RuntimeError, install_update, update)
            install.assert_called_once()


if __name__ == "__main__":
    unittest.main()
