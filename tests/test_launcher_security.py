import tempfile
import unittest
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "launcher"))

from psycoopdx_launcher.content_filter import (
    CommunityWordFilter,
    is_trusted_wordlist_url,
    normalize_for_filter,
)
from psycoopdx_launcher.core import (
    LauncherConfig,
    detect_install_edition,
    parse_steam_library_folders,
    write_ini,
)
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

    def test_write_ini_never_persists_plaintext_password(self):
        with tempfile.TemporaryDirectory() as tmp:
            cfg = LauncherConfig(
                mode="host",
                name="Raz",
                server_name="Campground | Chill",
                lobby_password="SuperSecretPassword123!",
                public_listing=True,
            )
            ini_path = write_ini(Path(tmp), cfg)
            body = ini_path.read_text(encoding="utf-8")
            self.assertNotIn("SuperSecretPassword123!", body)
            self.assertNotIn("password =", body.lower())
            self.assertIn("server_name = Campground - Chill", body)

    def test_external_community_word_filter_security_and_matching(self):
        # Trusted URL pinning (HTTPS raw.githubusercontent.com only)
        self.assertTrue(
            is_trusted_wordlist_url(
                "https://raw.githubusercontent.com/LDNOOBW/List-of-Dirty-Naughty-Obscene-and-Otherwise-Bad-Words/master/en"
            )
        )
        self.assertFalse(is_trusted_wordlist_url("http://raw.githubusercontent.com/a/b"))
        self.assertFalse(is_trusted_wordlist_url("https://evil.example/words.txt"))
        self.assertFalse(is_trusted_wordlist_url("https://raw.githubusercontent.com/../../etc/passwd"))

        # Synthetic benign test list (zero offensive words stored in repo)
        wf = CommunityWordFilter(cache_path=Path("/nonexistent/test_cache.txt"))
        wf.load_from_text("# comment\ngriefword\nspam phrase\n")
        self.assertEqual(wf.entry_count, 2)
        self.assertTrue(wf.contains_blocked("griefword"))
        self.assertTrue(wf.contains_blocked("GR1EFW0RD"))
        self.assertTrue(wf.contains_blocked("g_r_i_e_f_w_o_r_d"))
        self.assertTrue(wf.contains_blocked("Welcome to spam phrase server"))
        self.assertFalse(wf.contains_blocked("Whispering Rock Campground"))
        self.assertFalse(wf.contains_blocked("Classic Raz Lobby"))
        self.assertEqual(normalize_for_filter("H3ll0_W0rld!"), "hello world")

    def test_steam_library_vdf_parser_and_edition_detection(self):
        with tempfile.TemporaryDirectory() as tmp:
            vdf = Path(tmp) / "libraryfolders.vdf"
            vdf.write_text(
                '"libraryfolders"\n{\n  "0"\n  {\n    "path"\t\t"/home/user/.local/share/Steam"\n  }\n'
                '  "1"\n  {\n    "path"\t\t"/run/media/deck/SDCard/SteamLibrary"\n  }\n}\n',
                encoding="utf-8",
            )
            libs = parse_steam_library_folders(vdf)
            self.assertEqual(
                libs,
                [Path("/home/user/.local/share/Steam"), Path("/run/media/deck/SDCard/SteamLibrary")],
            )
            steam_dir = Path(tmp) / "steamapps" / "common" / "Psychonauts"
            steam_dir.mkdir(parents=True)
            (steam_dir / "Psychonauts").write_bytes(b"elf")
            self.assertEqual(detect_install_edition(steam_dir), "Steam Ready")

            proton_dir = Path(tmp) / "steamapps" / "common" / "PsychonautsProton"
            proton_dir.mkdir(parents=True)
            (proton_dir / "Psychonauts.exe").write_bytes(b"mz")
            self.assertEqual(detect_install_edition(proton_dir), "Steam (Proton)")


if __name__ == "__main__":
    unittest.main()
