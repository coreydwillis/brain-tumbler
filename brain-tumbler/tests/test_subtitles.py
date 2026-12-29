import tempfile
import unittest
from pathlib import Path

from brain_tumbler.core.settings import load_show_subtitles, save_show_subtitles


class SubtitleSettingsTests(unittest.TestCase):
    def test_updates_only_audio_section_and_preserves_crlf(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "AudioSettings.ini"
            original = b"; comment\r\n[Other]\r\nShowSubtitles=false\r\n[AudioSettings]\r\nMusicVolume=0.5\r\nshowsubtitles=true\r\n[Next]\r\nValue=9\r\n"
            path.write_bytes(original)
            self.assertTrue(load_show_subtitles(path))
            save_show_subtitles(path, False)
            self.assertFalse(load_show_subtitles(path))
            self.assertEqual(path.read_bytes(), original.replace(b"showsubtitles=true", b"ShowSubtitles=false"))

    def test_missing_file_and_missing_key(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "nested" / "AudioSettings.ini"
            self.assertFalse(load_show_subtitles(path))
            save_show_subtitles(path, True)
            self.assertTrue(load_show_subtitles(path))
            path.write_text("[AudioSettings]\nFXVolume=0.4\n[Other]\nValue=2", encoding="utf-8")
            save_show_subtitles(path, True)
            self.assertEqual(path.read_text(), "[AudioSettings]\nFXVolume=0.4\nShowSubtitles=true\n[Other]\nValue=2")


if __name__ == "__main__":
    unittest.main()
