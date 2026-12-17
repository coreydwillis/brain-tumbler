from __future__ import annotations

import argparse
import sys
from pathlib import Path

from . import APP_ID, VERSION
from .core import CHARACTERS, GAMEMODES, LauncherConfig, launch_psychonauts, resolve_game_dir


def run_gui(initial_game_dir: str | None) -> int:
    import gi

    gi.require_version("Gtk", "4.0")
    gi.require_version("Adw", "1")
    from gi.repository import Adw, Gtk

    class PsyCoopWindow(Adw.ApplicationWindow):
        def __init__(self, app: Adw.Application, game_dir: Path):
            super().__init__(application=app, title=f"psycoopdx {VERSION}", default_width=460, default_height=560)
            self.game_dir = game_dir

            toolbar = Adw.ToolbarView()
            header = Adw.HeaderBar()
            toolbar.add_top_bar(header)

            page = Adw.PreferencesPage()

            # Lobby group
            lobby_group = Adw.PreferencesGroup(title="Multiplayer Lobby")

            self.mode_row = Adw.ComboRow(title="Mode")
            self.mode_row.set_model(Gtk.StringList.new(["Host Lobby", "Join Lobby", "Standby (Singleplayer)"]))
            self.mode_row.connect("notify::selected", self._on_mode_changed)
            lobby_group.add(self.mode_row)

            self.host_row = Adw.EntryRow(title="Host IP / Tailscale Address", text="127.0.0.1")
            self.host_row.set_sensitive(False)
            lobby_group.add(self.host_row)

            self.port_row = Adw.EntryRow(title="UDP Port", text="27777")
            lobby_group.add(self.port_row)

            self.name_row = Adw.EntryRow(title="Player Name", text="Raz")
            lobby_group.add(self.name_row)

            page.add(lobby_group)

            # Gameplay group
            game_group = Adw.PreferencesGroup(title="Character & Gamemode")

            self.char_row = Adw.ComboRow(title="Playable Character")
            self.char_row.set_model(Gtk.StringList.new([label for _, label in CHARACTERS]))
            game_group.add(self.char_row)

            self.gamemode_row = Adw.ComboRow(title="Gamemode (Host)")
            self.gamemode_row.set_model(Gtk.StringList.new([label for _, label in GAMEMODES]))
            game_group.add(self.gamemode_row)

            self.dir_row = Adw.EntryRow(title="Psychonauts Game Directory", text=str(self.game_dir))
            game_group.add(self.dir_row)

            page.add(game_group)

            # Launch button
            action_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
            action_box.set_margin_top(12)
            action_box.set_margin_bottom(16)
            action_box.set_margin_start(16)
            action_box.set_margin_end(16)

            self.status_label = Gtk.Label(label="")
            self.status_label.add_css_class("dim-label")
            action_box.append(self.status_label)

            launch_btn = Gtk.Button(label="Launch Psychonauts (psycoopdx)")
            launch_btn.add_css_class("suggested-action")
            launch_btn.add_css_class("pill")
            launch_btn.connect("clicked", self._on_launch)
            action_box.append(launch_btn)

            toolbar.set_content(page)
            toolbar.add_bottom_bar(action_box)
            self.set_content(toolbar)

        def _on_mode_changed(self, *_args):
            idx = self.mode_row.get_selected()
            self.host_row.set_sensitive(idx == 1)
            self.gamemode_row.set_sensitive(idx == 0)

        def _on_launch(self, *_args):
            mode_map = {0: "host", 1: "client", 2: "standby"}
            try:
                port = int(self.port_row.get_text().strip() or "27777")
            except ValueError:
                self.status_label.set_text("Invalid UDP port number.")
                return

            cfg = LauncherConfig(
                mode=mode_map.get(self.mode_row.get_selected(), "host"),
                host=self.host_row.get_text().strip() or "127.0.0.1",
                port=port,
                name=self.name_row.get_text().strip() or "Raz",
                character=CHARACTERS[self.char_row.get_selected()][0],
                gamemode=GAMEMODES[self.gamemode_row.get_selected()][0],
            )
            game_dir = resolve_game_dir(self.dir_row.get_text().strip())
            try:
                launch_psychonauts(game_dir, cfg)
                self.status_label.set_text(f"Launched Psychonauts ({cfg.mode}) from {game_dir}")
            except Exception as exc:
                self.status_label.set_text(f"Launch failed: {exc}")

    class PsyCoopApp(Adw.Application):
        def __init__(self, game_dir: Path):
            super().__init__(application_id=APP_ID)
            self.game_dir = game_dir

        def do_activate(self):
            win = self.props.active_window
            if not win:
                win = PsyCoopWindow(self, self.game_dir)
            win.present()

    app = PsyCoopApp(resolve_game_dir(initial_game_dir))
    return app.run([])


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="psycoopdx Lobby Launcher for Psychonauts")
    parser.add_argument("--game-dir", default=None, help="Path to Psychonauts installation directory")
    args = parser.parse_args(argv)
    return run_gui(args.game_dir)


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
