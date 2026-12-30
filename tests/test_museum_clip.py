import importlib.util
import json
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import patch


SPEC = importlib.util.spec_from_file_location(
    "museum_clip", Path(__file__).resolve().parents[1] / "scripts/museum_clip.py"
)
clip = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(clip)


class MuseumClipTests(unittest.TestCase):
    def test_timecodes(self):
        self.assertEqual(str(clip.time_seconds("1:02:03.5")), "3723.5")
        self.assertEqual(str(clip.time_seconds("02:05")), "125")
        for value in ("-1", "1:60", "1:02:60", "1.5:02", "NaN", ""):
            with self.subTest(value=value), self.assertRaises(ValueError):
                clip.time_seconds(value)

    def test_youtube_urls(self):
        for url in ("https://www.youtube.com/watch?v=abcdefghijk&t=5",
                    "https://youtu.be/abcdefghijk",
                    "https://youtube.com/shorts/abcdefghijk"):
            self.assertEqual(clip.youtube_id(url), "abcdefghijk")
        for url in ("https://youtube.com.example/watch?v=abcdefghijk",
                    "https://youtube.com@evil.example/watch?v=abcdefghijk",
                    "file:///watch?v=abcdefghijk", "https://youtu.be/short"):
            with self.subTest(url=url), self.assertRaises(ValueError):
                clip.youtube_id(url)

    def test_prepare_and_manifest(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "input.mp4"
            source.touch()
            commands = []

            def run(command):
                commands.append(command)
                if command[0] == "ffprobe":
                    return json.dumps({"format": {"duration": "20"},
                                       "streams": [{"codec_type": "video"}, {"codec_type": "audio"}]})
                if command[-1].endswith(".png"):
                    Path(command[-1].replace("%06d", "000000")).touch()
                else:
                    Path(command[-1]).touch()
                return ""

            with patch.object(clip, "run_checked", side_effect=run):
                output = clip.prepare(source, "https://youtu.be/abcdefghijk", "2", "5",
                                      root / "output", audio=True)
            manifest = json.loads((output / "clip.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["frame_count"], 1)
            self.assertEqual(manifest["start_seconds"], "2")
            self.assertTrue((output / "audio.wav").exists())
            self.assertEqual(len(commands), 3)
            with self.assertRaises(ValueError):
                clip.prepare(source, "https://youtu.be/abcdefghijk", "2", "5", output)

    def test_failed_conversion_leaves_no_output(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "input.mp4"
            source.touch()
            info = json.dumps({"format": {"duration": "20"}, "streams": [{"codec_type": "video"}]})
            with patch.object(clip, "run_checked", side_effect=[info, ValueError("conversion failed")]):
                with self.assertRaisesRegex(ValueError, "conversion failed"):
                    clip.prepare(source, "https://youtu.be/abcdefghijk", "2", "5", root / "output")
            self.assertFalse((root / "output").exists())
            self.assertEqual(list(root.iterdir()), [source])

    def test_url_download_is_video_only_and_preserves_original_range(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            commands = []

            def run(command):
                commands.append(command)
                if command[0] == "yt-dlp":
                    source = Path(command[command.index("--output") + 1].replace("%(ext)s", "webm"))
                    source.touch()
                    return str(source)
                if command[0] == "ffprobe":
                    return json.dumps({"format": {"duration": "5"}, "streams": [{"codec_type": "video"}]})
                Path(command[-1].replace("%06d", "000000")).touch()
                return ""

            with patch.object(clip, "run_checked", side_effect=run):
                output = clip.prepare_url("https://youtu.be/abcdefghijk", "1:02", "1:05", root / "out", authorized=True)
            self.assertEqual(commands[0][commands[0].index("--format") + 1], "bestvideo")
            self.assertEqual(commands[0][commands[0].index("--download-sections") + 1], "*62-67")
            manifest = json.loads((output / "clip.json").read_text(encoding="utf-8"))
            self.assertEqual((manifest["start_seconds"], manifest["stop_seconds"]), ("62", "65"))
            with self.assertRaisesRegex(ValueError, "audio"):
                clip.prepare_url("https://youtu.be/abcdefghijk", "0", "1", root / "other", authorized=True, audio=True)

    def test_channel_metadata_and_record_preflight(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "input.mp4"
            source.touch()
            with patch.object(clip, "run_checked") as run:
                for options in ({"channel_id": "../bad"},
                                {"frame_format": "dds", "texture_record": "textures/test.dds", "fps": 120},
                                {"frame_format": "dds", "texture_record": "textures/test.dds",
                                 "width": 4096, "height": 4096}):
                    with self.subTest(options=options), self.assertRaises(ValueError):
                        clip.prepare(source, "https://youtu.be/abcdefghijk", "0", "3", root / "out", **options)
                run.assert_not_called()

            with patch.object(clip, "download_section") as download:
                with self.assertRaisesRegex(ValueError, "frames"):
                    clip.prepare_url("https://youtu.be/abcdefghijk", "0", "3", root / "out",
                                     authorized=True, frame_format="dds", texture_record="textures/test.dds", fps=120)
                download.assert_not_called()

            def run(command):
                if command[0] == "ffprobe":
                    return json.dumps({"format": {"duration": "10"}, "streams": [{"codec_type": "video"}]})
                Path(command[-1].replace("%06d", "000000")).touch()
                return ""

            with patch.object(clip, "run_checked", side_effect=run):
                out = clip.prepare(source, "https://youtu.be/abcdefghijk", "0", "1", root / "out",
                                   channel_id="lodge-news")
            self.assertEqual(json.loads((out / "clip.json").read_text(encoding="utf8"))["channel_id"], "lodge-news")

    def test_download_requires_explicit_permission(self):
        with tempfile.TemporaryDirectory() as directory, patch.object(clip, "run_checked") as run:
            root = Path(directory)
            with self.assertRaisesRegex(ValueError, "permission"):
                clip.prepare_url("https://youtu.be/abcdefghijk", "0", "1", root / "out")
            with self.assertRaisesRegex(ValueError, "permission"):
                clip.download_section("https://youtu.be/abcdefghijk", "0", "1", root)
            run.assert_not_called()
            self.assertFalse((root / "out").exists())

    def test_downloader_cannot_return_an_external_path(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            with patch.object(clip, "run_checked", return_value=str(root / "outside.webm")):
                with self.assertRaisesRegex(ValueError, "temporary directory"):
                    clip.download_section("https://youtu.be/abcdefghijk", "0", "1", root / "inside", authorized=True)

    def test_dds_frames(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            raw = root / "frames.bgra"
            raw.write_bytes(bytes(range(16)) * 2)
            self.assertEqual(clip.pack_dds_frames(raw, root, 2, 2), 2)
            self.assertFalse(raw.exists())
            data = (root / "frame_000001.dds").read_bytes()
            self.assertEqual(data[:4], b"DDS ")
            self.assertEqual(struct.unpack_from("<II", data, 12), (2, 2))
            self.assertEqual(data[128:], bytes(range(16)))
            raw.write_bytes(b"short")
            with self.assertRaisesRegex(ValueError, "incomplete"):
                clip.pack_dds_frames(raw, root, 2, 2)

    def test_experimental_texture_record(self):
        spec = importlib.util.spec_from_file_location(
            "inspect_tv", clip.ROOT / "scripts/inspect_tv_textures.py")
        inspector = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(inspector)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for i in range(2):
                (root / f"frame_{i:06d}.dds").write_bytes(clip.dds_header(2, 2) + bytes([i]) * 16)
            clip.pack_texture_record(root, 2, 2, 12, "textures/museum/ca_tv_test.dds", 2)
            record = (root / "animation.texture-record").read_bytes()
            metadata = inspector.inspect(record)[0]
            self.assertEqual((metadata["frames"], metadata["fps"], metadata["format"],
                              metadata["width"], metadata["mips"]), (2, 12, 0, 2, 1))
            self.assertEqual(record[-16:], bytes([1]) * 16)
        for name in ("../bad.dds", "textures/../bad.dds", "textures/a;bad.dds"):
            with self.subTest(name=name), self.assertRaises(ValueError):
                clip.texture_name(name)

    @unittest.skipUnless(shutil.which("ffmpeg") and shutil.which("ffprobe"), "FFmpeg tools unavailable")
    def test_real_conversion(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source.mkv"
            subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-f", "lavfi",
                            "-i", "color=c=blue:s=160x90:r=10", "-t", "2", "-c:v", "ffv1",
                            str(source)], check=True)
            output = clip.prepare(source, "https://youtu.be/abcdefghijk", "0.2", "1.2",
                                  root / "out", width=32, height=32, fps=5, frame_format="dds")
            self.assertEqual(len(list(output.glob("*.dds"))), 5)

    def test_duration_and_repository_output(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "input.mp4"
            source.touch()
            with self.assertRaisesRegex(ValueError, "outside"):
                clip.prepare(source, "https://youtu.be/abcdefghijk", "2", "5", clip.ROOT / "output")
            info = json.dumps({"format": {"duration": "4"}, "streams": [{"codec_type": "video"}]})
            with patch.object(clip, "run_checked", return_value=info):
                with self.assertRaisesRegex(ValueError, "duration"):
                    clip.prepare(source, "https://youtu.be/abcdefghijk", "2", "5", Path(directory) / "out")


if __name__ == "__main__":
    unittest.main()
