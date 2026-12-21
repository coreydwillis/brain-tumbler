"""The only windows PsyCoopDX shows on Linux: a message when the game can't start, and a folder
picker when Psychonauts isn't found. Everything else is in the game's own menu.

Without GTK (a server, or a missing package) the message goes to stderr and no folder is picked.
GTK 4.10 and newer get Gtk.AlertDialog and Gtk.FileDialog. Older GTK 4 (Ubuntu 22.04 has 4.6) gets
Gtk.MessageDialog and Gtk.FileChooserNative, which do the same with an older look.
"""
from __future__ import annotations

import sys
from pathlib import Path

APP_ID = "io.github.coreydwillis.PsyCoopDX"


def _gtk():
    try:
        import gi

        gi.require_version("Gtk", "4.0")
        from gi.repository import Gio, GLib, Gtk

        return Gio, GLib, Gtk
    except (ImportError, ValueError):
        return None


def _run(build) -> object:
    """Runs a one-window GTK app. `build(app, finish)` shows the window and calls finish(result)."""
    libs = _gtk()
    if libs is None:
        return None
    Gio, _GLib, Gtk = libs
    result: list[object] = [None]
    app = Gtk.Application(application_id=APP_ID + ".Starter", flags=Gio.ApplicationFlags.NON_UNIQUE)

    def finish(value: object) -> None:
        result[0] = value
        app.quit()

    def on_activate(application) -> None:
        application.hold()
        build(application, finish)

    app.connect("activate", on_activate)
    app.run([])
    return result[0]


def _new_dialogs(Gtk) -> bool:
    return hasattr(Gtk, "AlertDialog") and hasattr(Gtk, "FileDialog")


def show_error(text: str) -> None:
    print(f"PsyCoopDX: {text}", file=sys.stderr)

    def build(app, finish) -> None:
        _Gio, _GLib, Gtk = _gtk()
        if not _new_dialogs(Gtk):
            old = Gtk.MessageDialog(message_type=Gtk.MessageType.ERROR, buttons=Gtk.ButtonsType.CLOSE,
                                    text="Couldn't start Psychonauts", secondary_text=text)
            old.set_application(app)
            old.connect("response", lambda d, r: (d.destroy(), finish(None)))
            old.present()
            return
        dialog = Gtk.AlertDialog(message="Couldn't start Psychonauts", detail=text, buttons=["Close"])
        dialog.choose(None, None, lambda d, r: finish(None))

    _run(build)


def choose_game_folder() -> Path | None:
    """Asks the player to pick the Psychonauts folder. None if they don't."""
    print("PsyCoopDX: Psychonauts wasn't found. Choose its folder.", file=sys.stderr)

    def build(app, finish) -> None:
        _Gio, GLib, Gtk = _gtk()
        if not _new_dialogs(Gtk):
            chooser = Gtk.FileChooserNative(title="PsyCoopDX couldn't find Psychonauts. Choose its folder",
                                            action=Gtk.FileChooserAction.SELECT_FOLDER, accept_label="Choose Folder")

            def chosen(dialog, response) -> None:
                folder = dialog.get_file() if response == Gtk.ResponseType.ACCEPT else None
                finish(Path(folder.get_path()) if folder and folder.get_path() else None)

            chooser.connect("response", chosen)
            app.chooser = chooser  # keep it alive until it answers
            chooser.show()
            return
        ask = Gtk.AlertDialog(
            message="Where is Psychonauts?",
            detail="PsyCoopDX couldn't find Psychonauts. Choose the folder that has the game in it.",
            buttons=["Cancel", "Choose Folder"],
            cancel_button=0,
            default_button=1,
        )

        def picked(dialog, res) -> None:
            try:
                folder = dialog.select_folder_finish(res)
                finish(Path(folder.get_path()) if folder and folder.get_path() else None)
            except GLib.Error:
                finish(None)

        def answered(dialog, res) -> None:
            try:
                if dialog.choose_finish(res) != 1:
                    finish(None)
                    return
            except GLib.Error:
                finish(None)
                return
            Gtk.FileDialog(title="Choose your Psychonauts folder").select_folder(None, None, picked)

        ask.choose(None, None, answered)

    value = _run(build)
    return value if isinstance(value, Path) else None
