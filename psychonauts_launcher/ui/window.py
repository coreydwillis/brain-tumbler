"""Main resizable libadwaita window for Psychonauts Launcher."""
from __future__ import annotations

from pathlib import Path

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("Adw", "1")
from gi.repository import Adw, Gdk, Gio, GLib, Gtk  # noqa: E402

from .. import APP_NAME, VERSION  # noqa: E402
from ..core.settings import (  # noqa: E402
    PRESET_RESOLUTIONS,
    DisplaySettings,
    display_settings_path,
    find_game_dir,
    gamescope_available,
    is_valid_game_dir,
    launch_psychonauts,
    load_display_settings,
    load_launcher_config,
    save_display_settings,
    save_launcher_config,
)


def _esc(text: str) -> str:
    return GLib.markup_escape_text(text or "")


class PsychonautsWindow(Adw.ApplicationWindow):
    def __init__(self, app: Adw.Application, initial_game_dir: Path | None = None):
        super().__init__(application=app, title=APP_NAME)
        self.set_default_size(680, 660)
        self.set_size_request(360, 480)

        self.cfg = load_launcher_config()
        if initial_game_dir and is_valid_game_dir(initial_game_dir):
            self.cfg["game_dir"] = str(initial_game_dir)
            save_launcher_config(self.cfg)
        elif not is_valid_game_dir(self.cfg.get("game_dir")):
            found = find_game_dir()
            if found:
                self.cfg["game_dir"] = str(found)
                save_launcher_config(self.cfg)

        self.has_gamescope = gamescope_available()
        self.monitor_size = self._detect_monitor_size()
        self.settings = load_display_settings()
        self._loading = False
        self._register_actions()

        self.toast_overlay = Adw.ToastOverlay()
        toolbar = Adw.ToolbarView()
        self.toast_overlay.set_child(toolbar)
        self.set_content(self.toast_overlay)

        # Header bar
        header = Adw.HeaderBar(title_widget=Adw.WindowTitle(title=APP_NAME, subtitle="Display & Graphics Settings"))
        play_btn = Gtk.Button()
        play_btn.set_child(Adw.ButtonContent(icon_name="media-playback-start-symbolic", label="Play"))
        play_btn.add_css_class("suggested-action")
        play_btn.connect("clicked", lambda *_: self._on_play())
        self.play_btn = play_btn
        header.pack_end(play_btn)

        menu = Gio.Menu()
        menu.append("Restore Recommended Defaults", "win.defaults")
        menu.append("Open Settings Folder", "win.open-config")
        menu.append(f"About {APP_NAME}", "win.about")
        header.pack_start(Gtk.MenuButton(icon_name="open-menu-symbolic", menu_model=menu))
        toolbar.add_top_bar(header)

        # Main preferences page
        page = Adw.PreferencesPage()
        toolbar.set_content(page)

        # ---- Display group ----
        display_group = Adw.PreferencesGroup(
            title="Display",
            description="Configured directly in DisplaySettings.ini before Psychonauts starts.",
        )

        res_labels = [label for _, _, label in PRESET_RESOLUTIONS] + ["Custom"]
        self.res_row = Adw.ComboRow(
            title="Resolution",
            subtitle="Sets ScreenWidth and ScreenHeight.",
            model=Gtk.StringList.new(res_labels),
        )
        self.res_row.connect("notify::selected", self._on_res_preset_changed)
        display_group.add(self.res_row)

        self.width_row = Adw.SpinRow.new_with_range(640, 7680, 1)
        self.width_row.set_title("Custom Width")
        self.width_row.connect("notify::value", lambda *_: self._save_from_ui())
        display_group.add(self.width_row)

        self.height_row = Adw.SpinRow.new_with_range(480, 4320, 1)
        self.height_row.set_title("Custom Height")
        self.height_row.connect("notify::value", lambda *_: self._save_from_ui())
        display_group.add(self.height_row)

        self.fullscreen_row = Adw.SwitchRow(
            title="Fullscreen",
            subtitle="Disable to play in a movable window.",
        )
        self.fullscreen_row.connect("notify::active", lambda *_: self._save_from_ui())
        display_group.add(self.fullscreen_row)

        self.vsync_row = Adw.SwitchRow(
            title="Vertical Sync (VSync)",
            subtitle="Prevents screen tearing; disable if you notice mouse lag.",
        )
        self.vsync_row.connect("notify::active", lambda *_: self._save_from_ui())
        display_group.add(self.vsync_row)

        gamma_scale = Gtk.Scale.new_with_range(Gtk.Orientation.HORIZONTAL, 0.5, 2.0, 0.05)
        gamma_scale.set_size_request(160, -1)
        gamma_scale.set_valign(Gtk.Align.CENTER)
        self.gamma_label = Gtk.Label(width_chars=5, xalign=1, css_classes=["numeric", "dim-label"])
        gamma_scale.connect("value-changed", self._on_gamma_changed)
        self.gamma_scale = gamma_scale
        gamma_row = Adw.ActionRow(title="Gamma Correction", subtitle="Adjust overall brightness (default 1.00).")
        gamma_row.add_suffix(gamma_scale)
        gamma_row.add_suffix(self.gamma_label)
        display_group.add(gamma_row)
        page.add(display_group)

        # ---- Graphics group ----
        gfx_group = Adw.PreferencesGroup(title="Graphics Quality")

        self.shadows_row = Adw.SwitchRow(title="Shadows", subtitle="Dynamic character and world shadows.")
        self.shadows_row.connect("notify::active", lambda *_: self._save_from_ui())
        gfx_group.add(self.shadows_row)

        self.fsaa_row = Adw.SwitchRow(
            title="Anti-Aliasing (FSAA)",
            subtitle="Smooth jagged edges; turn off if you see cursor or rendering glitches.",
        )
        self.fsaa_row.connect("notify::active", lambda *_: self._save_from_ui())
        gfx_group.add(self.fsaa_row)

        self.fsfx_row = Adw.SwitchRow(
            title="Full-Screen Effects (FSFX)",
            subtitle="Bloom, psychic vision tints, and post-processing effects.",
        )
        self.fsfx_row.connect("notify::active", lambda *_: self._save_from_ui())
        gfx_group.add(self.fsfx_row)

        self.shading_row = Adw.SwitchRow(
            title="Advanced Shading",
            subtitle="Higher-quality shaders and lighting.",
        )
        self.shading_row.connect("notify::active", lambda *_: self._save_from_ui())
        gfx_group.add(self.shading_row)
        page.add(gfx_group)

        # ---- Game & Compatibility group ----
        game_group = Adw.PreferencesGroup(title="Game &amp; Launch Options")

        choose_btn = Gtk.Button(label="Choose…", valign=Gtk.Align.CENTER)
        choose_btn.connect("clicked", lambda *_: self._choose_game_dir())
        self.game_dir_row = Adw.ActionRow(title="Psychonauts Install Folder")
        self.game_dir_row.add_suffix(choose_btn)
        game_group.add(self.game_dir_row)

        self.gamescope_row = Adw.SwitchRow(
            title="Use Gamescope (Fixes Fullscreen &amp; HiDPI Zoom)",
            subtitle=(
                "Runs Psychonauts inside Gamescope so fullscreen, scaling, and mouse alignment work cleanly on Wayland/Bazzite."
                if self.has_gamescope
                else "Gamescope was not detected on this system."
            ),
            sensitive=self.has_gamescope,
        )
        self.gamescope_row.connect("notify::active", lambda *_: self._save_launcher_opts())
        game_group.add(self.gamescope_row)

        self.driver_row = Adw.ComboRow(
            title="SDL Video Driver (without Gamescope)",
            subtitle="Use X11 (XWayland) if fullscreen or mouse input behaves oddly on Wayland.",
            model=Gtk.StringList.new(["Auto (Default)", "X11 (XWayland)", "Wayland"]),
        )
        self.driver_row.connect("notify::selected", lambda *_: self._save_launcher_opts())
        game_group.add(self.driver_row)

        self.args_row = Adw.EntryRow(title="Extra Launch Arguments")
        self.args_row.connect("changed", lambda *_: self._save_launcher_opts())
        game_group.add(self.args_row)

        ini_row = Adw.ActionRow(
            title="Settings File",
            subtitle=_esc(str(display_settings_path())),
        )
        game_group.add(ini_row)
        page.add(game_group)

        self._populate_ui()

    def _register_actions(self) -> None:
        for name, cb in (
            ("defaults", lambda *_: self._restore_defaults()),
            ("open-config", lambda *_: self._open_config_folder()),
            ("about", lambda *_: self._open_about()),
        ):
            act = Gio.SimpleAction.new(name, None)
            act.connect("activate", cb)
            self.add_action(act)

    def _populate_ui(self) -> None:
        self._loading = True
        try:
            s = self.settings
            preset_idx = len(PRESET_RESOLUTIONS)
            for idx, (w, h, _) in enumerate(PRESET_RESOLUTIONS):
                if s.screen_width == w and s.screen_height == h:
                    preset_idx = idx
                    break
            self.res_row.set_selected(preset_idx)
            self.width_row.set_value(s.screen_width)
            self.height_row.set_value(s.screen_height)
            is_custom = preset_idx == len(PRESET_RESOLUTIONS)
            self.width_row.set_visible(is_custom)
            self.height_row.set_visible(is_custom)

            self.fullscreen_row.set_active(s.fullscreen)
            self.vsync_row.set_active(s.vsync)
            self.gamma_scale.set_value(s.gamma_correction)
            self.gamma_label.set_label(f"{s.gamma_correction:.2f}")
            self.shadows_row.set_active(s.shadows)
            self.fsaa_row.set_active(s.fsaa)
            self.fsfx_row.set_active(s.fsfx)
            self.shading_row.set_active(s.advanced_shading)

            gdir = self.cfg.get("game_dir", "")
            self.game_dir_row.set_subtitle(_esc(gdir) if gdir else "Not found — choose your Psychonauts folder")
            self.play_btn.set_sensitive(is_valid_game_dir(gdir))

            driver_idx = {"auto": 0, "x11": 1, "wayland": 2}.get(self.cfg.get("video_driver", "auto"), 0)
            self.driver_row.set_selected(driver_idx)
            self.gamescope_row.set_active(bool(self.cfg.get("use_gamescope", True)) and self.has_gamescope)
            self.args_row.set_text(self.cfg.get("extra_args", ""))
        finally:
            self._loading = False

    def _on_res_preset_changed(self, *_args) -> None:
        if self._loading:
            return
        idx = self.res_row.get_selected()
        is_custom = idx >= len(PRESET_RESOLUTIONS)
        self.width_row.set_visible(is_custom)
        self.height_row.set_visible(is_custom)
        if not is_custom:
            w, h, _ = PRESET_RESOLUTIONS[idx]
            self._loading = True
            self.width_row.set_value(w)
            self.height_row.set_value(h)
            self._loading = False
        self._save_from_ui()

    def _on_gamma_changed(self, *_args) -> None:
        val = self.gamma_scale.get_value()
        self.gamma_label.set_label(f"{val:.2f}")
        if not self._loading:
            self._save_from_ui()

    def _save_from_ui(self) -> None:
        if self._loading:
            return
        self.settings = DisplaySettings(
            screen_width=int(self.width_row.get_value()),
            screen_height=int(self.height_row.get_value()),
            fullscreen=self.fullscreen_row.get_active(),
            vsync=self.vsync_row.get_active(),
            fsaa=self.fsaa_row.get_active(),
            fsfx=self.fsfx_row.get_active(),
            advanced_shading=self.shading_row.get_active(),
            shadows=self.shadows_row.get_active(),
            gamma_correction=float(self.gamma_scale.get_value()),
        )
        save_display_settings(self.settings, game_dir=self.cfg.get("game_dir"))

    def _save_launcher_opts(self) -> None:
        if self._loading:
            return
        self.cfg["video_driver"] = ("auto", "x11", "wayland")[self.driver_row.get_selected()]
        self.cfg["use_gamescope"] = self.gamescope_row.get_active()
        self.cfg["extra_args"] = self.args_row.get_text()
        save_launcher_config(self.cfg)

    @staticmethod
    def _detect_monitor_size() -> tuple[int, int] | None:
        try:
            display = Gdk.Display.get_default()
            if not display:
                return None
            monitors = display.get_monitors()
            if monitors.get_n_items() == 0:
                return None
            mon = monitors.get_item(0)
            geom = mon.get_geometry()
            scale = max(1, int(round(mon.get_scale_factor())))
            return (int(geom.width * scale), int(geom.height * scale))
        except Exception:
            return None

    def _choose_game_dir(self) -> None:
        dialog = Gtk.FileDialog(title="Choose Psychonauts Folder")

        def on_done(dlg, res) -> None:
            try:
                folder = dlg.select_folder_finish(res)
            except Exception:
                return
            if folder and folder.get_path():
                chosen = Path(folder.get_path())
                self.cfg["game_dir"] = str(chosen)
                save_launcher_config(self.cfg)
                self._populate_ui()
                if not is_valid_game_dir(chosen):
                    self.toast_overlay.add_toast(Adw.Toast.new("No Psychonauts executable found in that folder."))

        dialog.select_folder(self, None, on_done)

    def _restore_defaults(self) -> None:
        self.settings = DisplaySettings()
        save_display_settings(self.settings, game_dir=self.cfg.get("game_dir"))
        self._populate_ui()
        self.toast_overlay.add_toast(Adw.Toast.new("Restored recommended display settings"))

    def _open_config_folder(self) -> None:
        folder = display_settings_path().parent
        folder.mkdir(parents=True, exist_ok=True)
        Gtk.FileLauncher.new(Gio.File.new_for_path(str(folder))).launch(self, None, None, None)

    def _on_play(self) -> None:
        self._save_from_ui()
        self._save_launcher_opts()
        gdir = self.cfg.get("game_dir", "")
        if not is_valid_game_dir(gdir):
            self.toast_overlay.add_toast(Adw.Toast.new("Choose your Psychonauts install folder first."))
            return
        try:
            launch_psychonauts(
                Path(gdir),
                settings=self.settings,
                video_driver=self.cfg.get("video_driver", "auto"),
                use_gamescope=bool(self.cfg.get("use_gamescope", True)),
                output_size=self.monitor_size,
                extra_args=self.cfg.get("extra_args", ""),
            )
            self.toast_overlay.add_toast(Adw.Toast.new("Launching Psychonauts…"))
        except Exception as exc:
            self.toast_overlay.add_toast(Adw.Toast.new(f"Could not launch: {exc}"))

    def _open_about(self) -> None:
        about = Adw.AboutDialog(
            application_name=APP_NAME,
            application_icon="applications-games-symbolic",
            version=VERSION,
            developer_name="Corey Willis",
            comments="Pre-launch graphics, display, and compatibility configurator for Psychonauts.",
            license_type=Gtk.License.GPL_3_0,
            website="https://github.com/coreydwillis/psychonauts-launcher",
        )
        about.present(self)
