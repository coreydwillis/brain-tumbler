import io
import json
from pathlib import Path
import stat
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import mod_pack as packs


def manifest(**changes):
    result = {"formatVersion": 1, "id": "sample", "name": "Sample", "version": "1.0"}
    result.update(changes)
    return json.dumps(result).encode()


def archive(extra=(), metadata=None, main=b"print('hello')"):
    result = io.BytesIO()
    with zipfile.ZipFile(result, "w", compression=zipfile.ZIP_DEFLATED) as z:
        z.writestr("manifest.json", metadata if metadata is not None else manifest())
        z.writestr("main.lua", main)
        for name, data in extra:
            z.writestr(name, data)
    result.seek(0)
    return result


class ModPackTests(unittest.TestCase):
    def test_template_ids_generate_distinct_lua_names(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for kind in ("lua", "mode"):
                sources = []
                for mod_id in ("touch-rush", "touch_rush", "touch_hrush"):
                    project = root / (kind + mod_id)
                    packs.init_project(kind, mod_id, project)
                    sources.append((project / "main.lua").read_text(encoding="utf-8"))
                self.assertEqual(len(set(sources)), 3)
                for source in sources:
                    self.assertIn("bt_", source)
                    self.assertNotIn("touch-rush", source)

    def test_update_preserves_disabled_state_and_backs_up_local_files(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            project, mods, backups = root / "project", root / "mods", root / "backups"
            packs.init_project("lua", "sample", project)
            first, second = root / "first.zip", root / "second.zip"
            packs.pack(project, first)
            packs.install(first, mods)
            packs.set_enabled(mods, "sample", False)
            (mods / "sample" / "local.txt").write_text("local changes", encoding="utf-8")
            (project / "main.lua").write_text("return 42", encoding="utf-8")
            packs.pack(project, second)
            manifest, saved = packs.update_pack(second, mods, backups)
            self.assertEqual(manifest["id"], "sample")
            self.assertEqual((saved / "local.txt").read_text(encoding="utf-8"), "local changes")
            self.assertTrue((saved / "main.lua.disabled").exists())
            self.assertEqual((mods / "sample" / "main.lua.disabled").read_text(encoding="utf-8"), "return 42")
            self.assertFalse((mods / "sample" / "main.lua").exists())
            removed = packs.remove_pack(mods, "sample", backups)
            self.assertTrue((removed / "main.lua.disabled").exists())
            self.assertEqual(packs.installed_packs(mods), [])

    def test_update_rejects_archive_for_a_different_selected_pack(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            mods, backups, source = root / "mods", root / "backups", root / "sample.zip"
            source.write_bytes(archive().getvalue())
            packs.install(source, mods)
            old_source = (mods / "sample" / "main.lua").read_bytes()
            source.write_bytes(archive(main=b"return 42").getvalue())
            with self.assertRaisesRegex(packs.PackError, "selected other"):
                packs.update_pack(source, mods, backups, expected_id="other")
            self.assertEqual((mods / "sample" / "main.lua").read_bytes(), old_source)
            self.assertFalse(backups.exists())

    def test_update_rolls_back_and_remove_rejects_nested_backup(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            project, mods, backups = root / "project", root / "mods", root / "backups"
            packs.init_project("mode", "sample", project)
            archive_path = root / "sample.zip"
            packs.pack(project, archive_path)
            packs.install(archive_path, mods)
            original = (mods / "sample" / "main.lua").read_bytes()
            with self.assertRaises(packs.PackError):
                packs.remove_pack(mods, "sample", mods / "backups")
            rename = Path.rename

            def fail_publish(path, target):
                if path.name == "sample" and path.parent.name.startswith(".brain-tumbler-stage-"):
                    raise OSError("publish failed")
                return rename(path, target)

            with patch.object(Path, "rename", fail_publish):
                with self.assertRaisesRegex(OSError, "publish failed"):
                    packs.update_pack(archive_path, mods, backups)
            self.assertEqual((mods / "sample" / "main.lua").read_bytes(), original)
            self.assertEqual(list(backups.iterdir()), [])

    def test_project_validation_and_staging(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            project, mods = root / "project", root / "test-mods"
            packs.init_project("mode", "sample-mode", project)
            before = {p.name: p.read_bytes() for p in project.iterdir()}
            self.assertEqual(packs.validate_project(project)["id"], "sample-mode")
            self.assertFalse(mods.exists())
            with self.assertRaises(packs.PackError):
                packs.stage_project(project, project / "test-mods")
            self.assertEqual(packs.stage_project(project, mods)["id"], "sample-mode")
            self.assertEqual((mods / "sample-mode" / "main.lua").read_bytes(), before["main.lua"])
            self.assertEqual({p.name: p.read_bytes() for p in project.iterdir()}, before)
            with self.assertRaises(packs.PackError):
                packs.stage_project(project, mods)
            self.assertEqual((mods / "sample-mode" / "main.lua").read_bytes(), before["main.lua"])

    def test_project_validation_rejects_runtime_incompatibility(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            project, mods = root / "project", root / "test-mods"
            packs.init_project("lua", "sample", project)
            (project / "helper.lua").write_text("return 1", encoding="utf-8")
            with self.assertRaises(packs.PackError):
                packs.validate_project(project)
            with self.assertRaises(packs.PackError):
                packs.stage_project(project, mods)
            self.assertFalse(mods.exists())

    def test_init_templates_export_and_install(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for kind in ("lua", "mode"):
                project = root / kind
                manifest_data = packs.init_project(kind, "test-" + kind, project)
                self.assertEqual(manifest_data["id"], "test-" + kind)
                source = (project / "main.lua").read_text(encoding="utf-8")
                self.assertIn("hook_chat_command" if kind == "lua" else "register_mode", source)
                archive_path = root / (kind + ".zip")
                packs.pack(project, archive_path)
                self.assertEqual(packs.install(archive_path, root / "mods")["id"], "test-" + kind)
                with self.assertRaises(FileExistsError):
                    packs.init_project(kind, "test-" + kind, project)
            import hashlib
            expected = "bt_" + hashlib.sha256(b"test-mode").hexdigest()[:20]
            self.assertIn(f'id = "{expected}"', (root / "mode/main.lua").read_text(encoding="utf-8"))
            for mod_id in ("coop", "hunt", "a" + "_" * 23, "a" + "-" * 23):
                project = root / ("boundary-" + mod_id)
                packs.init_project("mode", mod_id, project)
                identifier = "bt_" + hashlib.sha256(mod_id.encode("ascii")).hexdigest()[:20]
                self.assertLessEqual(len(identifier), 24)
                self.assertIn(f'id = "{identifier}"', (project / "main.lua").read_text(encoding="utf-8"))

    def test_init_rejects_invalid_ids_and_kinds(self):
        with tempfile.TemporaryDirectory() as temp:
            target = Path(temp) / "project"
            for kind, mod_id in (("other", "valid"), ("lua", "../bad"), ("mode", "con"),
                                 ("mode", "a" * 25), ("lua", "Upper")):
                with self.subTest(kind=kind, mod_id=mod_id), self.assertRaises(packs.PackError):
                    packs.init_project(kind, mod_id, target)
                self.assertFalse(target.exists())

    def test_list_and_toggle_installed_packs(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source, mods = root / "sample.zip", root / "mods"
            self.assertEqual(packs.installed_packs(mods), [])
            source.write_bytes(archive().getvalue())
            packs.install(source, mods)
            self.assertEqual([(m["id"], active) for m, active in packs.installed_packs(mods)], [("sample", True)])
            packs.set_enabled(mods, "sample", False)
            self.assertFalse((mods / "sample/main.lua").exists())
            self.assertEqual((mods / "sample/main.lua.disabled").read_bytes(), b"print('hello')")
            packs.set_enabled(mods, "sample", False)
            packs.set_enabled(mods, "sample", True)
            self.assertTrue((mods / "sample/main.lua").exists())
            for invalid in ("../sample", "missing", "con"):
                with self.subTest(invalid=invalid), self.assertRaises(packs.PackError):
                    packs.set_enabled(mods, invalid, False)

    def test_toggle_preserves_conflicting_entry_point(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source, mods = root / "sample.zip", root / "mods"
            source.write_bytes(archive().getvalue())
            packs.install(source, mods)
            (mods / "sample/main.lua.disabled").write_text("other", encoding="utf-8")
            with self.assertRaises(packs.PackError):
                packs.set_enabled(mods, "sample", False)
            self.assertEqual((mods / "sample/main.lua.disabled").read_text(encoding="utf-8"), "other")

    def test_install_publishes_main_last_and_preserves_existing_mods(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source, mods = root / "sample.zip", root / "brain_tumbler_mods"
            source.write_bytes(archive([("lib/helper.md", b"Notes")]).getvalue())
            replace = packs.os.replace

            def publish(pending, main):
                self.assertFalse(main.exists())
                self.assertEqual((main.parent / "lib/helper.md").read_bytes(), b"Notes")
                replace(pending, main)

            with patch.object(packs.os, "replace", side_effect=publish):
                self.assertEqual(packs.install(source, mods)["id"], "sample")
            self.assertEqual((mods / "sample/main.lua").read_bytes(), b"print('hello')")
            with self.assertRaises(packs.PackError):
                packs.install(source, mods)
            self.assertEqual((mods / "sample/main.lua").read_bytes(), b"print('hello')")

    def test_install_rejects_unchecked_compatibility_and_rolls_back(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source, mods = root / "sample.zip", root / "mods"
            for changes in ({"requires": "other"}, {"incompatible": "other"}, {"clientRequired": True}):
                source.write_bytes(archive(metadata=manifest(**changes)).getvalue())
                with self.subTest(changes=changes), self.assertRaises(packs.PackError):
                    packs.install(source, mods)
                self.assertFalse(mods.exists())
            source.write_bytes(archive([("lib/notes.txt", b"Notes")]).getvalue())
            with patch.object(packs.os, "replace", side_effect=OSError("publish failed")):
                with self.assertRaises(OSError):
                    packs.install(source, mods)
            self.assertEqual(list(mods.iterdir()), [])

    def test_install_rejects_runtime_incompatibilities(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source, mods = root / "sample.zip", root / "mods"
            for data in (
                archive(main=b"x" * (packs.MAX_RUNTIME_MOD + 1)),
                archive([("lib/helper.lua", b"return 1")]),
                archive(main=b"-- ReQuIrEs: another mod\nreturn 1"),
                archive(main=b"\n  -- incompatible: another mod\nreturn 1"),
            ):
                source.write_bytes(data.getvalue())
                with self.assertRaises(packs.PackError):
                    packs.install(source, mods)
                self.assertFalse(mods.exists())
            source.write_bytes(archive(main=b"x" * packs.MAX_RUNTIME_MOD).getvalue())
            self.assertEqual(packs.install(source, mods)["id"], "sample")

    def test_install_rejects_unsafe_archives_and_loose_mod_conflicts(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source, mods = root / "sample.zip", root / "mods"
            source.write_bytes(archive([("../outside.lua", b"return 1")]).getvalue())
            with self.assertRaises(packs.PackError):
                packs.install(source, mods)
            self.assertFalse(mods.exists())
            mods.mkdir()
            (mods / "Sample.lua").write_text("original", encoding="utf-8")
            source.write_bytes(archive().getvalue())
            with self.assertRaises(packs.PackError):
                packs.install(source, mods)
            self.assertEqual((mods / "Sample.lua").read_text(encoding="utf-8"), "original")

    def test_valid_and_export(self):
        self.assertEqual(packs.validate(archive([("lib/helper.lua", b"return 1")]))["id"], "sample")
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp) / "source"
            root.mkdir()
            (root / "manifest.json").write_bytes(manifest())
            (root / "main.lua").write_text("return 1", encoding="utf-8")
            target = Path(temp) / "sample.zip"
            packs.pack(root, target)
            self.assertEqual(packs.validate(target)["name"], "Sample")
            with self.assertRaises(FileExistsError):
                packs.pack(root, target)

    def test_source_root_reparse_point_is_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            with patch.object(packs, "is_link_or_reparse", return_value=True):
                with self.assertRaises(packs.PackError):
                    packs.pack(root, root / "out.zip")
            self.assertFalse((root / "out.zip").exists())

    def test_unsafe_and_conflicting_paths(self):
        for name in ("../outside.lua", "/absolute.lua", "C:/file.lua",
                     "aux.lua", "dir./x.lua", "x/../a.lua", "a\x00b.lua", "bad.exe",
                     "MAIN.lua", "main.lua/sub.lua", "bad?.lua", "a|b.lua", 'a"b.lua', "a<b.lua", "a*b.lua"):
            with self.subTest(name=name), self.assertRaises(packs.PackError):
                packs.validate(archive([(name, b"return 1")]))

    def test_backslash_in_raw_zip_name(self):
        raw = archive([("a/b.lua", b"return 1")]).getvalue().replace(b"a/b.lua", b"a\\b.lua")
        with self.assertRaises(packs.PackError):
            packs.validate(io.BytesIO(raw))

    def test_symlink_and_size(self):
        link = zipfile.ZipInfo("link.lua")
        link.create_system = 3
        link.external_attr = (stat.S_IFLNK | 0o777) << 16
        with self.assertRaises(packs.PackError):
            packs.validate(archive([(link, b"main.lua")]))
        with self.assertRaises(packs.PackError):
            packs.validate(archive([("large.lua", b"x" * (packs.MAX_FILE + 1))]))

    def test_executable_and_binary_text(self):
        executable = zipfile.ZipInfo("tool.txt")
        executable.create_system = 3
        executable.external_attr = (stat.S_IFREG | 0o755) << 16
        for name, data in ((executable, b"text"), ("notes.txt", b"\xff"), ("notes.md", b"a\0b")):
            with self.subTest(name=name), self.assertRaises(packs.PackError):
                packs.validate(archive([(name, data)]))

    def test_invalid_manifest_and_source(self):
        for data in (b"{", b'{"formatVersion":1,"formatVersion":1}', manifest(formatVersion=True),
                     manifest(id="../bad"), manifest(clientRequired="yes"), manifest(unknown=1)):
            with self.subTest(data=data), self.assertRaises(packs.PackError):
                packs.validate(archive(metadata=data))
        for source in (b"\x1bLua\x54", b"\xff", b"a\x00b"):
            with self.subTest(source=source), self.assertRaises(packs.PackError):
                packs.validate(archive(main=source))


if __name__ == "__main__":
    unittest.main()
