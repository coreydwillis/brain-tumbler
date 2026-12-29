"""The Hosting tab: set up a multiplayer room, start it, and import or export the setup."""
from __future__ import annotations

from collections.abc import Callable
from pathlib import Path
from typing import Any

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("Adw", "1")
from gi.repository import Adw, Gio, GLib, Gtk  # noqa: E402

from ..core import hosting  # noqa: E402
from .rows import make_combo_row  # noqa: E402


class _Choice:
    """A list row whose values aren't its labels. A value that isn't in the list is added to it."""

    def __init__(self, title: str, subtitle: str, choices: list[tuple[Any, str]], picked: Callable[[Any], None]) -> None:
        self.values = [value for value, _ in choices]
        self.row = make_combo_row(title, [label for _, label in choices], subtitle)
        self.row.connect("notify::selected", lambda *_: picked(self.values[self.row.get_selected()]))

    def show(self, value: Any) -> None:
        if value not in self.values:
            self.values.append(value)
            self.row.get_model().append(f"{value:g}" if isinstance(value, float) else str(value))
        self.row.set_selected(self.values.index(value))


class HostingPage(Adw.PreferencesPage):
    def __init__(self, *, start: Callable[[], None], changed: Callable[[], None], notify: Callable[[str], None]) -> None:
        super().__init__()
        self.setup = hosting.load()
        self.password = ""
        self._changed = changed
        self._notify = notify
        self._showing = False
        self._setters: dict[str, Callable[[Any], None]] = {}
        self._rule_rows: dict[str, Gtk.Widget] = {}

        top = Adw.PreferencesGroup(
            title="Host a Game", description="The Host menu in the game has the same settings. Either one works."
        )
        self._add_buttons(top, "Start Hosting", "Starts Psychonauts and opens your room.", ("Start Hosting", start))
        self._add_buttons(top, "Setup File", "Save this setup as a JSON file, or use one you have.",
                          ("Import…", self._import), ("Export…", self._export))
        self._add_buttons(top, "Reset Hosting", "Puts every setting on this page back to normal.", ("Reset", self._reset))
        self.add(top)

        game = Adw.PreferencesGroup(title="Game")
        self.mode = _Choice("Game Mode", "", [(m["id"], m["name"]) for m in hosting.OPTIONS["modes"]], self._pick_mode)
        self.world = _Choice("Start In", "Where everyone starts.", [(w["id"], w["name"]) for w in hosting.OPTIONS["worlds"]],
                             lambda value: self._set("start_level", value))
        self.story = self._switch("Story Cutscenes", "Off skips them, so the group can keep playing.", "story_cutscenes")
        for row in (self.mode.row, self.world.row, self.story):
            game.add(row)
        self.add(game)

        room = Adw.PreferencesGroup(
            title="Room", description="Set a password to limit who can join. It isn't saved, so type it each time."
        )
        self.who = _Choice("Who Can Join", "", list(hosting.WHO_CAN_JOIN), lambda value: self._set("who_can_join", value))
        self.password_row = Adw.PasswordEntryRow(title="Password")
        self.password_row.connect("changed", self._type_password)
        self.invites = self._switch("Invites Include Password", "Invited friends skip typing it. Anyone who gets the invite can join.",
                                    "invites_include_password")
        self.name_row = self._entry("Room Name", "room_name")
        self.code_row = self._entry("Room Code (empty makes a new one each time)", "room_code")
        self.port_row = Adw.SpinRow.new_with_range(1024, 65535, 1)
        self.port_row.set_title("Game Port")
        self.port_row.connect("notify::value", lambda row, *_: self._set("port", int(row.get_value())))
        self._setters["port"] = self.port_row.set_value
        for row in (self.who.row, self.password_row, self.invites, self.name_row, self.code_row, self.port_row):
            room.add(row)
        self.add(room)

        self._groups: dict[str, Adw.PreferencesGroup] = {}
        for rule in hosting.OPTIONS["rules"]:
            if rule["group"] not in self._groups:
                self._groups[rule["group"]] = Adw.PreferencesGroup(title=GLib.markup_escape_text(rule["group"]))
                self.add(self._groups[rule["group"]])
            self._groups[rule["group"]].add(self._rule_row(rule))
        self._show_all()

    def show(self, setup: dict[str, Any]) -> None:
        """Shows a setup, such as one the game saved."""
        if setup != self.setup:
            self.setup = setup
            self._show_all()

    # --- rows

    @staticmethod
    def _add_buttons(group: Adw.PreferencesGroup, title: str, subtitle: str, *buttons: tuple[str, Callable[[], None]]) -> None:
        row = Adw.ActionRow(title=title, subtitle=subtitle)
        for label, run in buttons:
            button = Gtk.Button(label=label, valign=Gtk.Align.CENTER)
            if label == "Start Hosting":
                button.add_css_class("suggested-action")
            button.connect("clicked", lambda _button, fn=run: fn())
            row.add_suffix(button)
        group.add(row)

    def _switch(self, title: str, subtitle: str, key: str) -> Adw.SwitchRow:
        row = Adw.SwitchRow(title=title, subtitle=subtitle)
        row.connect("notify::active", lambda *_: self._set(key, row.get_active()))
        self._setters[key] = row.set_active
        return row

    def _entry(self, title: str, key: str) -> Adw.EntryRow:
        row = Adw.EntryRow(title=title)

        def typed(*_args) -> None:
            self._mark(row, hosting.valid_field(key, row.get_text()))
            if hosting.valid_field(key, row.get_text()):
                self._set(key, row.get_text())

        row.connect("changed", typed)
        self._setters[key] = row.set_text
        return row

    def _rule_row(self, rule: dict[str, Any]) -> Gtk.Widget:
        key = rule["key"]
        title, subtitle = GLib.markup_escape_text(rule["label"]), GLib.markup_escape_text(rule["help"])
        if rule["type"] == "switch":
            row = Adw.SwitchRow(title=title, subtitle=subtitle)
            row.connect("notify::active", lambda *_: self._set_rule(key, row.get_active()))
            self._setters["rules." + key] = row.set_active
        else:
            choice = _Choice(title, subtitle, [(value, label) for value, label in rule["choices"]],
                             lambda value: self._set_rule(key, value))
            row = choice.row
            self._setters["rules." + key] = choice.show
        self._rule_rows[key] = row
        return row

    @staticmethod
    def _mark(row: Gtk.Widget, ok: bool) -> None:
        if ok:
            row.remove_css_class("error")
        else:
            row.add_css_class("error")

    # --- changes

    def _pick_mode(self, mode: str) -> None:
        if not self._showing:
            hosting.set_mode(self.setup, mode)
            self._show_all()
            self._changed()

    def _set(self, key: str, value: Any) -> None:
        if not self._showing:
            self.setup[key] = value
            self._show_what_applies()
            self._changed()

    def _set_rule(self, key: str, value: Any) -> None:
        if not self._showing:
            hosting.set_rule_value(self.setup, key, value)
            self._show_what_applies()
            self._changed()

    def _type_password(self, *_args) -> None:
        text = self.password_row.get_text()
        ok = hosting.valid_field("password", text)
        self._mark(self.password_row, ok)
        if ok:
            self.password = text
        self._show_what_applies()

    def _show_all(self) -> None:
        self._showing = True
        self.mode.show(self.setup["game_mode"])
        self.world.show(self.setup["start_level"])
        self.who.show(self.setup["who_can_join"])
        for key, setter in self._setters.items():
            setter(self.setup["rules"][key[6:]] if key.startswith("rules.") else self.setup[key])
        self._showing = False
        self._show_what_applies()

    def _show_what_applies(self) -> None:
        mode = self.setup["game_mode"]
        info = next((m for m in hosting.OPTIONS["modes"] if m["id"] == mode), {"name": mode, "help": "From a Lua mod."})
        online = self.setup["who_can_join"] != "network"
        self.mode.row.set_subtitle(GLib.markup_escape_text(info["help"]))
        self.world.row.set_visible(hosting.picks_world(self.setup))
        self.story.set_visible(mode == "coop")
        self.who.row.set_subtitle({
            "anyone": "Your room is in the public list.",
            "friends": "Online, but not in the public list. Friends join with your invite or room code.",
            "network": "People on the same network find it in Join a Game, Local.",
        }[self.setup["who_can_join"]])
        self.invites.set_visible(online and bool(self.password))
        self.code_row.set_visible(online)
        for key, row in self._rule_rows.items():
            row.set_visible(hosting.applies(hosting.RULES[key], mode))
        for name, group in self._groups.items():
            group.set_visible(any(r["group"] == name and hosting.applies(r, mode) for r in hosting.OPTIONS["rules"]))
        self._groups["This Mode"].set_title(GLib.markup_escape_text(info["name"]))

    # --- files

    def _reset(self) -> None:
        dialog = Adw.AlertDialog(heading="Reset Hosting?", body="This puts every setting on this page back to normal.")
        dialog.add_response("cancel", "Cancel")
        dialog.add_response("reset", "Reset")
        dialog.set_response_appearance("reset", Adw.ResponseAppearance.DESTRUCTIVE)
        dialog.set_close_response("cancel")

        def answered(_dialog, response: str) -> None:
            if response == "reset":
                self.password_row.set_text("")
                self.show(hosting.defaults())
                self._changed()

        dialog.connect("response", answered)
        dialog.present(self)

    @staticmethod
    def _file_dialog(title: str) -> Gtk.FileDialog:
        json_files = Gtk.FileFilter(name="Hosting setups (JSON)")
        json_files.add_pattern("*.json")
        filters = Gio.ListStore.new(Gtk.FileFilter)
        filters.append(json_files)
        return Gtk.FileDialog(title=title, filters=filters, initial_name="hosting-setup.json")

    def _import(self) -> None:
        def opened(dialog, result) -> None:
            try:
                file = dialog.open_finish(result)
            except GLib.Error:
                return  # closed without choosing
            if file.get_path():
                self.import_file(Path(file.get_path()))

        self._file_dialog("Import Hosting Setup").open(self.get_root(), None, opened)

    def import_file(self, path: Path) -> None:
        try:
            setup, skipped = hosting.read(path, self.setup)
        except hosting.HostingError as exc:
            self._tell("The Setup Wasn't Imported", str(exc))
            return
        if "password" in setup:
            self.password_row.set_text(setup.pop("password"))
        self.show(setup)
        self._changed()
        if skipped:
            self._tell("Setup Imported", "These settings were left out, because they don't exist or can't have that value: "
                       + ", ".join(skipped[:12]) + (" and more." if len(skipped) > 12 else "."))
        else:
            self._notify("Setup imported.")

    def _tell(self, heading: str, body: str) -> None:
        dialog = Adw.AlertDialog(heading=heading, body=body)
        dialog.add_response("ok", "OK")
        dialog.present(self)

    def _export(self) -> None:
        """Leaves out what lets people in, unless asked."""
        private = [name for name, value in (("password", self.password), ("room code", self.setup["room_code"])) if value]
        if not private:
            self._save_as(False)
            return
        what = " and ".join(private)
        dialog = Adw.AlertDialog(heading=f"Include the {what.title()}?",
                                 body=f"Anyone who gets the file can read the {what}. Leave this out if you're sharing it.")
        dialog.add_response("cancel", "Cancel")
        dialog.add_response("include", "Include")
        dialog.add_response("leave", "Leave Out")
        dialog.set_response_appearance("leave", Adw.ResponseAppearance.SUGGESTED)
        dialog.set_default_response("leave")
        dialog.set_close_response("cancel")
        dialog.connect("response", lambda _d, answer: self._save_as(answer == "include") if answer != "cancel" else None)
        dialog.present(self)

    def _save_as(self, private: bool) -> None:
        text = hosting.export_text(self.setup, self.password if private else "", with_room_code=private)

        def chosen(dialog, result) -> None:
            try:
                file = dialog.save_finish(result)
            except GLib.Error:
                return  # closed without choosing
            try:
                Path(file.get_path()).write_text(text, encoding="utf-8")
                self._notify("Setup exported.")
            except (OSError, TypeError) as exc:
                self._tell("The Setup Wasn't Exported", str(exc))

        self._file_dialog("Export Hosting Setup").save(self.get_root(), None, chosen)
