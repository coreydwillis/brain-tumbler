import unittest

from brain_tumbler.core.settings_search import CATALOG, search


class SettingsSearchTests(unittest.TestCase):
    def test_empty_and_unknown_queries(self):
        for query in ("", "   ", "?!", "not-a-real-setting"):
            self.assertEqual(search(query), [])

    def test_titles_rank_before_aliases(self):
        self.assertEqual(search("  GAMMA ")[0][:2], ("display", "Gamma"))
        self.assertEqual(search("subtitles")[0][:2], ("accessibility", "Subtitles"))
        self.assertEqual(search("mouse sensitivity")[0][:2], ("controls", "Mouse Sensitivity"))

    def test_aliases_and_multiple_terms(self):
        self.assertEqual(search("fps cap")[0][:2], ("display", "Frame Limit"))
        self.assertEqual(search("god mode")[0][:2], ("accessibility", "Invincibility"))
        self.assertEqual(search("rumble gamepad")[0][:2], ("controls", "Controller Vibration"))
        self.assertTrue(any(title == "Vertical Camera (Y)" for _, title, _ in search("invert vertical")))
        self.assertTrue(any(title == "Vertical Camera (Y)" for _, title, _ in search("inverted vertical")))

    def test_catalog_is_unique_and_results_are_bounded(self):
        keys = [(tab, title) for tab, title, _ in CATALOG]
        self.assertEqual(len(keys), len(set(keys)))
        self.assertEqual({tab for tab, _ in keys}, {
            "display", "graphics", "controls", "accessibility", "gameplay",
            "fixes", "launch", "hosting", "cut-content",
        })
        self.assertLessEqual(len(search("camera")), 12)
