from __future__ import annotations

import argparse
import sys
import threading
import webbrowser
from pathlib import Path

from . import APP_ID, TAG_VERSION, VERSION
from .core import CHARACTERS, GAMEMODES, START_LEVELS, LauncherConfig, is_flatpak, launch_psychonauts, resolve_game_dir
from .network_helpers import (
    LanLobby,
    LanLobbyScanner,
    decode_room_code,
    detect_lan_ip,
    encode_room_code,
)
from .updater import ReleaseUpdate, check_for_update, download_and_install_flatpak_update


def run_gui(initial_game_dir: str | None) -> int:
    import gi

    gi.require_version("Gtk", "4.0")
    gi.require_version("Adw", "1")
    from gi.repository import Adw, Gdk, GLib, Gtk

    class PsyCoopWindow(Adw.ApplicationWindow):
        def __init__(self, app: Adw.Application, game_dir: Path):
            super().__init__(
                application=app,
                title=f"psycoopdx {VERSION}",
                default_width=540,
                default_height=640,
            )
            self.game_dir = game_dir
            self.lan_ip = detect_lan_ip()
            self.scanner = LanLobbyScanner()
            self.scanner.start()
            self._lan_rows: list[Gtk.Widget] = []

            self.connect("close-request", self._on_close)

            toolbar = Adw.ToolbarView()
            header = Adw.HeaderBar()
            stack = Adw.ViewStack()
            switcher = Adw.ViewSwitcher(stack=stack, policy=Adw.ViewSwitcherPolicy.WIDE)
            header.set_title_widget(switcher)

            self.update_btn = Gtk.Button(
                icon_name="software-update-available-symbolic",
                tooltip_text=f"Check for Updates ({TAG_VERSION})",
            )
            self.update_btn.connect("clicked", self._on_check_updates_clicked)
            header.pack_end(self.update_btn)

            logs_btn = Gtk.Button(
                icon_name="folder-open-symbolic",
                tooltip_text="Open Logs (~/.local/share/psycoopdx)",
            )
            logs_btn.connect("clicked", self._on_open_logs_clicked)
            header.pack_end(logs_btn)
            toolbar.add_top_bar(header)

            self._pending_update: ReleaseUpdate | None = None
            self.update_banner = Adw.Banner(title="Update available", button_label="Update Now", revealed=False)
            self.update_banner.connect("button-clicked", self._on_install_update_clicked)
            toolbar.add_top_bar(self.update_banner)

            # ---- TAB 1: HOST GAME ----
            host_page = Adw.PreferencesPage()
            invite_group = Adw.PreferencesGroup(
                title="Shareable Invite Code",
                description="Send this code to friends so they can join without typing an IP or port.",
            )

            self.invite_row = Adw.ActionRow(title="Invite Code", subtitle="Calculating…")
            copy_btn = Gtk.Button(label="Copy Code", valign=Gtk.Align.CENTER)
            copy_btn.connect("clicked", self._on_copy_invite)
            self.invite_row.add_suffix(copy_btn)
            invite_group.add(self.invite_row)
            host_page.add(invite_group)

            host_cfg_group = Adw.PreferencesGroup(title="Host Settings")
            self.host_name_row = Adw.EntryRow(title="Your Player Name", text="Raz")
            host_cfg_group.add(self.host_name_row)

            self.host_port_row = Adw.EntryRow(title="UDP Port", text="27777")
            self.host_port_row.connect("changed", self._refresh_invite_code)
            host_cfg_group.add(self.host_port_row)

            self.host_char_row = Adw.ComboRow(title="Playable Character")
            self.host_char_row.set_model(Gtk.StringList.new([label for _, label in CHARACTERS]))
            host_cfg_group.add(self.host_char_row)

            self.host_mode_row = Adw.ComboRow(title="Gamemode")
            self.host_mode_row.set_model(Gtk.StringList.new([label for _, label in GAMEMODES]))
            host_cfg_group.add(self.host_mode_row)

            self.skip_intro_row = Adw.SwitchRow(
                title="Start Directly in World",
                subtitle="Skip opening logos and title/save-slot menus (like sm64coopdx)",
                active=True,
            )
            host_cfg_group.add(self.skip_intro_row)

            self.keep_cutscenes_row = Adw.SwitchRow(
                title="Story Co-op (Keep Cutscenes)",
                subtitle="Leave off for instant open-world co-op; turn on to watch all story cutscenes",
                active=False,
            )
            host_cfg_group.add(self.keep_cutscenes_row)

            self.start_level_row = Adw.ComboRow(title="Starting World")
            self.start_level_row.set_model(Gtk.StringList.new([label for _, label in START_LEVELS]))
            host_cfg_group.add(self.start_level_row)

            self.dir_row = Adw.EntryRow(title="Psychonauts Game Directory", text=str(self.game_dir))
            host_cfg_group.add(self.dir_row)
            host_page.add(host_cfg_group)

            host_launch_group = Adw.PreferencesGroup()
            host_btn = Gtk.Button(label="Host & Launch Psychonauts")
            host_btn.add_css_class("suggested-action")
            host_btn.add_css_class("pill")
            host_btn.connect("clicked", self._on_host_launch)
            host_launch_group.add(host_btn)
            host_page.add(host_launch_group)

            stack.add_titled_with_icon(host_page, "host", "Host Game", "network-server-symbolic")

            # ---- TAB 2: JOIN GAME ----
            join_page = Adw.PreferencesPage()

            self.lan_group = Adw.PreferencesGroup(
                title="Live LAN Lobbies",
                description="Lobbies hosted on your Wi-Fi / LAN appear here automatically.",
            )
            self.lan_empty_row = Adw.ActionRow(
                title="Scanning for LAN lobbies…",
                subtitle="Ask the host to click 'Host & Launch Psychonauts', or paste an Invite Code below.",
            )
            self.lan_group.add(self.lan_empty_row)
            join_page.add(self.lan_group)

            direct_group = Adw.PreferencesGroup(title="Join by Invite Code or IP")
            self.join_code_row = Adw.EntryRow(title="Invite Code (PSY-...) or IP:Port", text="")
            direct_group.add(self.join_code_row)

            self.join_name_row = Adw.EntryRow(title="Your Player Name", text="Lili")
            direct_group.add(self.join_name_row)

            self.join_char_row = Adw.ComboRow(title="Playable Character")
            self.join_char_row.set_model(Gtk.StringList.new([label for _, label in CHARACTERS]))
            self.join_char_row.set_selected(1)
            direct_group.add(self.join_char_row)
            join_page.add(direct_group)

            join_launch_group = Adw.PreferencesGroup()
            join_btn = Gtk.Button(label="Join & Launch Psychonauts")
            join_btn.add_css_class("suggested-action")
            join_btn.add_css_class("pill")
            join_btn.connect("clicked", self._on_join_launch)
            join_launch_group.add(join_btn)
            join_page.add(join_launch_group)

            stack.add_titled_with_icon(join_page, "join", "Join Game", "network-workgroup-symbolic")

            # ---- TAB 3: HOW TO PLAY ----
            help_page = Adw.PreferencesPage()
            help_group = Adw.PreferencesGroup(title="Quick Start Guide")

            for title, sub in [
                (
                    "1. Same Wi-Fi / LAN (Easiest)",
                    "Host clicks 'Host & Launch Psychonauts'. Friends open 'Join Game' and click the lobby that appears automatically.",
                ),
                (
                    "2. Online With Friends (No Port Forwarding)",
                    "Install Tailscale on both PCs (Linux, macOS, or Windows). Host copies their Invite Code (or Tailscale IP) and sends it to friends to paste in 'Join Game'.",
                ),
                (
                    "3. Crossplay: Linux ↔ macOS ↔ Windows",
                    "Windows & macOS (Whisky / CrossOver / Wine) players drop dinput8.dll + psycoopdx.ini next to Psychonauts.exe and connect to the exact same lobby!",
                ),
                (
                    "4. In-Game Chat Commands",
                    "/char <raz|lili|dogen|sasha|milla|ford|oleander|boyd> • /hidestart [CASA|MMI1|BVES] • /mode <coop|hide_and_seek|tag> • /warp <LEVEL>",
                ),
            ]:
                row = Adw.ActionRow(title=title, subtitle=sub)
                help_group.add(row)
            help_page.add(help_group)

            stack.add_titled_with_icon(help_page, "help", "How to Play", "help-about-symbolic")

            # Status footer
            self.status_label = Gtk.Label(label="")
            self.status_label.add_css_class("dim-label")
            self.status_label.set_margin_top(6)
            self.status_label.set_margin_bottom(10)

            toolbar.set_content(stack)
            toolbar.add_bottom_bar(self.status_label)
            self.set_content(toolbar)

            self._refresh_invite_code()
            GLib.timeout_add(1000, self._poll_lan_lobbies)
            self._check_updates_async(silent=True)

        def _on_open_logs_clicked(self, _btn) -> None:
            from pathlib import Path
            log_dir = Path.home() / ".local" / "share" / "psycoopdx"
            log_dir.mkdir(parents=True, exist_ok=True)
            Gtk.show_uri(self, log_dir.as_uri(), Gdk.CURRENT_TIME)

        def _check_updates_async(self, silent: bool = False):
            if not silent:
                self.status_label.set_text("Checking GitHub Releases for updates…")

            def worker():
                try:
                    upd = check_for_update(current_tag=TAG_VERSION, include_prereleases=True)
                    GLib.idle_add(self._on_update_checked, upd, None, silent)
                except Exception as exc:
                    GLib.idle_add(self._on_update_checked, None, str(exc), silent)

            threading.Thread(target=worker, daemon=True).start()

        def _on_update_checked(self, upd: ReleaseUpdate | None, err: str | None, silent: bool):
            if err:
                if not silent:
                    self.status_label.set_text(f"Update check failed: {err}")
                return False
            if upd is None:
                if not silent:
                    self.status_label.set_text(f"psycoopdx is up to date ({TAG_VERSION}).")
                return False

            self._pending_update = upd
            self.update_banner.set_title(f"Update available: {upd.tag}")
            self.update_banner.set_button_label("Install Update" if is_flatpak() and upd.asset_url else "Open Release")
            self.update_banner.set_revealed(True)
            if not silent:
                self.status_label.set_text(f"New version {upd.tag} available!")
            return False

        def _on_check_updates_clicked(self, *_args):
            self._check_updates_async(silent=False)

        def _on_install_update_clicked(self, *_args):
            upd = self._pending_update
            if not upd:
                return
            if not is_flatpak() or not upd.asset_url:
                webbrowser.open(upd.html_url)
                return

            self.update_banner.set_revealed(False)
            self.status_label.set_text(f"Downloading {upd.tag}…")

            def worker():
                try:
                    tag = download_and_install_flatpak_update(
                        upd,
                        on_progress=lambda msg: GLib.idle_add(self.status_label.set_text, msg),
                    )
                    GLib.idle_add(self.status_label.set_text, f"Updated to {tag}! Restart psycoopdx to use the new version.")
                except Exception as exc:
                    GLib.idle_add(self.status_label.set_text, f"Update failed: {exc}")

            threading.Thread(target=worker, daemon=True).start()

        def _on_close(self, *_args):
            self.scanner.stop()
            return False

        def _current_host_port(self) -> int:
            try:
                p = int(self.host_port_row.get_text().strip() or "27777")
                return p if 1 <= p <= 65535 else 27777
            except ValueError:
                return 27777

        def _refresh_invite_code(self, *_args):
            port = self._current_host_port()
            code = encode_room_code(self.lan_ip, port) or f"{self.lan_ip}:{port}"
            self.invite_row.set_title(code)
            self.invite_row.set_subtitle(f"LAN Address: {self.lan_ip}:{port}")

        def _on_copy_invite(self, *_args):
            code = self.invite_row.get_title()
            clipboard = Gdk.Display.get_default().get_clipboard()
            clipboard.set(code)
            self.status_label.set_text(f"Copied invite code {code} to clipboard!")

        def _poll_lan_lobbies(self) -> bool:
            lobbies = self.scanner.poll()
            for row in self._lan_rows:
                self.lan_group.remove(row)
            self._lan_rows.clear()

            if not lobbies:
                self.lan_empty_row.set_visible(True)
                return True

            self.lan_empty_row.set_visible(False)
            for lobby in lobbies:
                row = Adw.ActionRow(
                    title=f"{lobby.host_name}'s Lobby ({lobby.gamemode})",
                    subtitle=f"{lobby.host_ip}:{lobby.game_port} • {lobby.player_count}/{lobby.max_players} players • Level: {lobby.host_level}",
                )
                btn = Gtk.Button(label="Join", valign=Gtk.Align.CENTER)
                btn.add_css_class("suggested-action")
                btn.connect("clicked", self._on_join_lan_lobby, lobby)
                row.add_suffix(btn)
                self.lan_group.add(row)
                self._lan_rows.append(row)
            return True

        def _on_join_lan_lobby(self, _btn, lobby: LanLobby):
            lvl = lobby.host_level.strip()
            target_level = lvl if (lvl and lvl.upper() != "MENU" and not lvl.upper().startswith("ST")) else None
            self._launch_client(lobby.host_ip, lobby.game_port, target_level)

        def _on_host_launch(self, *_args):
            cfg = LauncherConfig(
                mode="host",
                host="127.0.0.1",
                port=self._current_host_port(),
                name=self.host_name_row.get_text().strip() or "Raz",
                character=CHARACTERS[self.host_char_row.get_selected()][0],
                gamemode=GAMEMODES[self.host_mode_row.get_selected()][0],
                skip_intro=self.skip_intro_row.get_active(),
                keep_cutscenes=self.keep_cutscenes_row.get_active(),
                start_level=START_LEVELS[self.start_level_row.get_selected()][0],
            )
            self._do_launch(cfg)

        def _on_join_launch(self, *_args):
            raw = self.join_code_row.get_text().strip()
            decoded = decode_room_code(raw)
            if not decoded:
                self.status_label.set_text("Enter a valid Invite Code (PSY-...) or IP:Port.")
                return
            self._launch_client(decoded[0], decoded[1])

        def _launch_client(self, ip: str, port: int, start_level: str | None = None):
            cfg = LauncherConfig(
                mode="client",
                host=ip,
                port=port,
                name=self.join_name_row.get_text().strip() or "Lili",
                character=CHARACTERS[self.join_char_row.get_selected()][0],
                gamemode="coop",
                skip_intro=self.skip_intro_row.get_active(),
                keep_cutscenes=self.keep_cutscenes_row.get_active(),
                start_level=start_level or START_LEVELS[self.start_level_row.get_selected()][0],
            )
            self._do_launch(cfg)

        def _do_launch(self, cfg: LauncherConfig):
            game_dir = resolve_game_dir(self.dir_row.get_text().strip())
            try:
                launch_psychonauts(game_dir, cfg)
                if cfg.mode == "host":
                    self.status_label.set_text(f"Hosting on UDP {cfg.port}! Psychonauts launched.")
                else:
                    self.status_label.set_text(f"Joining {cfg.host}:{cfg.port}! Psychonauts launched.")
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
