# Museum TV clip preparation

The clip tool prepares an authorized local video for the Museum TV texture
work. It records the YouTube source URL and time range in a local manifest.
It never downloads from YouTube or uploads media. Obtain a source file you
have permission to use before running it.

Install FFmpeg and FFprobe, then run from the repository root.

```sh
python scripts/museum_clip.py --url "https://youtu.be/abcdefghijk" \
  --source "/path/to/authorized-video.mp4" --start 00:12.5 --stop 00:17.5 \
  --output "/path/outside/repository/museum-clip" --width 256 --height 256 --fps 15
```

Use `--audio` to include a PCM WAV. The output directory must be new and
outside the repository. The tool writes numbered PNG frames and `clip.json`.
Use `--frame-format dds` for individual uncompressed A8R8G8B8 DDS frames.
With DDS frames, `--texture-record textures/museum/clip.dds` also writes an
experimental serialized animation record. It supports 2–256 frames and uses
one mip level. This record is intended for pack-format development and does
not install itself into the game.
It removes incomplete output if conversion fails. Use `--ffmpeg` and
`--ffprobe` to specify executable paths when they are not on PATH.

The default dimensions and frame rate are preparation settings. The record
writer has passed structural checks, but the game has not loaded the record.
Pack integration, screen assignment and playback remain to be verified. See
[the TV investigation](lodge-tv-investigation.md).
Generated frames, audio and manifests should remain local.
