# Psychonauts File Formats

What psycoopdx knows about the game's files, so you can work on it without the game installed. Everything here was worked out by reading an installed copy. The repository holds names and layouts only, never game content.

For names, search the generated lists in [game-reference](game-reference/):

| List | What it answers |
| :--- | :--- |
| [functions.md](game-reference/functions.md) | Which functions can a game script call, and with what arguments? |
| [scripts.md](game-reference/scripts.md) | Which classes exist, in which levels, and what methods do they have? |
| [animations.md](game-reference/animations.md) | Which animations can a level load? |
| [models.md](game-reference/models.md) | Which models can a level load? |
| [sounds.md](game-reference/sounds.md) | What sound effects and music can be played? |

## Look Up More With `game_files.py`

If you have the game, `scripts/game_files.py` reads it without changing anything:

```sh
python scripts/game_files.py list dartnew/dance      # find files by name
python scripts/game_files.py scripts RankPower       # a class, its methods and levels
python scripts/game_files.py names Dart              # every name and text a script uses
python scripts/game_files.py functions Camera        # functions with Camera in the name
python scripts/game_files.py reference               # rebuild docs/game-reference
```

Set the game folder with `--game` or `PSYCHONAUTS_DIR`. The `functions` command reads the Windows GOG `Psychonauts.exe`. If you don't have the game, ask someone who does to run a command and paste the result.

## Where Things Are

| Path | Contents |
| :--- | :--- |
| `Psychonautsdata2.pkg` | 13,490 loose files: animations, textures, shaders, animation events |
| `WorkResource/Scripts/packfile/common.lpf` | 32 scripts that are always loaded |
| `WorkResource/PCLevelPackFiles/<LEVEL>.ppf` | One level's models, textures and scripts |
| `WorkResource/PCLevelPackFiles/<LEVEL>.apf` | One level's animations |
| `WorkResource/Sounds/*.icb`, `*.isb` | Sound cue names, and the sounds themselves |
| `WorkResource/Localization/<Language>/*.lub` | Compiled Lua tables with the text of each spoken line |

All numbers are little-endian.

## `.pkg` Package

The header is 512 bytes and starts with eight `u32` values: magic, version, end of the index, file count, folder offset, folder count, names offset, extensions offset. Then:

- **File records**, 16 bytes each: `u8`, `u16` extension offset, `u8`, `u32` name offset, `u32` data offset, `u32` size. The data isn't compressed.
- **Folder nodes**, 12 bytes each: a letter, a padding byte, then five `u16` values: lower letter, higher letter, next letter, first file, end file. Folder paths are stored as a search tree, one letter per node.
- **Names**, then **extensions**, as zero-terminated text.

## `.lpf` and `.ppf` Scripts

A script is stored as a `u16` name length, the name, a zero byte, a `u32` size, and a compiled Lua 4.0 chunk that starts with `1B 4C 75 61 40`.

Differences from standard Lua 4.0:

- Instructions are 16 bits: 6 for the opcode, 10 for the argument. This limits the size of one function, so psycoopdx's own scripts are split into chunks.
- Numbers are 32-bit floats. Whole numbers above 16,777,216 lose precision.

The source name is always `(none)` and there are no line numbers, so the game's script errors don't say where they happened.

## `.jan` Animation

The `u16` at byte 10 is the length in frames. Playback is 30 frames per second. The joint tree starts at byte 18. Each joint is:

1. `u32` name length, then the name
2. `u16` track count, then each track: `u16` type, `u16` key count, and the keys
3. `u16` child count, then each child joint

| Track type | Key |
| :--- | :--- |
| 0 | `u16` frame, three floats: position |
| 1 | `u16` frame, four floats: rotation as x, y, z, w |
| 2 | 14 bytes, probably scale |
| 3 | 8 bytes, unknown |

Joint names decide which models an animation fits. An animation made for one skeleton does nothing useful on another, so psycoopdx converts some of them in `src/mods/character_asset_cache.h`.

## Sounds and Voice Lines

Cue names in `.icb` files are UTF-16. A spoken line is named like `BBAP008RA`:

| Part | Meaning |
| :--- | :--- |
| `BB` | Where it's from, such as `CA` for camp or `GL` for anywhere |
| `AP` | The conversation |
| `008` | The line number |
| `RA` | Who speaks: `RA` is Raz, `LI` Lili, `DO` Dogen, `SA` Sasha, `MI` Milla |

The same name is the key for its text in the `.lub` tables. A cue is only heard if its sound bank is loaded. psycoopdx writes these as `CUE@bank` and loads the bank first.
