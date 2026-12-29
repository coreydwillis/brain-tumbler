# Mod pack authoring

The offline mod pack tool validates and exports Lua source packs. It does not
install packs or change the game. Launcher import and Mod Studio integration
remain separate work.

A source folder contains a root manifest.json and main.lua. Additional Lua
source files and .txt or .md documentation may be included in subdirectories.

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
~~~

The exporter refuses to overwrite an existing archive. Validation checks the
manifest, paths, file types, source encoding, size limits and ZIP CRCs without
extracting files. Packs may contain at most 512 entries, 4 MiB per file and
16 MiB of uncompressed file data. Archives are limited to 32 MiB. Links,
executable files, encrypted entries and paths outside the pack are rejected.
