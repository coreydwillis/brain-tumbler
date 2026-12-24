"""The message multiplayer shows on Linux when the game can't start. setup_window.py is the only other
window. Everything else is in the game's own menu.

Without GTK (a server, or a missing package) the message goes to stderr. GTK 4.10 and newer get
Gtk.AlertDialog. Older GTK 4 (Ubuntu 22.04 has 4.6) gets Gtk.MessageDialog, which has an older look.
"""
from __future__ import annotations

import sys

APP_ID = "io.github.coreydwillis.brain-tumbler.Multiplayer"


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


def show_error(text: str) -> None:
    print(f"Brain Tumbler: {text}", file=sys.stderr)

    def build(app, finish) -> None:
        _Gio, _GLib, Gtk = _gtk()
        if not hasattr(Gtk, "AlertDialog"):
            old = Gtk.MessageDialog(message_type=Gtk.MessageType.ERROR, buttons=Gtk.ButtonsType.CLOSE,
                                    text="Couldn't start Psychonauts", secondary_text=text)
            old.set_application(app)
            old.connect("response", lambda d, r: (d.destroy(), finish(None)))
            old.present()
            return
        dialog = Gtk.AlertDialog(message="Couldn't start Psychonauts", detail=text, buttons=["Close"])
        dialog.choose(None, None, lambda d, r: finish(None))

    _run(build)
