import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import mod_pack
from mod_studio import Project


class ProjectTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.folder = self.root / "sample"
        mod_pack.init_project("mode", "sample", self.folder)
        self.project = Project(self.folder)

    def test_edit_validate_export_and_stage(self):
        metadata = json.loads(self.project.original["manifest.json"])
        metadata["author"] = "Local author"
        source = self.project.original["main.lua"] + "\n-- edited\n"
        self.project.save(json.dumps(metadata), source)
        self.assertEqual(Project(self.folder).original["main.lua"], source)
        _, manifest = self.project.validated_pack()
        self.assertEqual(manifest["author"], "Local author")
        output = self.root / "sample.zip"
        self.project.export(output)
        with zipfile.ZipFile(output) as archive:
            self.assertEqual(archive.read("main.lua").decode(), source)
        with self.assertRaises(FileExistsError):
            self.project.export(output)
        mod_pack.stage_project(self.folder, self.root / "test-mods")
        self.assertTrue((self.root / "test-mods/sample/main.lua").is_file())

    def test_external_change_does_not_overwrite_either_file(self):
        original = self.project.original["manifest.json"]
        (self.folder / "main.lua").write_text("-- changed externally", encoding="utf-8")
        with self.assertRaisesRegex(mod_pack.PackError, "outside the editor"):
            self.project.validated_pack()
        with self.assertRaisesRegex(mod_pack.PackError, "outside the editor"):
            self.project.save(original + "\n", "-- editor")
        self.assertEqual((self.folder / "manifest.json").read_text(encoding="utf-8"), original)
        self.assertEqual((self.folder / "main.lua").read_text(encoding="utf-8"), "-- changed externally")

    def test_crlf_files_are_editable_and_preserved(self):
        path = self.folder / "main.lua"
        path.write_bytes(b"-- first\r\n-- second\r\n")
        project = Project(self.folder)
        self.assertEqual(project.original["main.lua"], "-- first\n-- second\n")
        project.save(project.original["manifest.json"], "-- edited\n")
        self.assertEqual(path.read_bytes(), b"-- edited\r\n")

    def test_crlf_input_does_not_double_carriage_returns(self):
        path = self.folder / "main.lua"
        path.write_bytes(b"-- original\r\n")
        project = Project(self.folder)
        project.save(project.original["manifest.json"], "-- first\r\n-- second\r\n")
        self.assertEqual(path.read_bytes(), b"-- first\r\n-- second\r\n")

    def test_cr_only_line_endings_are_preserved(self):
        path = self.folder / "main.lua"
        path.write_bytes(b"-- first\r-- second\r")
        project = Project(self.folder)
        project.save(project.original["manifest.json"], "-- edited\n")
        self.assertEqual(path.read_bytes(), b"-- edited\r")

    def test_converted_size_is_checked_before_writing(self):
        path = self.folder / "main.lua"
        path.write_bytes(b"-- original\r\n")
        project = Project(self.folder)
        source = "\n" * (mod_pack.MAX_RUNTIME_MOD // 2 + 1)
        with self.assertRaisesRegex(mod_pack.PackError, "size limit"):
            project.save(project.original["manifest.json"], source)
        self.assertEqual(path.read_bytes(), b"-- original\r\n")

    def test_failed_second_replace_rolls_back_first(self):
        before = {name: (self.folder / name).read_bytes() for name in ("manifest.json", "main.lua")}
        replace = os.replace

        def fail_second(source, destination):
            if Path(destination).name == "main.lua":
                raise PermissionError("file locked")
            replace(source, destination)

        with patch("mod_studio.os.replace", side_effect=fail_second):
            with self.assertRaises(PermissionError):
                self.project.save(self.project.original["manifest.json"] + "\n", "-- new source")
        for name, data in before.items():
            self.assertEqual((self.folder / name).read_bytes(), data)
        self.project.check_current()
        self.assertEqual(sorted(p.name for p in self.folder.iterdir()), ["main.lua", "manifest.json"])

    def test_failed_rollback_keeps_recovery_file(self):
        original = (self.folder / "manifest.json").read_bytes()
        replace = os.replace
        calls = 0

        def fail_publish_and_rollback(source, destination):
            nonlocal calls
            calls += 1
            if calls > 1:
                raise PermissionError("locked")
            replace(source, destination)

        with patch("mod_studio.os.replace", side_effect=fail_publish_and_rollback):
            with self.assertRaisesRegex(mod_pack.PackError, "rollback needs recovery"):
                self.project.save(self.project.original["manifest.json"] + "\n", "-- new source")
        recovery = [p for p in self.folder.iterdir() if p.name not in ("manifest.json", "main.lua")]
        self.assertEqual(len(recovery), 1)
        self.assertEqual(recovery[0].read_bytes(), original)
        with self.assertRaisesRegex(mod_pack.PackError, "outside the editor"):
            self.project.check_current()

    def test_invalid_project_and_inside_export_are_rejected(self):
        self.project.save("{}", self.project.original["main.lua"])
        with self.assertRaises(mod_pack.PackError):
            self.project.validated_pack()
        with self.assertRaisesRegex(mod_pack.PackError, "outside"):
            self.project.export(self.folder / "pack.zip")


if __name__ == "__main__":
    unittest.main()
