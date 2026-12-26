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


if __name__ == "__main__":
    unittest.main()
