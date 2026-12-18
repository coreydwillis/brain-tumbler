import tempfile
import unittest
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "launcher"))

from psycoopdx_launcher.core import LauncherConfig, write_ini
from psycoopdx_launcher.updater import (
    is_trusted_github_url,
    parse_latest_release,
    safe_asset_filename,
)


class LauncherSecurityTests(unittest.TestCase):
    def test_trusted_github_urls(self):
        self.assertTrue(is_trusted_github_url("https://github.com/coreydwillis/psycoopdx/releases/tag/v1.0.0"))
        self.assertTrue(is_trusted_github_url("https://objects.githubusercontent.com/some/asset.flatpak"))
        self.assertTrue(is_trusted_github_url("https://release-assets.githubusercontent.com/file.flatpak"))

        self.assertFalse(is_trusted_github_url("http://github.com/coreydwillis/psycoopdx"))
        self.assertFalse(is_trusted_github_url("file:///etc/passwd"))
        self.assertFalse(is_trusted_github_url("javascript:alert(1)"))
        self.assertFalse(is_trusted_github_url("https://github.com.evil.example/a.flatpak"))
        self.assertFalse(is_trusted_github_url("https://evil.example/PsyCoopDX.flatpak"))

    def test_safe_asset_filename_blocks_traversal(self):
        self.assertEqual(safe_asset_filename("PsyCoopDX_0.9.7_Linux.flatpak", "fb.flatpak"), "PsyCoopDX_0.9.7_Linux.flatpak")
        self.assertEqual(safe_asset_filename("../../.bashrc", "fb.flatpak"), "fb.flatpak")
        self.assertEqual(safe_asset_filename(".hidden.flatpak", "fb.flatpak"), "fb.flatpak")
        # Shell metacharacters / spaces rejected to fallback
        self.assertEqual(safe_asset_filename("a;rm -rf /.flatpak", "fb.flatpak"), "fb.flatpak")
        self.assertEqual(safe_asset_filename("..", "fb.flatpak"), "fb.flatpak")

    def test_parse_latest_release_rejects_untrusted_asset_urls(self):
        releases = [
            {
                "tag_name": "v9.9.9",
                "name": "Spoofed",
                "html_url": "https://evil.example/phish",
                "assets": [
                    {
                        "name": "../../evil.flatpak",
                        "browser_download_url": "https://evil.example/evil.flatpak",
                    }
                ],
            }
        ]
        upd = parse_latest_release(releases, "v0.9.6")
        self.assertIsNotNone(upd)
        self.assertEqual(upd.html_url, "https://github.com/coreydwillis/psycoopdx/releases")
        self.assertEqual(upd.asset_url, "")
        self.assertEqual(upd.asset_name, "")

    def test_write_ini_prevents_newline_section_injection(self):
        with tempfile.TemporaryDirectory() as tmp:
            cfg = LauncherConfig(
                mode="host",
                host="127.0.0.1\n[win32_offsets]\nlua_dostring = 0x1337",
                port=27777,
                name="Raz\r\nmode = standby",
                character="raz",
                gamemode="coop",
                start_level="CAMA\nfoo=bar",
            )
            ini_path = write_ini(Path(tmp), cfg)
            lines = ini_path.read_text(encoding="utf-8").splitlines()
            self.assertEqual([ln for ln in lines if ln.startswith("[")], ["[psycoopdx]"])
            self.assertEqual(sum(1 for ln in lines if ln.startswith("mode = ")), 1)
            self.assertIn("start_level = CAMAfoobar", lines)


if __name__ == "__main__":
    unittest.main()
