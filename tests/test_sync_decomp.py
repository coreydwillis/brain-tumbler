"""Tests for scripts/sync_decomp.py recomp pin tracking and consistency checks."""
from __future__ import annotations

import shutil
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "scripts"))

import sync_decomp  # noqa: E402


class SyncDecompPinTests(unittest.TestCase):
    def test_repo_recomp_pins_are_in_lockstep(self) -> None:
        ok, message = sync_decomp.check_recomp_pins(REPO_ROOT)
        self.assertTrue(ok, message)
        pins = sync_decomp.read_recomp_pins(REPO_ROOT)
        self.assertEqual(len(pins), 3)
        self.assertEqual(len(set(pins.values())), 1)

    def test_update_and_detect_drift_on_temp_tree(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for rel_path, _ in sync_decomp.RECOMP_PIN_TARGETS:
                dst = root / rel_path
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(REPO_ROOT / rel_path, dst)

            new_sha = "1" * 40
            changed = sync_decomp.update_recomp_pins(new_sha, root)
            self.assertEqual(len(changed), 3)
            ok, _ = sync_decomp.check_recomp_pins(root)
            self.assertTrue(ok)
            self.assertEqual(set(sync_decomp.read_recomp_pins(root).values()), {new_sha})

            # Second update with same SHA is a no-op
            self.assertEqual(sync_decomp.update_recomp_pins(new_sha, root), [])

            # Introduce drift in one file and verify check_recomp_pins catches it
            first_path = root / sync_decomp.RECOMP_PIN_TARGETS[0][0]
            first_path.write_text(
                first_path.read_text(encoding="utf-8").replace(new_sha, "2" * 40),
                encoding="utf-8",
            )
            ok, msg = sync_decomp.check_recomp_pins(root)
            self.assertFalse(ok)
            self.assertIn("disagree", msg)

    def test_update_lock_requires_update_recomp_pins_when_recomp_changed(self) -> None:
        from unittest import mock

        fake_lock = {
            "repos": [
                {
                    "repo": "coreydwillis/psychonauts-decomp",
                    "branch": "recomp",
                    "pinned_sha": "a" * 40,
                    "sync_recomp_pins": True,
                }
            ]
        }
        fake_manifest = {"watch_paths": ["recomp/"], "wishlist_keywords": ["recomp"]}

        with (
            mock.patch.object(sync_decomp, "load_json", side_effect=[fake_lock, fake_manifest]),
            mock.patch.object(sync_decomp, "check_repo", return_value=("b" * 40, ["report"], True)),
            mock.patch.object(sync_decomp, "save_json") as save_mock,
            mock.patch.object(sys, "argv", ["sync_decomp.py", "--update-lock"]),
        ):
            rc = sync_decomp.main()
            self.assertEqual(rc, 1)
            save_mock.assert_not_called()

    def test_update_recomp_pins_is_atomic_on_validation_error(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for rel_path, _ in sync_decomp.RECOMP_PIN_TARGETS:
                dst = root / rel_path
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(REPO_ROOT / rel_path, dst)

            original_first = (root / sync_decomp.RECOMP_PIN_TARGETS[0][0]).read_text(encoding="utf-8")
            last_path = root / sync_decomp.RECOMP_PIN_TARGETS[-1][0]
            last_path.write_text("// no pin declaration here\n", encoding="utf-8")

            with self.assertRaises(ValueError):
                sync_decomp.update_recomp_pins("3" * 40, root)

            self.assertEqual(
                (root / sync_decomp.RECOMP_PIN_TARGETS[0][0]).read_text(encoding="utf-8"),
                original_first,
            )


if __name__ == "__main__":
    unittest.main()
