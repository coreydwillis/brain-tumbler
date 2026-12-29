# Mod pack authoring

The offline mod pack tool validates, exports and installs Lua source packs.
Launcher import and the graphical Mod Studio remain separate work.

Create an editable starter project with either template:

~~~text
python scripts/mod_pack.py init lua camp-greeter path/to/camp-greeter
python scripts/mod_pack.py init mode touch-rush path/to/touch-rush
~~~

The destination must be a new directory. The Lua template adds a chat command.
The mode template awards a point for touching another player, with a one-second
cooldown per player. Edit main.lua and manifest.json, then use the pack command
below to export the project. Template IDs use up to 24 lowercase letters,
digits, underscores or hyphens and must begin with a letter or digit.

A source folder contains a root manifest.json and main.lua. Additional .txt or
.md documentation may be included in subdirectories. The exporter can include
Lua source files, but the current runtime loads only the root main.lua, so the
installer rejects additional Lua files.

~~~json
{
  "formatVersion": 1,
  "id": "sample-mode",
  "name": "Sample Mode",
  "version": "1.0",
  "author": "Your name",
  "description": "A sample game mode",
  "requires": "",
  "incompatible": "",
  "clientRequired": false
}
~~~

The id is the intended mod directory name. Use the same name and description
in the Lua file's metadata comments for the current mod host. Version and
requirements comments can be included as well. The clientRequired field records
author intent for future launcher support. It does not currently enforce
client installation.

From the repository root, run

~~~text
python scripts/mod_pack.py pack path/to/source sample-mode.zip
python scripts/mod_pack.py validate sample-mode.zip
python scripts/mod_pack.py install sample-mode.zip path/to/brain_tumbler_mods
python scripts/mod_pack.py list path/to/brain_tumbler_mods
python scripts/mod_pack.py disable path/to/brain_tumbler_mods sample-mode
python scripts/mod_pack.py enable path/to/brain_tumbler_mods sample-mode
~~~

The exporter refuses to overwrite an existing archive. Validation checks the
manifest, paths, file types, source encoding, size limits and ZIP CRCs without
extracting files. Packs may contain at most 512 entries, 4 MiB per file and
16 MiB of uncompressed file data. Archives are limited to 32 MiB. Links,
executable files, encrypted entries and paths outside the pack are rejected.

Installation uses the same validation and creates a new directory named after
the pack ID in the supplied mods directory. The game discovers the pack after
all files have been written. Existing packs and loose mods with the same name
are preserved. Remove an installed pack by moving its directory out of the
mods directory while the game is closed.

The list and toggle commands recognize installed packs by their manifest.
Disabling renames the pack's entry point, and enabling restores it. Close the
game before changing the enabled state.

Packs with requirements, conflicts or client content are refused until the
launcher can verify compatibility. This includes `requires` and `incompatible`
headers in the leading comments of main.lua. The entry point must be at most
256 KiB, matching the runtime limit. Only install Lua source from authors you
trust. The runtime applies its existing Lua sandbox.
