"""Main resizable libadwaita window for Psychonauts Launcher."""
from __future__ import annotations

from pathlib import Path
import threading

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("Adw", "1")
from gi.repository import Adw, Gdk, Gio, GLib, Gtk  # noqa: E402

from .. import APP_ID, APP_NAME, VERSION  # noqa: E402
from ..core.fixes import (  # noqa: E402
    ModernizationFixes,
    apply_linux_openal_fix,
    apply_profile_fixes,
    find_profile_inis,
    system_openal_32bit_available,
)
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
    load_modernization_fixes,
    save_display_settings,
    save_launcher_config,
)
from ..core.updater import (  # noqa: E402
    ReleaseUpdate,
    can_self_install,
    check_for_update,
    install_update,
    relaunch_after_update,
)


def _esc(text: str) -> str:
    return GLib.markup_escape_text(text or "")


class PsychonautsWindow(Adw.ApplicationWindow):
    def __init__(self, app: Adw.Application, initial_game_dir: Path | None = None):
        super().__init__(application=app, title=APP_NAME)
        self.set_default_size(680, 700)
        self.set_size_request(360, 480)
        self._load_css()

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
        self.has_system_openal = system_openal_32bit_available()
        self.monitor_size = self._detect_monitor_size()
        self.settings = load_display_settings()
        self.fixes = load_modernization_fixes(self.cfg)
        self._pending_update: ReleaseUpdate | None = None
        self._updating = False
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
        menu.append("Check for Updates", "win.check-updates")
        menu.append("Restore Recommended Defaults", "win.defaults")
        menu.append("Open Settings Folder", "win.open-config")
        menu.append(f"About {APP_NAME}", "win.about")
        header.pack_start(Gtk.MenuButton(icon_name="open-menu-symbolic", menu_model=menu))
        toolbar.add_top_bar(header)

        self.update_banner = Adw.Banner(title="", button_label="Update", revealed=False)
        self.update_banner.connect("button-clicked", lambda *_: self._on_update_clicked())
        toolbar.add_top_bar(self.update_banner)

        # Main preferences page
        page = Adw.PreferencesPage()
        toolbar.set_content(page)

        # ---- Hero Header Card (Nebula / PsyCoopDX-aligned) ----
        hero_group = Adw.PreferencesGroup()
        hero_card = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=16)
        hero_card.add_css_class("psy-hero-card")

        icon_img = self._build_hero_icon()
        icon_img.set_valign(Gtk.Align.CENTER)
        hero_card.append(icon_img)

        hero_text = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=6)
        hero_text.set_hexpand(True)
        hero_text.set_valign(Gtk.Align.CENTER)

        hero_title = Gtk.Label(label=APP_NAME, xalign=0, css_classes=["title-2"])
        hero_sub = Gtk.Label(
            label="Pre-launch display, graphics, and modernization configurator for Psychonauts (2005).",
            xalign=0,
            wrap=True,
            css_classes=["dim-label"],
        )
        hero_text.append(hero_title)
        hero_text.append(hero_sub)

        pills_box = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        pills_box.set_margin_top(2)
        self.game_pill = Gtk.Label(label="Checking install…", css_classes=["psy-pill-badge"])
        self.profiles_pill = Gtk.Label(label="Profiles", css_classes=["psy-pill-badge", "psy-pill-accent"])
        self.gamescope_pill = Gtk.Label(label="Gamescope", css_classes=["psy-pill-badge", "psy-pill-accent"])
        pills_box.append(self.game_pill)
        pills_box.append(self.profiles_pill)
        pills_box.append(self.gamescope_pill)
        hero_text.append(pills_box)

        hero_card.append(hero_text)
        hero_group.add(hero_card)
        page.add(hero_group)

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

        # ---- Modernization Fixes group (Universal) ----
        fixes_group = Adw.PreferencesGroup(
            title="Modernization Fixes",
            description="Applied automatically to Psychonauts player profiles whenever you change a setting.",
        )

        self.uninvert_cam_row = Adw.SwitchRow(
            title="Modern Camera Controls",
            subtitle="Replaces Psychonauts's inverted 2005 orbital camera with modern look controls (move right/up to look right/up).",
        )
        self.uninvert_cam_row.connect("notify::active", lambda *_: self._save_fixes())
        fixes_group.add(self.uninvert_cam_row)

        self.controller_spin_row = Adw.SwitchRow(
            title="Fix Modern Controller Camera Spin",
            subtitle="Remaps right-stick look axes so triggers on Xbox/PlayStation/Steam Deck controllers don't spin the camera.",
        )
        self.controller_spin_row.connect("notify::active", lambda *_: self._save_fixes())
        fixes_group.add(self.controller_spin_row)

        self.smart_cam_row = Adw.SwitchRow(
            title="Disable Auto-Centering Smart Camera",
            subtitle="Stops the camera from swinging behind Raz automatically and fighting mouse look.",
        )
        self.smart_cam_row.connect("notify::active", lambda *_: self._save_fixes())
        fixes_group.add(self.smart_cam_row)

        self.profiles_row = Adw.ActionRow(title="Player Profiles")
        fixes_group.add(self.profiles_row)
        page.add(fixes_group)

        # ---- Game & Linux Compatibility group ----
        game_group = Adw.PreferencesGroup(title="Game &amp; Linux Compatibility")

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

        self.openal_row = Adw.SwitchRow(
            title="Prefer System OpenAL (Optional Audio Workaround)",
            subtitle=(
                "Only enable if you hear silent or crackling audio. Backs up bundled libopenal.so.1 and raises OpenAL-Soft's source limit."
                if self.has_system_openal
                else "32-bit system libopenal.so.1 not detected; keeping bundled audio library."
            ),
            sensitive=self.has_system_openal,
        )
        self.openal_row.connect("notify::active", lambda *_: self._save_fixes())
        game_group.add(self.openal_row)

        self.audio_driver_row = Adw.ComboRow(
            title="SDL Audio Driver",
            subtitle="Leave on Auto unless you have audio issues (uses SDL 1.2 driver names).",
            model=Gtk.StringList.new(["Auto (Default)", "PulseAudio (pulse)", "ALSA (alsa)"]),
        )
        self.audio_driver_row.connect("notify::selected", lambda *_: self._save_fixes())
        game_group.add(self.audio_driver_row)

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
        self._check_updates_async(manual=False)

    def _register_actions(self) -> None:
        for name, cb in (
            ("check-updates", lambda *_: self._check_updates_async(manual=True)),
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

            f = self.fixes
            self.uninvert_cam_row.set_active(f.uninvert_camera)
            self.controller_spin_row.set_active(f.fix_controller_spin)
            self.smart_cam_row.set_active(f.disable_smart_camera)
            self.openal_row.set_active(f.linux_use_system_openal and self.has_system_openal)
            audio_idx = {"auto": 0, "pulse": 1, "alsa": 2}.get(f.linux_audio_driver, 0)
            self.audio_driver_row.set_selected(audio_idx)

            profiles = find_profile_inis(data_dir=display_settings_path().parent, game_dir=gdir or None)
            if profiles:
                noun = "profile" if len(profiles) == 1 else "profiles"
                self.profiles_row.set_subtitle(f"Synced automatically with {len(profiles)} saved {noun}.")
                self.profiles_pill.set_label(f"{len(profiles)} {noun.title()} Synced")
                self.profiles_pill.set_visible(True)
            else:
                self.profiles_row.set_subtitle("No saved profiles yet — fixes will apply automatically after you create one in-game.")
                self.profiles_pill.set_label("Auto-Sync Ready")
                self.profiles_pill.set_visible(True)

            self._update_status_pills()
        finally:
            self._loading = False

    def _load_css(self) -> None:
        css_path = Path(__file__).with_name("style.css")
        if not css_path.is_file():
            return
        provider = Gtk.CssProvider()
        provider.load_from_path(str(css_path))
        display = Gdk.Display.get_default()
        if display:
            Gtk.StyleContext.add_provider_for_display(
                display, provider, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION
            )

    @staticmethod
    def _build_hero_icon() -> Gtk.Widget:
        local_svg = Path(__file__).resolve().parents[2] / "packaging" / f"{APP_ID}.svg"
        if local_svg.is_file():
            img = Gtk.Image.new_from_file(str(local_svg))
        else:
            img = Gtk.Image.new_from_icon_name(APP_ID)
        img.set_pixel_size(60)
        return img

    def _update_status_pills(self) -> None:
        valid = is_valid_game_dir(self.cfg.get("game_dir", ""))
        self.game_pill.remove_css_class("psy-pill-ready")
        self.game_pill.remove_css_class("psy-pill-warn")
        if valid:
            self.game_pill.set_label("Game Ready")
            self.game_pill.add_css_class("psy-pill-ready")
        else:
            self.game_pill.set_label("Select Game Folder")
            self.game_pill.add_css_class("psy-pill-warn")

        gs_on = self.has_gamescope and bool(self.cfg.get("use_gamescope", True))
        self.gamescope_pill.set_visible(gs_on)
        if gs_on:
            self.gamescope_pill.set_label("Gamescope Active")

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
        self._update_status_pills()

    def _save_fixes(self) -> None:
        if self._loading:
            return
        self.fixes.uninvert_camera = self.uninvert_cam_row.get_active()
        self.fixes.fix_controller_spin = self.controller_spin_row.get_active()
        self.fixes.disable_smart_camera = self.smart_cam_row.get_active()
        self.fixes.linux_use_system_openal = self.openal_row.get_active()
        self.fixes.linux_audio_driver = ("auto", "pulse", "alsa")[
            self.audio_driver_row.get_selected()
        ]
        self.cfg["fixes"] = self.fixes.to_dict()
        save_launcher_config(self.cfg)
        gdir = self.cfg.get("game_dir") or None
        apply_profile_fixes(
            self.fixes,
            data_dir=display_settings_path().parent,
            game_dir=gdir,
        )
        if gdir and is_valid_game_dir(gdir) and self.has_system_openal:
            apply_linux_openal_fix(gdir, self.fixes.linux_use_system_openal, has_system_openal=True)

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
        self.fixes = ModernizationFixes()
        self.cfg["fixes"] = self.fixes.to_dict()
        save_launcher_config(self.cfg)
        save_display_settings(self.settings, game_dir=self.cfg.get("game_dir"))
        gdir = self.cfg.get("game_dir") or None
        apply_profile_fixes(
            self.fixes,
            data_dir=display_settings_path().parent,
            game_dir=gdir,
        )
        if gdir and is_valid_game_dir(gdir) and self.has_system_openal:
            apply_linux_openal_fix(gdir, self.fixes.linux_use_system_openal, has_system_openal=True)
        self._populate_ui()
        self.toast_overlay.add_toast(Adw.Toast.new("Restored recommended display and modernization defaults"))

    def _open_config_folder(self) -> None:
        folder = display_settings_path().parent
        folder.mkdir(parents=True, exist_ok=True)
        Gtk.FileLauncher.new(Gio.File.new_for_path(str(folder))).launch(self, None, None, None)

    def _on_play(self) -> None:
        self._save_from_ui()
        self._save_launcher_opts()
        self._save_fixes()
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
                output_size=None,
                extra_args=self.cfg.get("extra_args", ""),
                fixes=self.fixes,
            )
            self.toast_overlay.add_toast(Adw.Toast.new("Launching Psychonauts…"))
        except Exception as exc:
            self.toast_overlay.add_toast(Adw.Toast.new(f"Could not launch: {exc}"))

    def _check_updates_async(self, *, manual: bool) -> None:
        if self._updating:
            return

        def worker() -> None:
            try:
                upd = check_for_update()
            except Exception as exc:
                if manual:
                    GLib.idle_add(
                        self.toast_overlay.add_toast,
                        Adw.Toast.new(f"Update check failed: {exc}"),
                    )
                return
            GLib.idle_add(self._on_update_check_result, upd, manual)

        threading.Thread(target=worker, daemon=True).start()

    def _on_update_check_result(self, upd: ReleaseUpdate | None, manual: bool) -> bool:
        self._pending_update = upd
        if upd is None:
            self.update_banner.set_revealed(False)
            if manual:
                self.toast_overlay.add_toast(Adw.Toast.new(f"{APP_NAME} {VERSION} is up to date."))
            return False
        self.update_banner.set_title(f"{APP_NAME} {upd.tag} is available")
        self.update_banner.set_button_label("Update" if can_self_install(upd) else "View Release")
        self.update_banner.set_revealed(True)
        return False

    def _on_update_clicked(self) -> None:
        upd = self._pending_update
        if not upd or self._updating:
            return
        if not can_self_install(upd):
            Gtk.UriLauncher.new(upd.html_url).launch(self, None, None, None)
            return

        self._updating = True
        self.update_banner.set_button_label("Updating…")
        self.update_banner.set_title(f"Downloading {APP_NAME} {upd.tag}…")

        def worker() -> None:
            try:
                install_update(
                    upd,
                    on_progress=lambda msg: GLib.idle_add(self.update_banner.set_title, msg),
                )
            except Exception as exc:
                GLib.idle_add(self._on_update_failed, str(exc))
                return
            GLib.idle_add(self._on_update_installed, upd.tag)

        threading.Thread(target=worker, daemon=True).start()

    def _on_update_failed(self, err: str) -> bool:
        self._updating = False
        self.update_banner.set_button_label("Retry")
        self.update_banner.set_title(f"Update failed: {err}")
        self.toast_overlay.add_toast(Adw.Toast.new(f"Update failed: {err}"))
        return False

    def _on_update_installed(self, tag: str) -> bool:
        self._updating = False
        self.toast_overlay.add_toast(Adw.Toast.new(f"Updated to {tag}. Restarting…"))
        relaunch_after_update(APP_ID)
        app = self.get_application()
        if app:
            GLib.timeout_add(300, lambda: (app.quit(), False)[1])
        return False

    def _open_about(self) -> None:
        about = Adw.AboutDialog(
            application_name=APP_NAME,
            application_icon=APP_ID,
            version=VERSION,
            developer_name="Corey Willis",
            comments="Pre-launch graphics, display, and modernization configurator for Psychonauts.",
            license_type=Gtk.License.GPL_3_0,
            website="https://github.com/coreydwillis/psychonauts-launcher",
        )
        about.present(self)
