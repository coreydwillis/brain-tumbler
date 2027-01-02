# Mod pack authoring

## Launcher Mods page

The Mods page lists installed version 1 packs, shows their requirements and
lets you enable or disable each pack. Changes apply the next time the game
loads mods. Open Folder shows the files and Refresh picks up external changes.
Remove a selected pack from the launcher after closing the game. The launcher
moves the complete pack to a new folder inside a sibling `-backups` directory
and shows the location. To restore it, close the game and move the pack folder
back into the mods directory. On Linux, use **Import Mod Pack** to install a
validated ZIP or **Update** on a pack to replace it with a ZIP of the same ID.
Updates preserve the enabled state and back up the previous files. Close the
game before importing or updating. On Windows and macOS, use the standalone
Mod Studio's Mod Packs window to install or update ZIPs. Loose Lua mods remain
supported and are not listed on this page.


The offline mod pack tool validates, exports and installs Lua source packs.
The standalone Mod Studio editor and pack manager are available with Python and Tk:

~~~text
python scripts/mod_studio.py
~~~

Choose New to create a Lua or game mode template, or Open to edit an existing
project. The Manifest and Lua script tabs edit manifest.json and main.lua.
Save preserves the file's line endings and refuses to overwrite changes made
outside the editor. Validate checks the pack format and runtime restrictions.
It does not execute Lua or check its syntax. Export writes a new ZIP outside
the project. Stage installs into a separately chosen test mods directory.
Close any running launcher, then choose **Test in Game** and select your
installed Brain Tumbler launcher (the app bundle on macOS, or the executable
on Windows or native Linux). Pick a folder to hold the test snapshot. The editor
opens the launcher with that snapshot as its mods directory. Launch multiplayer
from the launcher to load the test mod. Each test gets its own snapshot, so
you can edit the project while a previous test is running. Delete old
snapshots after closing the game and launcher. Flatpak launch is outside this
workflow.

For installed packs, open **Mod Packs** in the editor and choose the mods
directory used by your game. See [Installing Community Mods](modding-api.md#installing-community-mods)
for its location. If the folder does not exist, use **Enter Path**. The first
ZIP installation creates that folder. The manager shows each pack's name, version, author, and state.
Select a pack for additional manifest details or to enable, disable, update,
or remove it. Install ZIP uses the same validation as the command-line installer.
Updates and removals keep the previous files in a separate sibling backup folder
named after your mods folder with a `-backups` suffix. The manager shows the path
after the operation. Close the game before changing packs. Existing loose Lua
mods remain available to the game.

Create an editable starter project with either template:

~~~text
python scripts/mod_pack.py init lua camp-greeter path/to/camp-greeter
python scripts/mod_pack.py init mode touch-rush path/to/touch-rush
~~~

The destination must be a new directory. The Lua template adds a chat command.
The mode template awards a point for touching another player, with a one-second
cooldown per player. Edit main.lua and manifest.json, then validate the project
and use the pack command below to export it. Template IDs use up to 24 lowercase letters,
digits, underscores or hyphens and must begin with a letter or digit.
Generated Lua identifiers use a `bt_` prefix and 20 hexadecimal characters
from the SHA-256 hash of the template ID. They stay within runtime limits
and avoid collisions with built-in mode names. Edit the generated names if desired.

To check a project and stage it in a separate test mods directory, run

~~~text
python scripts/mod_pack.py validate-project path/to/touch-rush
python scripts/mod_pack.py stage path/to/touch-rush path/to/test-mods
~~~

Validation checks the pack and current runtime restrictions without writing
files. Staging installs into the directory you specify and refuses to replace
an existing mod. Set `BRAIN_TUMBLER_MODS_DIR` to the absolute path of that
directory in the environment used to launch the game. The commands do not start
the game or change launcher settings. Close the game before changing test mods.
The launcher's Open Multiplayer Mods Folder command uses the override too.
On Windows, an override also skips copying bundled examples into the game
folder, keeping a Mod Studio test separate from the normal installation.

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
python scripts/mod_pack.py update sample-mode-new.zip path/to/brain_tumbler_mods path/to/mod-backups
python scripts/mod_pack.py remove path/to/brain_tumbler_mods sample-mode path/to/mod-backups
~~~

The exporter refuses to overwrite an existing archive. Validation checks the
manifest, paths, file types, source encoding, size limits and ZIP CRCs without
extracting files. Packs may contain at most 512 entries, 4 MiB per file and
16 MiB of uncompressed file data. Archives are limited to 32 MiB. Links,
executable files, encrypted entries and paths outside the pack are rejected.

Installation uses the same validation and creates a new directory named after
the pack ID in the supplied mods directory. The game discovers the pack after
all files have been written. Existing packs and loose mods with the same name
are preserved. Close the game before updating or removing a pack. Updates
validate the replacement, retain the previous pack in the backup directory,
and preserve the enabled or disabled state. Removal moves the entire pack
to a new backup directory and prints its location. Use a backup directory
outside the mods directory on the same filesystem. Local edits remain in the
backup. To restore one, move its inner pack directory back into the mods
directory after removing any conflicting pack.

The list and toggle commands recognize installed packs by their manifest.
Disabling renames the pack's entry point, and enabling restores it. Close the
game before changing the enabled state.

Packs with requirements, conflicts or client content are refused until the
launcher can verify compatibility. This includes `requires` and `incompatible`
headers in the leading comments of main.lua. The entry point must be at most
256 KiB, matching the runtime limit. Only install Lua source from authors you
trust. The runtime applies its existing Lua sandbox.
