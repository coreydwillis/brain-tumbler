# Museum TV clip preparation

The clip tool prepares authorized video for the Museum TV texture work.
It records the time range in a local manifest, with the YouTube URL when supplied.
Supply `--source` to work entirely offline. To download a video-only section
with yt-dlp, explicitly pass `--confirm-download-permission` after obtaining
the necessary permission from YouTube and the rights holder. No media is uploaded.

Install FFmpeg and FFprobe, and install yt-dlp only for authorized URL downloads. Run from the
repository root.

```sh
python scripts/museum_clip.py --url "https://youtu.be/abcdefghijk" \
  --confirm-download-permission --start 00:12.5 --stop 00:17.5 \
  --output "/path/outside/repository/museum-clip"
```

For an authorized local file, the YouTube URL is optional. To also export audio, use

```sh
python scripts/museum_clip.py --url "https://youtu.be/abcdefghijk" \
  --source "/path/to/authorized-video.mp4" --start 00:12.5 --stop 00:17.5 \
  --output "/path/outside/repository/museum-clip" --audio
```

Pass `--channel-id lodge-news` to record a stable channel ID in `clip.json`.
Reuse the ID when replacing the channel's clip. IDs use 1–48 lowercase letters,
digits, underscores or hyphens and start with a letter or digit.

Use `--audio` with `--source` to include a PCM WAV. The output directory must be new and
outside the repository. The tool writes numbered PNG frames and `clip.json`.
Use `--frame-format dds` for individual uncompressed A8R8G8B8 DDS frames.
With DDS frames, `--texture-record textures/museum/clip.dds` also writes an
experimental serialized animation record. It supports 2–256 frames and uses
one mip level. The tool checks the frame count and 256 MiB pack limit before
conversion. This record is intended for pack-format development and does
not install itself into the game.
It removes incomplete output if conversion fails. Use `--ffmpeg`, `--ffprobe`
and `--downloader` to specify executable paths when they are not on PATH.

The default dimensions and frame rate are preparation settings. The record
writer has passed structural checks, but the game has not loaded the record.

For an experimental pack copy, prepare the record with the exact texture name
already present in your local PC level pack. The inspector lists matching names.

~~~text
python scripts/inspect_tv_textures.py --pack "/local/game/CALI.ppf"
python scripts/museum_texture_pack.py --pack "/local/game/CALI.ppf" \
  --record "/local/clip/animation.texture-record" --output "/local/test/CALI.ppf"
~~~

The output must be a new file outside the repository. The tool replaces one
matching texture in the copy and preserves the other pack sections. It refuses
missing or duplicate names and leaves the original pack untouched. Use a
disposable game copy for any runtime experiments. The uncompressed texture
format, UV mapping, screen assignment, looping and playback still need an
in-game check. See
[the TV investigation](lodge-tv-investigation.md).

Use `--target-texture` to reuse a prepared clip for a different existing
channel. The inspector prints the exact texture names. Only the record name
changes during retargeting, so the frames do not need to be generated again.

~~~text
python scripts/museum_texture_pack.py --pack "/local/game/CALI.ppf" \
  --record "/local/clip/animation.texture-record" --output "/local/test/CALI.ppf" \
  --target-texture "textures/leveltextures/ca_campgrounds/ca_tv_cowboy_00.dds"
~~~

To prepare the clip and matching day and night packs in one command, give the
tool the exact texture name from the inspector and both source packs.

~~~text
python scripts/museum_clip.py --source "/local/video.mp4" --start 00:12 --stop 00:17 \
  --lodge-packs "/local/game/CALI.ppf" "/local/game/CALI_NIGHT.ppf" \
  --texture-record "textures/leveltextures/ca_campgrounds/ca_tv_cowboy_00.dds" \
  --channel-id lodge-test --output "/local/test-clip"
~~~

This selects DDS frames by default and writes both copies under `lodge-packs/`
in the clip output. If conversion or either pack copy fails, the tool leaves
no finished clip directory. The original packs remain untouched.

If the clip is already prepared, use the same record in both packs.
The texture name must exist in each source pack. The tool creates a new
directory containing `CALI.ppf` and `CALI_NIGHT.ppf`.

~~~text
python scripts/museum_texture_pack.py --pack "/local/game/CALI.ppf" \
  --night-pack "/local/game/CALI_NIGHT.ppf" \
  --record "/local/clip/animation.texture-record" --lodge-output "/local/test-packs"
~~~

If either pack cannot be updated, the new copies are removed. To test, copy
the game to a disposable location, keep backups of both original packs, and
replace the two packs in the disposable copy. Enter the lodge by day and at
night, cycle through all channels, leave and return, and check the loop and
original channel sounds. Restore the backups to undo the experiment. The tool
does not change the installed game.
Generated frames, audio and manifests should remain local.
