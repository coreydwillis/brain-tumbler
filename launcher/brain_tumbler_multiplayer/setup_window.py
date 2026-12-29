"""The setup window on Linux: which copy of Psychonauts should multiplayer use?

It opens when the game isn't found, when there are several copies and none was chosen yet, and with
--choose-game. The Windows and macOS windows (platforms/windows/launcher/GameSetupForm.cs and
platforms/macos/Sources/BrainTumblerMultiplayer/GameSetup.swift) have the same layout and words.

Works with GTK 4.6 and libadwaita 1.1 (Ubuntu 22.04) and newer. """
from __future__ import annotations

import os
import sys
from pathlib import Path

from .core import GameCopy, find_game_copies, game_copy, game_copy_near

APP_ID = "io.github.coreydwillis.brain-tumbler.Multiplayer"
STEAM_STORE = "https://store.steampowered.com/app/3830/Psychonauts/"
GOG_STORE = "https://www.gog.com/en/game/psychonauts"

NOT_FOUND = ("Psychonauts wasn't found. If it's installed, choose its folder. If not, install it "
             "and come back here.")
SEVERAL = "Choose the copy to use for multiplayer. You're only asked once."
WINDOWS_ONLY = ("Only the Windows version was found, and Brain Tumbler for Linux needs the Linux one. In Steam, open "
                "Psychonauts > Properties > Compatibility and turn off the forced compatibility tool.")

PICKED_WINDOWS = "That's the Windows version, which Brain Tumbler for Linux can't use. You can still play the chosen copy."


def shown_path(path: Path) -> str:
    """The path as the player knows it. A folder picked from inside the Flatpak can have a stand-in
    path under /run/user, which carries the real one as an attribute."""
    text = str(path)
    if "/doc/" in text:
        try:
            text = os.getxattr(path, "user.document-portal.host-path").rstrip(b"\0").decode("utf-8")
        except (OSError, UnicodeDecodeError):
            pass
    home = str(Path.home())
    return "~" + text[len(home):] if text.startswith(home + "/") else text


def wrong_folder(folder: Path) -> str:
    return f"Psychonauts isn't in {shown_path(folder)}. Choose the folder that has the game in it."


def status_text(copies: list[GameCopy]) -> tuple[str, str]:
    """What the window says about the copies it lists, and how: info or warning."""
    playable = sum(copy.playable for copy in copies)
    if playable > 1:
        return SEVERAL, "info"
    if playable:
        return "Psychonauts is ready to play.", "success"
    return (WINDOWS_ONLY if copies else NOT_FOUND), "warning"


def merge_copies(found: list[GameCopy], picked: GameCopy | None) -> list[GameCopy]:
    """The copies to list, with the one the player picked by hand first."""
    if picked is None:
        return found
    return [picked] + [copy for copy in found if copy.path.resolve() != picked.path.resolve()]


def choose_game(current: Path | None = None) -> Path | None:
    """Shows the window with `current` chosen, if there is one. Returns the folder to play from, or
    None when the player closed it."""
    try:
        import gi

        gi.require_version("Gtk", "4.0")
        gi.require_version("Adw", "1")
        from gi.repository import Adw, Gdk, Gio, GLib, Gtk, Pango
    except (ImportError, ValueError):
        print("Brain Tumbler: Psychonauts wasn't found. Start again with --game-dir and its folder.", file=sys.stderr)
        return None

    result: list[Path] = []
    now = game_copy(current) if current else None
    picked: list[GameCopy] = [now] if now else []
    selected: list[Path] = [now.path] if now else []
    listed: list[list[GameCopy]] = [[]]
    app = Adw.Application(application_id=APP_ID + ".Setup", flags=Gio.ApplicationFlags.NON_UNIQUE)

    def label(text: str, *classes: str) -> Gtk.Label:
        out = Gtk.Label(label=text, xalign=0, wrap=True)
        for name in classes:
            out.add_css_class(name)
        return out

    def on_activate(application) -> None:
        css = Gtk.CssProvider()
        css.load_from_path(str(Path(__file__).with_name("style.css")))
        Gtk.StyleContext.add_provider_for_display(
            Gdk.Display.get_default(), css, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION)

        window = Adw.ApplicationWindow(application=application, title="Brain Tumbler", default_width=640, resizable=False)
        window.set_icon_name(APP_ID)
        page = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
        header = Adw.HeaderBar()
        header.add_css_class("flat")
        page.append(header)
        body = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=18,
                       margin_start=24, margin_end=24, margin_bottom=24)
        page.append(body)

        banner = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=2)
        banner.add_css_class("psy-setup-banner")
        banner.append(label("PSYCHONAUTS MULTIPLAYER", "caption"))
        banner.append(label("Choose Your Game", "title-1"))
        banner.append(label("Brain Tumbler plays from your own copy of Psychonauts."))
        body.append(banner)

        status = Gtk.Box(spacing=12)
        status.add_css_class("psy-setup-status")
        status_icon = Gtk.Image()
        status_label = label("")
        status_label.set_hexpand(True)
        status_label.set_wrap_mode(Pango.WrapMode.WORD_CHAR)
        status.append(status_icon)
        status.append(status_label)
        body.append(status)

        list_box = Gtk.ListBox(selection_mode=Gtk.SelectionMode.NONE)
        list_box.add_css_class("boxed-list")
        body.append(list_box)

        stores = Gtk.ListBox(selection_mode=Gtk.SelectionMode.NONE)
        stores.add_css_class("boxed-list")
        store_row = Adw.ActionRow(title="Don't have it yet?", subtitle="This window finds it once it's installed")
        for name, url in (("Steam", STEAM_STORE), ("GOG", GOG_STORE)):
            button = Gtk.Button(label=name, valign=Gtk.Align.CENTER, tooltip_text=url)
            button.connect("clicked", lambda _b, link=url: Gio.AppInfo.launch_default_for_uri(link, None))
            store_row.add_suffix(button)
        stores.append(store_row)
        body.append(stores)

        buttons = Gtk.Box(spacing=12, halign=Gtk.Align.END)
        quit_button = Gtk.Button(label="Quit")
        quit_button.connect("clicked", lambda _b: window.close())
        play = Gtk.Button(label="Play")
        play.add_css_class("suggested-action")
        for button in (quit_button, play):
            button.set_size_request(120, -1)
            buttons.append(button)
        body.append(buttons)

        def say(text: str, kind: str) -> None:
            icons = {"info": "dialog-information-symbolic", "success": "object-select-symbolic",
                     "warning": "dialog-warning-symbolic", "error": "dialog-error-symbolic"}
            for name in icons:
                status.remove_css_class(name)
            status.add_css_class(kind)
            status_icon.set_from_icon_name(icons[kind])
            status_label.set_label(text)

        def on_choice(button, path: Path) -> None:
            if button.get_active():
                selected[:] = [path]
                play.set_sensitive(True)

        def copy_row(copy: GameCopy, group) -> tuple:
            subtitle = shown_path(copy.path) + ("" if copy.playable else "\nWindows version, can't be used here")
            # Rows read markup, so a '&' in a folder's name has to be escaped
            title = (f"Psychonauts · {copy.store}" if copy.store.startswith("PC CD") else
                     f"Psychonauts on {copy.store}" if copy.store else "Psychonauts")
            row = Adw.ActionRow(title=title,
                                subtitle=GLib.markup_escape_text(subtitle))
            row.set_sensitive(copy.playable)
            if not copy.playable:
                return row, group
            radio = Gtk.CheckButton(valign=Gtk.Align.CENTER, group=group)
            radio.connect("toggled", on_choice, copy.path)
            row.add_prefix(radio)
            row.set_activatable_widget(radio)
            radio.set_active(copy.path in selected)
            return row, group or radio

        def refresh(force: bool = False) -> None:
            """Looks for the game again. Keeps the player's choice while that copy is still there."""
            copies = merge_copies(find_game_copies(), game_copy(picked[0].path) if picked else None)
            if copies == listed[0] and not force:
                return
            listed[0] = copies
            playable = [copy.path for copy in copies if copy.playable]
            if not selected or selected[0] not in playable:
                selected[:] = playable[:1]
            while (child := list_box.get_first_child()) is not None:
                list_box.remove(child)
            group = None
            for copy in copies:
                row, group = copy_row(copy, group)
                list_box.append(row)
            other = Adw.ActionRow(title="Somewhere else" if copies else "Already installed?",
                                  subtitle="Choose the folder that has Psychonauts in it")
            choose = Gtk.Button(label="Choose Folder…", valign=Gtk.Align.CENTER)
            choose.connect("clicked", lambda _b: browse())
            other.add_suffix(choose)
            other.set_activatable_widget(choose)
            list_box.append(other)
            stores.set_visible(not copies)
            play.set_sensitive(bool(playable))
            say(*status_text(copies))
            (play if playable else choose).grab_focus()

        def on_folder(folder) -> None:
            path = Path(folder.get_path()) if folder and folder.get_path() else None
            if path is None:
                return
            copy = game_copy_near(path)
            if copy is None:
                say(wrong_folder(path), "error")
                return
            picked[:] = [copy]
            if copy.playable:
                selected[:] = [copy.path]
            refresh(force=True)
            if not copy.playable and selected:
                say(PICKED_WINDOWS, "warning")  # with another copy still ready to play

        def browse() -> None:
            if hasattr(Gtk, "FileDialog"):
                def done(dialog, res) -> None:
                    try:
                        on_folder(dialog.select_folder_finish(res))
                    except GLib.Error:
                        pass  # closed without choosing

                Gtk.FileDialog(title="Choose your Psychonauts folder").select_folder(window, None, done)
                return
            chooser = Gtk.FileChooserNative(title="Choose your Psychonauts folder", transient_for=window, modal=True,
                                            action=Gtk.FileChooserAction.SELECT_FOLDER, accept_label="Choose")
            chooser.connect("response", lambda d, r: on_folder(d.get_file() if r == Gtk.ResponseType.ACCEPT else None))
            window.chooser = chooser  # keep it alive until it answers
            chooser.show()

        def on_play(_button) -> None:
            if selected:
                result[:] = selected
                window.close()

        play.connect("clicked", on_play)
        window.set_default_widget(play)
        keys = Gtk.EventControllerKey()
        keys.connect("key-pressed", lambda _c, key, *_: key == Gdk.KEY_Escape and (window.close() or True))
        window.add_controller(keys)
        # Coming back from Steam, GOG or a file manager is when a new install shows up
        window.connect("notify::is-active", lambda w, _p: w.is_active() and refresh())
        window.set_content(page)
        refresh(force=True)
        window.present()

    app.connect("activate", on_activate)
    app.run([])
    return result[0] if result else None
