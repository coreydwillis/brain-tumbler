"""Offline unit tests for 2005 PC CD edition detection, patch 1.04 backups, and extras."""
import hashlib
import json
import os
from pathlib import Path
import stat
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "launcher"))

from brain_tumbler_multiplayer import core, pc_cd  # noqa: E402


class TestPcCdSupport(unittest.TestCase):
    def test_windows_launcher_patch_metadata_matches_cli(self) -> None:
        import re

        native = (ROOT / "brain-tumbler/platforms/windows/launcher/PcCdPatch.cs").read_text(encoding="utf-8")
        files = native.split("static readonly string[] PatchFiles = {", 1)[1].split("};", 1)[0]
        self.assertEqual(tuple(re.findall(r'"([^"]+)"', files)), pc_cd.PATCH_104_FILES)
        for digest in (core.PC_CD_UNPATCHED_EXE_SHA256, core.PC_CD_104_EXE_SHA256,
                       core.OFFICIAL_PATCH_104_SHA256):
            self.assertIn(digest, native)
        self.assertIn(pc_cd.DEFAULT_BACKUP_DIR_NAME, native)

    def test_apply_patch_requires_windows(self) -> None:
        with patch.object(pc_cd.sys, "platform", "linux"), \
                patch.object(pc_cd, "backup_for_patch_104") as backup, \
                patch.object(pc_cd.subprocess, "run") as run:
            with self.assertRaisesRegex(ValueError, "requires Windows"):
                pc_cd.apply_patch_104(Path("game"), Path("patch.exe"))
            backup.assert_not_called()
            run.assert_not_called()

    def test_apply_patch_backs_up_before_running_and_checks_result(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            game, installer, backup = root / "game", root / "patch.exe", root / "backup"
            installer.write_bytes(b"patch")
            events = []

            def make_backup(*args):
                events.append("backup")
                return backup

            def run_installer(*args, **kwargs):
                events.append("run")
                launched = Path(args[0][0])
                self.assertNotEqual(launched, installer)
                self.assertEqual(launched.read_bytes(), installer.read_bytes())
                self.assertEqual(kwargs["cwd"], game)
                return SimpleNamespace(returncode=0)

            with patch.object(pc_cd.sys, "platform", "win32"), \
                    patch.object(pc_cd, "backup_for_patch_104", side_effect=make_backup), \
                    patch.object(core, "is_official_patch_104", return_value=True), \
                    patch.object(pc_cd.subprocess, "run", side_effect=run_installer), \
                    patch.object(core, "detect_windows_exe_variant", return_value="cd_104"):
                self.assertEqual(pc_cd.apply_patch_104(game, installer), backup)
            self.assertEqual(events, ["backup", "run"])

            with patch.object(pc_cd.sys, "platform", "win32"), \
                    patch.object(pc_cd, "backup_for_patch_104", return_value=backup), \
                    patch.object(core, "is_official_patch_104", return_value=False), \
                    patch.object(pc_cd.subprocess, "run") as run:
                with self.assertRaisesRegex(ValueError, "verification failed"):
                    pc_cd.apply_patch_104(game, installer)
                run.assert_not_called()

            with patch.object(pc_cd.sys, "platform", "win32"), \
                    patch.object(pc_cd, "backup_for_patch_104", return_value=backup), \
                    patch.object(core, "is_official_patch_104", return_value=True), \
                    patch.object(pc_cd.subprocess, "run", return_value=SimpleNamespace(returncode=0)), \
                    patch.object(core, "detect_windows_exe_variant", return_value="cd_unpatched"):
                with self.assertRaisesRegex(ValueError, "not detected"):
                    pc_cd.apply_patch_104(game, installer)

    def test_detect_windows_exe_variant(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            game_dir = Path(tmp).resolve()
            self.assertEqual(core.detect_windows_exe_variant(game_dir), "")

            exe = game_dir / "Psychonauts.exe"
            exe.write_bytes(b"placeholder")

            with patch.object(core, "_sha256_file", return_value=core.PC_CD_UNPATCHED_EXE_SHA256):
                self.assertEqual(core.detect_windows_exe_variant(game_dir), "cd_unpatched")
                self.assertEqual(core.detect_install_edition(game_dir), "PC CD (unpatched)")
                copy = core.game_copy(game_dir)
                self.assertIsNotNone(copy)
                self.assertEqual(copy.store, "PC CD (unpatched)")
                self.assertFalse(copy.playable)

            with patch.object(core, "_sha256_file", return_value=core.PC_CD_104_EXE_SHA256):
                self.assertEqual(core.detect_windows_exe_variant(game_dir), "cd_104")
                self.assertEqual(core.detect_install_edition(game_dir), "PC CD (1.04)")
                copy = core.game_copy(game_dir)
                self.assertIsNotNone(copy)
                self.assertEqual(copy.store, "PC CD (1.04)")
                self.assertFalse(copy.playable)

            with patch.object(core, "_sha256_file", return_value=core.MODERN_GOG_EXE_SHA256):
                self.assertEqual(core.detect_windows_exe_variant(game_dir), "gog_modern")
                self.assertEqual(core.detect_install_edition(game_dir), "Windows Ready")

            with patch.object(core, "_sha256_file", return_value="0" * 64):
                self.assertEqual(core.detect_windows_exe_variant(game_dir), "")
                self.assertEqual(core.detect_install_edition(game_dir), "Windows Ready")

    def test_steam_takes_precedence_over_cd_hash(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            game_dir = Path(tmp).resolve()
            (game_dir / "Psychonauts.exe").write_bytes(b"placeholder")
            (game_dir / "steam_api.dll").write_bytes(b"steam")
            with patch.object(core, "_sha256_file", return_value=core.PC_CD_104_EXE_SHA256):
                self.assertEqual(core.detect_install_edition(game_dir), "Steam (Proton)")

    def test_steam_markers_reject_damaged_recovery(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            self.assertTrue(core.is_steam_install(root / "steamapps" / "common" / "Psychonauts"))
            self.assertTrue(core.is_steam_install(root / "SteamApps" / "common" / "Psychonauts"))
            self.assertFalse(core.is_steam_install(root / "steamapps-backup" / "Psychonauts"))
            game = root / "game"
            game.mkdir()
            for marker in ("steam_api.dll", "libsteam_api.so", "steam_appid.txt"):
                with self.subTest(marker=marker):
                    path = game / marker
                    path.write_bytes(b"steam")
                    self.assertTrue(core.is_steam_install(game))
                    path.unlink()
            self.assertFalse(core.is_steam_install(game))

    def test_is_official_patch_104(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            patch_exe = Path(tmp).resolve() / "Psychonauts-v104-comprehensive.exe"
            self.assertFalse(core.is_official_patch_104(patch_exe))
            patch_exe.write_bytes(b"not-real-patch")
            with patch.object(core, "_sha256_file", return_value=core.OFFICIAL_PATCH_104_SHA256):
                self.assertTrue(core.is_official_patch_104(patch_exe))
            with patch.object(core, "_sha256_file", return_value="f" * 64):
                self.assertFalse(core.is_official_patch_104(patch_exe))

    def test_patch_104_file_count(self) -> None:
        self.assertEqual(len(pc_cd.PATCH_104_FILES), 38)
        self.assertEqual(len(set(pc_cd.PATCH_104_FILES)), 38)

    def test_backup_and_restore_round_trip(self) -> None:
        exe_hash = hashlib.sha256(b"orig:Psychonauts.exe").hexdigest()
        patcher = patch.object(core, "PC_CD_UNPATCHED_EXE_SHA256", exe_hash)
        patcher.start()
        self.addCleanup(patcher.stop)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            game_dir = root / "game"
            game_dir.mkdir()
            for rel in pc_cd.PATCH_104_FILES:
                f = game_dir / rel
                f.parent.mkdir(parents=True, exist_ok=True)
                f.write_bytes(f"orig:{rel}".encode("utf-8"))
            exe = game_dir / "Psychonauts.exe"
            readme = game_dir / "ReadMe.txt"
            patch_exe = root / "Psychonauts-v104-comprehensive.exe"
            patch_exe.write_bytes(b"patch-installer")
            backup_dir = root / "backup"

            real_sha = core._sha256_file

            def fake_sha(path: Path) -> str | None:
                if path == exe:
                    return core.PC_CD_UNPATCHED_EXE_SHA256
                if path == patch_exe:
                    return core.OFFICIAL_PATCH_104_SHA256
                return real_sha(path)

            with patch.object(core, "_sha256_file", side_effect=fake_sha):
                out = pc_cd.backup_for_patch_104(game_dir, patch_exe, backup_dir)
                self.assertEqual(out, backup_dir)
                with self.assertRaises(FileExistsError):
                    pc_cd.backup_for_patch_104(game_dir, patch_exe, backup_dir)

            # Simulate patching over the files, then restore.
            exe.write_bytes(b"patched-exe")
            readme.write_bytes(b"patched-readme")
            with patch.object(core, "detect_windows_exe_variant", return_value="cd_104"):
                restored = pc_cd.restore_unpatched_backup(game_dir, backup_dir)
            self.assertEqual(len(restored), 38)
            self.assertEqual(exe.read_bytes(), b"orig:Psychonauts.exe")
            self.assertEqual(readme.read_bytes(), b"orig:ReadMe.txt")

            # A failed installer can leave the executable unrecognized.
            exe.write_bytes(b"partial-exe")
            with patch.object(core, "detect_windows_exe_variant", return_value=""):
                with self.assertRaisesRegex(ValueError, "verified PC CD"):
                    pc_cd.restore_unpatched_backup(game_dir, backup_dir)
                pc_cd.restore_unpatched_backup(game_dir, backup_dir, allow_damaged=True)
            with patch.object(core, "detect_windows_exe_variant", return_value="gog_modern"):
                with self.assertRaisesRegex(ValueError, "verified PC CD"):
                    pc_cd.restore_unpatched_backup(game_dir, backup_dir, allow_damaged=True)
            (game_dir / "steam_appid.txt").write_text("test", encoding="utf-8")
            with patch.object(core, "detect_windows_exe_variant", return_value=""):
                with self.assertRaisesRegex(ValueError, "verified PC CD"):
                    pc_cd.restore_unpatched_backup(game_dir, backup_dir, allow_damaged=True)
            (game_dir / "steam_appid.txt").unlink()
            self.assertEqual(exe.read_bytes(), b"orig:Psychonauts.exe")

            outside = root / "outside.txt"
            outside.write_bytes(b"outside")
            readme.unlink()
            try:
                os.link(outside, readme)
            except OSError as exc:
                self.skipTest(f"Hard links unavailable: {exc}")
            with patch.object(core, "detect_windows_exe_variant", return_value="cd_104"):
                with self.assertRaisesRegex(ValueError, "unlinked"):
                    pc_cd.restore_unpatched_backup(game_dir, backup_dir)
            self.assertEqual(outside.read_bytes(), b"outside")
            readme.unlink()

            # A late hash failure must leave even the first destination untouched.
            manifest = json.loads((backup_dir / "manifest.json").read_text(encoding="utf-8"))
            last = list(manifest["files"])[-1]
            (backup_dir / last).write_bytes(b"corrupt")
            exe.write_bytes(b"current-exe")
            with patch.object(core, "detect_windows_exe_variant", return_value="cd_104"):
                with self.assertRaisesRegex(ValueError, "hash mismatch"):
                    pc_cd.restore_unpatched_backup(game_dir, backup_dir)
            self.assertEqual(exe.read_bytes(), b"current-exe")

    def test_restore_preserves_existing_path_spelling(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            (root / "workresource" / "fonts").mkdir(parents=True)
            result = pc_cd._case_insensitive_child(root, "WorkResource/Fonts/new.dff")
            self.assertEqual(result.relative_to(root.resolve()).parts, ("workresource", "fonts", "new.dff"))

    def test_restore_rejects_symlinked_roots(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            game, backup = root / "game", root / "backup"
            game.mkdir()
            backup.mkdir()
            game_link, backup_link = root / "game-link", root / "backup-link"
            try:
                game_link.symlink_to(game, target_is_directory=True)
                backup_link.symlink_to(backup, target_is_directory=True)
            except OSError as exc:
                self.skipTest(f"Directory symlinks unavailable: {exc}")
            for game_path, backup_path in ((game_link, backup), (game, backup_link),
                                           (game_link / "nested", backup), (game, backup_link / "nested")):
                with self.assertRaisesRegex(ValueError, "symlink or reparse"):
                    pc_cd.restore_unpatched_backup(game_path, backup_path)
            with self.assertRaisesRegex(ValueError, "symlink or reparse"):
                pc_cd._safe_child(game_link, "file.txt")

    @unittest.skipUnless(hasattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT"), "No reparse attribute")
    def test_reparse_point_is_rejected(self) -> None:
        info = SimpleNamespace(st_mode=stat.S_IFDIR, st_file_attributes=stat.FILE_ATTRIBUTE_REPARSE_POINT)
        with patch.object(Path, "lstat", return_value=info):
            self.assertTrue(pc_cd._is_link_or_reparse(Path("junction")))
            with self.assertRaisesRegex(ValueError, "reparse"):
                pc_cd._safe_child(Path("game"), "WorkResource/file")

    def test_restore_rejects_invalid_manifest_before_writing(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            game, backup = root / "game", root / "backup"
            game.mkdir()
            backup.mkdir()
            target = game / "Psychonauts.exe"
            target.write_bytes(b"current")
            manifest = {
                "source_exe_sha256": core.PC_CD_UNPATCHED_EXE_SHA256,
                "patch_installer_sha256": core.OFFICIAL_PATCH_104_SHA256,
                "files": dict.fromkeys(pc_cd.PATCH_104_FILES, "0" * 64),
            }
            manifest["files"]["Psychonauts.exe"] = core.PC_CD_UNPATCHED_EXE_SHA256
            manifest["files"]["../outside.txt"] = "0" * 64
            (backup / "manifest.json").write_text(json.dumps(manifest), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "exactly"):
                pc_cd.restore_unpatched_backup(game, backup)
            self.assertEqual(target.read_bytes(), b"current")
            del manifest["files"]["../outside.txt"]
            manifest["source_exe_sha256"] = "0" * 64
            (backup / "manifest.json").write_text(json.dumps(manifest), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "identify"):
                pc_cd.restore_unpatched_backup(game, backup)
            self.assertEqual(target.read_bytes(), b"current")
            manifest["source_exe_sha256"] = core.PC_CD_UNPATCHED_EXE_SHA256
            (backup / "manifest.json").write_text(json.dumps(manifest), encoding="utf-8")
            for variant in ("", "gog_modern"):
                with patch.object(core, "detect_windows_exe_variant", return_value=variant):
                    with self.assertRaisesRegex(ValueError, "verified PC CD"):
                        pc_cd.restore_unpatched_backup(game, backup)
                self.assertEqual(target.read_bytes(), b"current")

    def test_backup_rejects_missing_file(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            game_dir = root / "game"
            game_dir.mkdir()
            exe = game_dir / "Psychonauts.exe"
            exe.write_bytes(b"orig-exe")
            patch_exe = root / "Psychonauts-v104-comprehensive.exe"
            patch_exe.write_bytes(b"patch-installer")
            backup_dir = root / "backup"

            def fake_sha(path: Path) -> str | None:
                if path == exe:
                    return core.PC_CD_UNPATCHED_EXE_SHA256
                if path == patch_exe:
                    return core.OFFICIAL_PATCH_104_SHA256
                return None

            with patch.object(core, "_sha256_file", side_effect=fake_sha):
                with self.assertRaises(FileNotFoundError):
                    pc_cd.backup_for_patch_104(game_dir, patch_exe, backup_dir)

    def test_restore_rejects_corrupt_or_escaping_manifest(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            game_dir = root / "game"
            backup_dir = root / "backup"
            game_dir.mkdir()
            backup_dir.mkdir()

            bad_file = backup_dir / "ReadMe.txt"
            bad_file.write_bytes(b"tampered")
            (backup_dir / "manifest.json").write_text(
                json.dumps({"files": {"ReadMe.txt": hashlib.sha256(b"expected").hexdigest()}}),
                encoding="utf-8",
            )
            with self.assertRaises(ValueError):
                pc_cd.restore_unpatched_backup(game_dir, backup_dir)

            (backup_dir / "manifest.json").write_text(
                json.dumps({"files": {"../escape.txt": "0" * 64}}),
                encoding="utf-8",
            )
            with self.assertRaises(ValueError):
                pc_cd.restore_unpatched_backup(game_dir, backup_dir)

    def test_install_and_remove_majesco_logo(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            cd_dir = root / "cd"
            target_dir = root / "gog"
            target_dir.mkdir()
            logo = cd_dir / "workresource" / "cutscenes" / "prerendered" / "majescologo.bik"
            logo.parent.mkdir(parents=True)
            logo.write_bytes(b"BIKi" + b"\x00" * 40)

            dst = pc_cd.install_majesco_logo(cd_dir, target_dir)
            self.assertTrue(dst.is_file())
            self.assertEqual(dst.read_bytes()[:4], b"BIKi")
            self.assertTrue(pc_cd.remove_majesco_logo(target_dir))
            self.assertFalse(pc_cd.remove_majesco_logo(target_dir))

            logo.write_bytes(b"BIKj" + b"\x00" * 40)
            with self.assertRaises(ValueError):
                pc_cd.install_majesco_logo(cd_dir, target_dir)

            # Reject symlinked destination directory on both install and remove.
            outside = root / "outside"
            outside.mkdir()
            (outside / "MajescoLogo.bik").write_bytes(b"BIKi" + b"\x00" * 40)
            sym_target = root / "sym_gog"
            sym_parent = sym_target / "WorkResource" / "cutscenes"
            sym_parent.mkdir(parents=True, exist_ok=True)
            (sym_parent / "prerendered").symlink_to(outside)
            logo.write_bytes(b"BIKi" + b"\x00" * 40)
            with self.assertRaises(ValueError):
                pc_cd.install_majesco_logo(cd_dir, sym_target)
            with self.assertRaises(ValueError):
                pc_cd.remove_majesco_logo(sym_target)

    def test_cli_check_and_logo_commands(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            cd_dir = root / "cd"
            target_dir = root / "target"
            cd_dir.mkdir()
            target_dir.mkdir()
            self.assertEqual(pc_cd.main(["check", str(cd_dir)]), 1)

            (cd_dir / "Psychonauts.exe").write_bytes(b"placeholder")
            with patch.object(core, "_sha256_file", return_value=core.PC_CD_UNPATCHED_EXE_SHA256):
                self.assertEqual(pc_cd.main(["check", str(cd_dir)]), 0)
            with patch.object(core, "_sha256_file", return_value=core.PC_CD_104_EXE_SHA256):
                self.assertEqual(pc_cd.main(["check", str(cd_dir)]), 0)

            logo = cd_dir / "WorkResource" / "cutscenes" / "prerendered" / "MajescoLogo.bik"
            logo.parent.mkdir(parents=True)
            logo.write_bytes(b"BIKi" + b"\x00" * 40)
            self.assertEqual(pc_cd.main(["install-logo", str(cd_dir), str(target_dir)]), 0)
            self.assertEqual(pc_cd.main(["remove-logo", str(target_dir)]), 0)

    def test_status_summary(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            game_dir = Path(tmp).resolve()
            (game_dir / "Psychonauts.exe").write_bytes(b"placeholder")
            with patch.object(core, "_sha256_file", return_value=core.PC_CD_UNPATCHED_EXE_SHA256):
                info = pc_cd.status_summary(game_dir)
            self.assertEqual(info["edition"], "PC CD (unpatched)")
            self.assertTrue(info["needs_patch_104"])
            self.assertFalse(info["has_majesco_logo"])
            self.assertFalse(info["has_backup"])

            logo = game_dir / "WorkResource" / "cutscenes" / "prerendered" / "MajescoLogo.bik"
            logo.parent.mkdir(parents=True)
            logo.write_bytes(b"BIKi" + b"\x00" * 16)
            backup = game_dir / pc_cd.DEFAULT_BACKUP_DIR_NAME
            backup.mkdir()
            (backup / "manifest.json").write_text("{}", encoding="utf-8")

            with patch.object(core, "_sha256_file", return_value=core.PC_CD_104_EXE_SHA256):
                info = pc_cd.status_summary(game_dir)
            self.assertEqual(info["edition"], "PC CD (1.04)")
            self.assertFalse(info["needs_patch_104"])
            self.assertTrue(info["has_majesco_logo"])
            self.assertTrue(info["has_backup"])


if __name__ == "__main__":
    unittest.main()
