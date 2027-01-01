"""Launcher page for installed mod packs."""
import os
from pathlib import Path

from gi.repository import Adw, GLib, Gtk

from ..core.mods import installed_packs, remove_pack, set_enabled


def mods_folder() -> Path:
    override = os.environ.get("BRAIN_TUMBLER_MODS_DIR")
    return Path(override) if override else Path.home() / ".local/share/brain-tumbler-multiplayer/mods"


class ModsPage(Adw.PreferencesPage):
    def __init__(self, open_folder, notify):
        super().__init__()
        self.open_folder = open_folder
        self.notify = notify
        actions = Adw.PreferencesGroup(title="Mod Packs", description="Changes apply the next time the game loads mods.")
        self.add(actions)
        for title, callback in (("Open Mods Folder", lambda: open_folder(mods_folder())), ("Refresh", self.refresh)):
            row = Adw.ActionRow(title=title, activatable=True)
            row.add_suffix(Gtk.Image.new_from_icon_name("go-next-symbolic"))
            row.connect("activated", lambda _row, fn=callback: self.perform(fn))
            actions.add(row)
        self.packs = Adw.PreferencesGroup(title="Installed Packs")
        self.add(self.packs)
        self.rows = []
        self.perform(self.refresh)

    def perform(self, action):
        try:
            action()
        except (OSError, ValueError) as exc:
            self.notify(str(exc))

    def refresh(self):
        for row in self.rows:
            self.packs.remove(row)
        self.rows.clear()
        packs = installed_packs(mods_folder())
        if not packs:
            row = Adw.ActionRow(title="No installed packs", subtitle="Install a pack in Mod Studio, then refresh.")
            self.packs.add(row)
            self.rows.append(row)
        for pack in packs:
            details = [pack.version, pack.author]
            if pack.requires:
                details.append("Requires: " + pack.requires)
            if pack.incompatible:
                details.append("Conflicts: " + pack.incompatible)
            if pack.client_required:
                details.append("Client content required")
            row = Adw.SwitchRow(title=pack.name, subtitle=" · ".join(filter(None, details)))
            row.set_active(pack.enabled)

            def changed(widget, _param, pack=pack):
                try:
                    set_enabled(mods_folder(), pack.id, widget.get_active())
                except (OSError, ValueError) as exc:
                    self.notify(str(exc))
                    GLib.idle_add(self.refresh)

            row.connect("notify::active", changed)
            remove = Gtk.Button(label="Remove", valign=Gtk.Align.CENTER)
            remove.connect("clicked", lambda _button, pack=pack: self.confirm_remove(pack))
            row.add_suffix(remove)
            self.packs.add(row)
            self.rows.append(row)

    def confirm_remove(self, pack):
        dialog = Adw.AlertDialog(heading="Remove " + pack.name + "?",
                                 body="Close the game first. The pack will be moved to a backup folder.")
        dialog.add_response("cancel", "Cancel")
        dialog.add_response("remove", "Remove")
        dialog.set_close_response("cancel")
        dialog.set_response_appearance("remove", Adw.ResponseAppearance.DESTRUCTIVE)

        def answered(_dialog, response):
            if response == "remove":
                def remove():
                    saved = remove_pack(mods_folder(), pack.id)
                    self.notify("Pack moved to " + str(saved))
                self.perform(remove)
                self.perform(self.refresh)

        dialog.connect("response", answered)
        dialog.present(self)
