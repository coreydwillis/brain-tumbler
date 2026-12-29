# Museum TV clip preparation

The clip tool prepares authorized video for the Museum TV texture work.
It records the YouTube source URL and time range in a local manifest.
With a URL alone, it uses yt-dlp to download the requested video-only section
to a temporary directory. Use it only for videos you have permission to use.
No media is uploaded. Supply `--source` to work entirely offline.

Install FFmpeg and FFprobe, and install yt-dlp for URL input. Run from the
repository root.

```sh
python scripts/museum_clip.py --url "https://youtu.be/abcdefghijk" \
  --start 00:12.5 --stop 00:17.5 --output "/path/outside/repository/museum-clip"
```

For an authorized local file, including optional audio, use

```sh
python scripts/museum_clip.py --url "https://youtu.be/abcdefghijk" \
  --source "/path/to/authorized-video.mp4" --start 00:12.5 --stop 00:17.5 \
  --output "/path/outside/repository/museum-clip" --audio
```

Use `--audio` with `--source` to include a PCM WAV. The output directory must be new and
outside the repository. The tool writes numbered PNG frames and `clip.json`.
Use `--frame-format dds` for individual uncompressed A8R8G8B8 DDS frames.
With DDS frames, `--texture-record textures/museum/clip.dds` also writes an
experimental serialized animation record. It supports 2–256 frames and uses
one mip level. This record is intended for pack-format development and does
not install itself into the game.
It removes incomplete output if conversion fails. Use `--ffmpeg`, `--ffprobe`
and `--downloader` to specify executable paths when they are not on PATH.

The default dimensions and frame rate are preparation settings. The record
writer has passed structural checks, but the game has not loaded the record.
Pack integration, screen assignment and playback remain to be verified. See
[the TV investigation](lodge-tv-investigation.md).
Generated frames, audio and manifests should remain local.
