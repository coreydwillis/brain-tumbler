import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from brain_tumbler.core.settings import (load_show_subtitles, save_show_subtitles, load_audio_volumes, save_audio_setting, AUDIO_VOLUME_KEYS)
from brain_tumbler.core.settings import load_ambient_volume, save_ambient_volume


class SubtitleSettingsTests(unittest.TestCase):
    def test_ambient_volume_is_optional_and_local(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "settings" / "ambient-volume.txt"
            with patch("brain_tumbler.core.settings.ambient_volume_path", return_value=path):
                self.assertEqual(load_ambient_volume(), -1)
                for value in (0, 50, 100):
                    save_ambient_volume(value)
                    self.assertEqual(load_ambient_volume(), value)
                with self.assertRaises(ValueError):
                    save_ambient_volume(101)
                path.write_text("invalid", encoding="ascii")
                self.assertEqual(load_ambient_volume(), -1)
                save_ambient_volume(-1)
                self.assertFalse(path.exists())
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


    def test_volume_values_preserve_subtitles_and_other_sections(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "AudioSettings.ini"
            path.write_bytes(b"[AudioSettings]\r\nShowSubtitles=true\r\nMusicVolume=bad\r\n[Other]\r\nValue=9\r\n")
            self.assertEqual(load_audio_volumes(path)["MusicVolume"], 1.0)
            for key, value in zip(AUDIO_VOLUME_KEYS, (0.2, 0.4, 0.6, 0.8)):
                save_audio_setting(path, key, str(value))
            self.assertEqual(list(load_audio_volumes(path).values()), [0.2, 0.4, 0.6, 0.8])
            self.assertTrue(load_show_subtitles(path))
            self.assertIn(b"[Other]\r\nValue=9\r\n", path.read_bytes())


if __name__ == "__main__":
    unittest.main()
