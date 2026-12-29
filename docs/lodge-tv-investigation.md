# Lodge TV playback investigation

## What the game does

The GOG CALI and CALI_NIGHT level packs contain a `ca.props.LodgeTV` script and three geometry objects named `TVScreen1`, `TVScreen2`, and `TVScreen3`. The script finds these objects by name. On a channel change it hides the current object, stops its looping sound, advances the channel with wraparound, shows the next object, and starts that channel's sound. The item interaction calls the same channel change. Day and night use different sound cues.

The CALI pack refers to `cali_tvscreen1.plb`, `cali_tvscreen2.plb`, and `cali_tvscreen3.plb` and their respective `ca_tv_cowboy_00.tga`, `ca_tv_kungfoo_00.tga`, and `ca_tv_spacewar_00.tga` texture paths. This points to authored mesh and texture assets for the cartoons. The channel script does not call a movie player. The exact frame count, playback rate, texture dimensions, and packaging requirements still need confirmation from the compiled texture records or a live inspection.

The game's [render Lua bindings](https://github.com/coreydwillis/psychonauts-decomp/blob/main/src/game/render_lua.cpp) expose texture loading, base-texture assignment, and animated texture frame, rate, and play-mode controls. Frame control operates on an already loaded animated texture. The [procedural texture binding](https://github.com/coreydwillis/psychonauts-decomp/blob/main/src/game/script_lua.cpp) creates a texture handle. No Lua pixel-upload binding was identified in the inspected bindings.

## Custom loops

The decompiled [texture reader](https://github.com/coreydwillis/psychonauts-decomp/blob/main/src/game_extra/resource.cpp)
reads an optional animation record and then one renderer texture per frame.
The [renderer pack format](https://github.com/coreydwillis/psychonauts-decomp/blob/main/src/game_extra/texture_files.cpp)
stores each texture's entry and mip surfaces. The animation record holds a
frame count, current and loop frames, timing, frame rate and play mode.
Individual PNG files are therefore preparation inputs and cannot be loaded
as a single animated texture by `SetAnimatedTextureFrame`.

The local GOG CALI and CALI_NIGHT packs contain three validated TV records.
Each uses 256×256 DXT1 textures with nine mip levels. The cowboy channel has
three frames at 12 fps, and the other two have two frames at 4 fps.
Inspect a locally owned pack with
`python scripts/inspect_tv_textures.py --pack /path/to/CALI.ppf`.
The inspector reports metadata only and does not extract game pixels.

The [Lua binding](https://github.com/coreydwillis/psychonauts-decomp/blob/main/src/game/render_lua.cpp)
for `SetBaseTexture` takes a mesh and an already loaded texture. A prototype
must first establish a valid packed texture and confirm the screen's UVs.
Then test `SetBaseTexture`, `SetAnimatedTextureFrame` and
`RestoreBaseTexture` on a disposable game copy. The [clip tool](museum-clip-tool.md)
can replace a named texture in a local pack copy. Live behavior remains unverified.
The clip tool can prepare both day and night pack copies with the same record.
Both inspected GOG packs contain the three TV texture names. Replacing an existing
record is intended to let the original channel switch select the new animation.
The engine's handling of the uncompressed record still needs a live check.

Start with an original, licensed short animation packaged as a game texture and a separate screen mesh or a reversible base-texture override. Test loading the texture and assigning it to the screen with `SetBaseTexture`. Confirm the texture's frame layout, rate, dimensions, UVs, and asset-loading requirements using the game's pack tools. Use `SetAnimatedTextureFrame` or the texture's play mode for looping where supported. Keep the original channels available and restore their material and audio when leaving the lodge.

For multiplayer, share an allowlisted channel identifier and a host start time. Each client loads its own matching asset and derives the frame from elapsed time. Fall back to an original channel if the asset is missing. Test switching, looping, level reload, and two clients before enabling host control. Verify the same Lua calls and asset loading on Windows, Linux, macOS, and Recomp. Those runtime checks are still open.

## YouTube

The local [clip preparation tool](museum-clip-tool.md) accepts an authorized
source file, a reference URL and timecodes. It produces frames and optional
audio for the remaining texture-packaging work.

The [official iframe API](https://developers.google.com/youtube/iframe_api_reference) controls a browser player. Its [required functionality](https://developers.google.com/youtube/terms/required-minimum-functionality) includes visibility and control requirements, and [developer policies](https://developers.google.com/youtube/terms/developer-policies) require attribution and restrict background playback. A video URL alone does not supply an engine texture. The inspected Lua bindings provide no browser-to-texture bridge. A 3D screen also introduces occlusion and attribution problems for an embedded player.

For Museum mode, the local tool accepts a YouTube URL and start/stop timecodes. It can prepare a video-only section through yt-dlp or use an authorized local file. Use it only for content you have permission to use. Generated media stays outside the repository. The experimental texture record can be inserted into a pack copy. Live playback still needs a check. Track this in [#488](https://github.com/coreydwillis/brain-tumbler/issues/488).

An optional external browser player is another option. In-world live YouTube playback needs separate platform-specific browser integration and a policy review before implementation.

## Verification scope

The script and asset references were inspected in the local GOG level pack. Engine binding behavior was checked against the decompilation. A custom loop has not yet been demonstrated in the game, and the platform-specific runtime behavior remains to be tested.
