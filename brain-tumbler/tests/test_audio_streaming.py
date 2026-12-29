import tempfile
import unittest
from pathlib import Path

from brain_tumbler.core.settings import load_audio_streaming, save_audio_streaming


class AudioStreamingTests(unittest.TestCase):
    def test_defaults_and_invalid_values(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "AudioSettings.ini"
            self.assertEqual(load_audio_streaming(path), (250, 350, True))
            path.write_text("[Other]\nPacketSize=500\n[AudioSettings]\nPacketSize=24\nMusicPacketSize=no\nPreloadVoice=false\n")
            self.assertEqual(load_audio_streaming(path), (250, 350, False))

    def test_save_preserves_other_settings(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "AudioSettings.ini"
            path.write_bytes(b"[AudioSettings]\r\nPacketSize=100\r\nMusicVolume=0.5\r\n[Other]\r\nPacketSize=9\r\n")
            save_audio_streaming(path, 500, 1000, False)
            self.assertEqual(load_audio_streaming(path), (500, 1000, False))
            raw = path.read_bytes()
            self.assertIn(b"MusicVolume=0.5\r\n", raw)
            self.assertIn(b"[Other]\r\nPacketSize=9\r\n", raw)

    def test_invalid_save_does_not_modify_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "AudioSettings.ini"
            path.write_bytes(b"[AudioSettings]\nPacketSize=100\n")
            before = path.read_bytes()
            with self.assertRaises(ValueError):
                save_audio_streaming(path, 24, 500, True)
            self.assertEqual(path.read_bytes(), before)
