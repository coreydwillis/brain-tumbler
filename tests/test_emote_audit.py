"""The review sheet must cover the same roster and choices as the game."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import audit_emotes as audit


class EmoteAuditTests(unittest.TestCase):
    def test_all_characters_and_dogen_choices(self):
        mods = ROOT / "src/mods"
        rows = list(audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                     (mods / "emote_tables.h").read_text(encoding="utf-8")))
        self.assertEqual(len(rows), 800)
        self.assertEqual(len({(name, emote) for name, emote, *_ in rows}), 800)
        self.assertTrue(all(animation and cue for _, _, animation, cue, _ in rows))
        dogen = {emote: (animation, cue) for name, emote, animation, cue, _ in rows if name == "dogen"}
        self.assertEqual(dogen["Wave"], ("anims/dogen/psycoop_wave.jan", "CAAW003DO@cavoice"))
        self.assertEqual(dogen["Follow"], ("anims/dogen/psycoop_follow.jan", "CAAW008DO@cavoice"))
        self.assertEqual(dogen["Dance"][1], "GLGO003DO@commonvoice")
        dalmatian = {emote: cue for name, emote, _, cue, _ in rows if name == "dalmatian"}
        self.assertEqual(dalmatian["Wave"], "BVDA052DA@bvvoice")
        self.assertEqual(dalmatian["Follow"], "BVDA006DA@bvvoice")

    def test_localized_lines_rejects_truncated_records(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder / "test.lub").write_bytes(b"CAAW003DO\0" + struct.pack("<I", 4) + b"Hi!\0" +
                                               b"GLGO003DO\0" + struct.pack("<I", 10) + b"GLGO004MP\0" +
                                               b"CAAW004DO\0" + struct.pack("<I", 999))
            self.assertEqual(audit.localized_lines(folder), {"CAAW003DO": "Hi!"})


if __name__ == "__main__":
    unittest.main()
