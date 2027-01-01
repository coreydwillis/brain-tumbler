"""Prepare a local, authorized video segment for Museum TV texture packaging."""

import argparse
from decimal import Decimal, InvalidOperation
import json
import math
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
from urllib.parse import parse_qs, urlsplit


ROOT = Path(__file__).resolve().parents[1]
VIDEO_ID = re.compile(r"[A-Za-z0-9_-]{11}\Z")
CHANNEL_ID = re.compile(r"[a-z0-9][a-z0-9_-]{0,47}\Z")
MAX_RECORD = 256 * 1024 * 1024


def time_seconds(value):
    """Accept seconds, MM:SS or HH:MM:SS with optional fractional seconds."""
    parts = str(value).strip().split(":")
    if not 1 <= len(parts) <= 3 or any(not re.fullmatch(r"\d+(?:\.\d+)?", p) for p in parts):
        raise ValueError("use seconds, MM:SS or HH:MM:SS")
    if any("." in p for p in parts[:-1]):
        raise ValueError("only seconds may have a fractional part")
    try:
        numbers = [Decimal(p) for p in parts]
    except InvalidOperation as exc:
        raise ValueError("invalid timecode") from exc
    if len(numbers) > 1 and any(n >= 60 for n in numbers[1:]):
        raise ValueError("minutes and seconds after a colon must be below 60")
    total = Decimal(0)
    for n in numbers:
        total = total * 60 + n
    return total


def youtube_id(url):
    """Validate a YouTube video URL."""
    parsed = urlsplit(url)
    if parsed.scheme not in ("https", "http") or parsed.username or parsed.password or parsed.port:
        raise ValueError("expected a YouTube URL")
    host = (parsed.hostname or "").lower()
    parts = parsed.path.strip("/").split("/")
    if host == "youtu.be" and len(parts) == 1:
        video = parts[0]
    elif host in ("youtube.com", "www.youtube.com", "m.youtube.com"):
        if parts == ["watch"]:
            video = parse_qs(parsed.query).get("v", [""])[0]
        elif len(parts) == 2 and parts[0] in ("shorts", "embed"):
            video = parts[1]
        else:
            video = ""
    else:
        video = ""
    if not VIDEO_ID.fullmatch(video):
        raise ValueError("expected a YouTube watch, short or embed URL with a video ID")
    return video


def run_checked(command):
    try:
        return subprocess.run(command, check=True, capture_output=True, text=True).stdout
    except FileNotFoundError as exc:
        raise ValueError(f"required executable not found: {command[0]}") from exc
    except subprocess.CalledProcessError as exc:
        raise ValueError((exc.stderr or "media processing failed").strip()[-1200:]) from exc


def download_section(url, start, stop, directory, downloader="yt-dlp", ffmpeg="ffmpeg", *, authorized=False):
    """Download only a video stream for the requested section into a temporary directory."""
    if not authorized:
        raise ValueError("URL downloads require explicit confirmation of permission")
    video = youtube_id(url)
    start, stop = time_seconds(start), time_seconds(stop)
    if stop <= start:
        raise ValueError("stop must be later than start")
    directory = Path(directory).resolve()
    # Canonicalize the URL and disable user configuration, playlists and audio downloads.
    command = [downloader, "--ignore-config", "--no-playlist", "--no-progress", "--no-warnings",
               "--format", "bestvideo", "--download-sections", f"*{start}-{stop + 2}",
               "--force-keyframes-at-cuts"]
    if ffmpeg != "ffmpeg":
        command += ["--ffmpeg-location", str(ffmpeg)]
    command += ["--output", str(directory / "source.%(ext)s"), "--print", "after_move:filepath",
               "--", f"https://www.youtube.com/watch?v={video}"]
    result = run_checked(command).strip().splitlines()
    if not result:
        raise ValueError("downloader did not report a video file")
    source = Path(result[-1]).resolve()
    if directory not in source.parents or not source.is_file():
        raise ValueError("downloader did not produce a video in the temporary directory")
    return source


def dds_header(width, height):
    """Uncompressed A8R8G8B8 DDS, matching the game's supported texture format."""
    header = bytearray(128)
    header[:4] = b"DDS "
    for offset, value in ((4, 124), (8, 0x100F), (12, height), (16, width),
                          (20, width * 4), (28, 1), (76, 32), (80, 0x41),
                          (88, 32), (92, 0x00FF0000), (96, 0x0000FF00),
                          (100, 0x000000FF), (104, 0xFF000000), (108, 0x1000)):
        struct.pack_into("<I", header, offset, value)
    return bytes(header)


def pack_dds_frames(raw, stage, width, height):
    frame_size = width * height * 4
    header = dds_header(width, height)
    count = 0
    with raw.open("rb") as frames:
        while pixels := frames.read(frame_size):
            if len(pixels) != frame_size:
                raise ValueError("incomplete raw video frame")
            (stage / f"frame_{count:06d}.dds").write_bytes(header + pixels)
            count += 1
    raw.unlink()
    return count


def texture_name(value):
    name = value.replace("/", "\\").lower()
    parts = name.split("\\")
    if (len(name.encode("ascii", errors="replace")) > 254 or not name.isascii()
            or len(parts) < 2 or parts[0] != "textures"
            or any(not re.fullmatch(r"[a-z0-9_ .-]+", p) or p in (".", "..") for p in parts[1:])
            or not name.endswith(".dds")):
        raise ValueError("texture record name must be a safe textures/.../*.dds path")
    return name.encode("ascii") + b"\0"


def check_record_size(width, height, name, count):
    encoded = texture_name(name)
    if not 2 <= count <= 256:
        raise ValueError("texture records require 2–256 frames")
    if 40 + 2 + len(encoded) + 28 + count * (44 + width * height * 4) > MAX_RECORD:
        raise ValueError("texture record exceeds the 256 MiB pack limit")
    return encoded


def pack_texture_record(stage, width, height, fps, name, count):
    """Write an experimental EGameTexture record for a future pack integration."""
    encoded = check_record_size(width, height, name, count)
    # Pointer fields are presence markers in the pack reader. The engine replaces them on load.
    game_texture = struct.pack("<5IfiiiI", 1, 1, 0, 1, 1, -1.0, -1, -1, 0, 0x30000)
    animation = struct.pack("<IffffiB3x", count, 0.0, 0.0, 0.0, float(fps), 0, 1)
    # ETexture: A8R8G8B8, flat, one mip level.
    texture = struct.pack("<11I", 1, 0, 0, 0x30020, width, height, 1, 1, 0, 0, 0)
    with (stage / "animation.texture-record").open("wb") as out:
        out.write(game_texture + struct.pack("<H", len(encoded)) + encoded + animation)
        for i in range(count):
            frame = (stage / f"frame_{i:06d}.dds").read_bytes()
            if frame[:128] != dds_header(width, height) or len(frame) != 128 + width * height * 4:
                raise ValueError("invalid DDS frame for texture record")
            out.write(texture)
            out.write(frame[128:])


def validate_options(start, stop, width, height, fps, frame_format, texture_record, channel_id):
    if not (1 <= width <= 4096 and 1 <= height <= 4096 and 1 <= fps <= 120):
        raise ValueError("dimensions must be 1–4096 and frame rate 1–120")
    if frame_format not in ("png", "dds"):
        raise ValueError("frame format must be png or dds")
    if channel_id is not None and not CHANNEL_ID.fullmatch(channel_id):
        raise ValueError("channel ID must be 1–48 lowercase letters, digits, underscores or hyphens")
    if texture_record is not None:
        if frame_format != "dds":
            raise ValueError("texture records require --frame-format dds")
        check_record_size(width, height, texture_record, math.ceil((stop - start) * fps))


def local_output(output):
    output = Path(output).resolve()
    if output == ROOT or ROOT in output.parents or any((parent / ".git").exists() for parent in output.parents):
        raise ValueError("output must be outside the repository")
    if output.exists():
        raise ValueError("output already exists; choose a new path")
    return output


def validate_lodge_packs(lodge_packs, texture_record):
    if not lodge_packs:
        return
    if not texture_record:
        raise ValueError("lodge packs require an existing texture name in --texture-record")
    day, night = map(Path, lodge_packs)
    if not day.is_file() or not night.is_file():
        raise ValueError("both lodge pack source files must exist")
    if day.samefile(night):
        raise ValueError("day and night packs must be different files")


def prepare(source, url, start, stop, output, width=256, height=256, fps=15,
            audio=False, ffmpeg="ffmpeg", ffprobe="ffprobe", frame_format="png", texture_record=None,
            source_range=None, channel_id=None, lodge_packs=None):
    source, output = Path(source).resolve(), local_output(output)
    video = youtube_id(url) if url is not None else None
    start, stop = time_seconds(start), time_seconds(stop)
    if not source.is_file():
        raise ValueError("the authorized source file does not exist")
    if stop <= start:
        raise ValueError("stop must be later than start")
    validate_options(start, stop, width, height, fps, frame_format, texture_record, channel_id)
    validate_lodge_packs(lodge_packs, texture_record)
    try:
        info = json.loads(run_checked([ffprobe, "-v", "error", "-show_format",
                                       "-show_streams", "-of", "json", str(source)]))
        streams = info.get("streams", [])
        if not any(s.get("codec_type") == "video" for s in streams):
            raise ValueError("source has no video stream")
        duration = Decimal(str(info["format"]["duration"]))
        if not duration.is_finite() or stop > duration:
            raise ValueError("stop exceeds the source duration")
        if audio and not any(s.get("codec_type") == "audio" for s in streams):
            raise ValueError("source has no audio stream")
    except (KeyError, TypeError, InvalidOperation, json.JSONDecodeError) as exc:
        raise ValueError("could not determine source duration or streams") from exc
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".museum-clip-", dir=output.parent) as temporary:
        stage = Path(temporary) / "clip"
        stage.mkdir()
        common = [ffmpeg, "-nostdin", "-hide_banner", "-loglevel", "error", "-y",
                  "-ss", str(start), "-i", str(source), "-t", str(stop - start)]
        filters = (f"fps={fps},scale={width}:{height}:force_original_aspect_ratio=decrease,"
                   f"pad={width}:{height}:(ow-iw)/2:(oh-ih)/2,setsar=1")
        video_args = common + ["-map", "0:v:0", "-an", "-vf", filters]
        if frame_format == "dds":
            raw = stage / ".frames.bgra"
            run_checked(video_args + ["-pix_fmt", "bgra", "-f", "rawvideo", str(raw)])
            frames = pack_dds_frames(raw, stage, width, height)
        else:
            run_checked(video_args + ["-start_number", "0", str(stage / "frame_%06d.png")])
            frames = len(list(stage.glob("frame_*.png")))
        if not frames:
            raise ValueError("no frames were generated")
        if texture_record is not None:
            pack_texture_record(stage, width, height, fps, texture_record, frames)
        if lodge_packs:
            # The pack writer shares the clip module's record format constants.
            if __package__:
                from .museum_texture_pack import copy_lodge_packs
            else:
                from museum_texture_pack import copy_lodge_packs
            copy_lodge_packs(*lodge_packs, stage / "animation.texture-record", stage / "lodge-packs")
        if audio:
            run_checked(common + ["-map", "0:a:0", "-vn", "-c:a", "pcm_s16le", str(stage / "audio.wav")])
        original_start, original_stop = source_range or (start, stop)
        manifest = {"start_seconds": str(original_start),
                    "stop_seconds": str(original_stop), "width": width, "height": height,
                    "fps": fps, "frame_count": frames, "audio": audio,
                    "format": f"{frame_format}-frames"}
        if video is not None:
            manifest.update(source_url=url, youtube_id=video)
        if lodge_packs:
            manifest["lodge_packs"] = ["lodge-packs/CALI.ppf", "lodge-packs/CALI_NIGHT.ppf"]
        if channel_id is not None:
            manifest["channel_id"] = channel_id
        if texture_record is not None:
            manifest["texture_record"] = texture_record
        (stage / "clip.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        stage.rename(output)
    return output


def prepare_url(url, start, stop, output, downloader="yt-dlp", *, authorized=False, **options):
    """Prepare a URL segment using a temporary video-only download."""
    if not authorized:
        raise ValueError("URL downloads require explicit confirmation of permission")
    start, stop = time_seconds(start), time_seconds(stop)
    if stop <= start:
        raise ValueError("stop must be later than start")
    validate_options(start, stop, options.get("width", 256), options.get("height", 256), options.get("fps", 15),
                     options.get("frame_format", "png"), options.get("texture_record"), options.get("channel_id"))
    validate_lodge_packs(options.get("lodge_packs"), options.get("texture_record"))
    if options.get("audio"):
        raise ValueError("audio extraction requires an authorized local source")
    # Validate the destination before starting a network operation.
    output = local_output(output)
    with tempfile.TemporaryDirectory(prefix="museum-source-") as temporary:
        source = download_section(url, start, stop, temporary, downloader, options.get("ffmpeg", "ffmpeg"), authorized=True)
        return prepare(source, url, "0", str(stop - start), output,
                       source_range=(start, stop), **options)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--url", help="YouTube video URL, optional with a local source")
    parser.add_argument("--source", type=Path, help="Authorized local video file")
    parser.add_argument("--confirm-download-permission", action="store_true",
                        help="Confirm permission to download this video from YouTube")
    parser.add_argument("--start", required=True)
    parser.add_argument("--stop", required=True)
    parser.add_argument("--output", required=True, type=Path, help="New directory outside the repository")
    parser.add_argument("--width", type=int, default=256)
    parser.add_argument("--height", type=int, default=256)
    parser.add_argument("--fps", type=int, default=15)
    parser.add_argument("--frame-format", choices=("png", "dds"),
                        help="Individual frame format; DDS frames are not a packed animation")
    parser.add_argument("--lodge-packs", nargs=2, type=Path, metavar=("DAY", "NIGHT"),
                        help="Write experimental lodge pack copies from the specified originals")
    parser.add_argument("--channel-id", help="Stable local Museum TV channel ID, reused across clips")
    parser.add_argument("--texture-record", help="Experimental packed record name, such as textures/museum/clip.dds; requires DDS frames")
    parser.add_argument("--audio", action="store_true", help="Also extract a PCM WAV from a local source")
    parser.add_argument("--downloader", default="yt-dlp", help="yt-dlp executable for URL input")
    parser.add_argument("--ffmpeg", default="ffmpeg")
    parser.add_argument("--ffprobe", default="ffprobe")
    args = parser.parse_args()
    if args.url is None and args.source is None:
        parser.error("supply --source or --url")
    if args.frame_format is None:
        args.frame_format = "dds" if args.lodge_packs else "png"
    try:
        options = vars(args)
        downloader = options.pop("downloader")
        authorized = options.pop("confirm_download_permission")
        if options["source"] is None:
            options.pop("source")
            print(prepare_url(downloader=downloader, authorized=authorized, **options))
        else:
            if authorized:
                raise ValueError("download confirmation cannot be used with --source")
            print(prepare(**options))
    except (ValueError, OSError) as exc:
        parser.exit(1, f"error: {exc}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
