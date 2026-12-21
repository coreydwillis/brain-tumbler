from __future__ import annotations

import argparse
import os
import random
import shutil
import subprocess
import sys
import threading
import urllib.request
import webbrowser
from pathlib import Path

from . import APP_ID, TAG_VERSION, VERSION
from .portraits import extract_character_portraits, portrait_path_for
from .core import (
    CHARACTER_DETAILS,
    CHARACTERS,
    GAMEMODE_SUMMARIES,
    SHARED_SCORE_MODES,
    TIMED_MODES,
    mode_rules_preview,
    GAMEMODES,
    START_LEVEL_CATEGORIES,
    START_LEVELS,
    LauncherConfig,
    delete_coop_save_slot,
    detect_install_edition,
    find_level_category_and_index,
    is_flatpak,
    launch_psychonauts,
    list_coop_save_slot_options,
    load_launcher_prefs,
    resolve_game_dir,
    save_launcher_prefs,
)
from .network_helpers import (
    JoinTargetInfo,
    LanLobby,
    LanLobbyScanner,
    RelayLobby,
    RelayPingResult,
    RelayQueryResult,
    classify_join_target,
    decode_room_code,
    detect_lan_ip,
    encode_room_code,
    explain_relay_error,
    format_online_invite,
    generate_room_code,
    parse_host_port,
    parse_online_invite,
    ping_relay_server,
    query_relay_lobbies_ex,
    record_recent_relay,
)
from .content_filter import CommunityWordFilter
from . import discord_join
from .updater import (
    ReleaseUpdate,
    check_for_update,
    download_and_install_flatpak_update,
    relaunch_after_update,
)

APP_NAME = "PsyCoopDX"
DEFAULT_PSYNET_DIRECTORY = "2.31.227.157:27779"
ONLINE_REFRESH_SECONDS = 5  # hosts report changes to the server this often too
OTHER_VERSION_MESSAGE = "This room uses a different version of PsyCoopDX. You and the host both need the latest one."

NAV_ITEMS: tuple[tuple[str, str, str], ...] = (
    ("join", "Join Game", "network-wireless-symbolic"),
    ("host", "Host Game", "applications-games-symbolic"),
    ("profile", "Your Profile", "avatar-default-symbolic"),
    ("guide", "Controls & Guide", "help-about-symbolic"),
)

HIDE_TIME_OPTIONS: tuple[tuple[int, str], ...] = (
    (10, "10 seconds"),
    (15, "15 seconds"),
    (20, "20 seconds (Default)"),
    (30, "30 seconds"),
    (45, "45 seconds"),
    (60, "60 seconds"),
)

ROUND_TIME_OPTIONS: tuple[tuple[int, str], ...] = (
    (60, "1 minute (60s)"),
    (90, "1.5 minutes (90s)"),
    (120, "2 minutes (120s)"),
    (180, "3 minutes (180s)"),
    (240, "4 minutes (240s)"),
    (300, "5 minutes (300s)"),
)

SEEKER_COUNT_OPTIONS: tuple[tuple[int, str], ...] = (
    (1, "1 Seeker / Alpha"),
    (2, "2 Seekers / Alphas"),
    (3, "3 Seekers / Alphas"),
)

TAG_SHIELD_OPTIONS: tuple[tuple[int, str], ...] = (
    (1, "1 second"),
    (3, "3 seconds (Default)"),
    (5, "5 seconds"),
    (8, "8 seconds"),
)

SCORE_GOAL_OPTIONS: tuple[tuple[int, str], ...] = (
    (100, "100 points (Quick)"),
    (150, "150 points"),
    (200, "200 points (Default)"),
    (300, "300 points (Extended)"),
)


def _find_app_icon_path() -> Path | None:
    here = Path(__file__).resolve().parent
    candidates = [
        Path(f"/app/share/icons/hicolor/scalable/apps/{APP_ID}.svg"),
        here.parent.parent / "packaging" / f"{APP_ID}.svg",
    ]
    for p in candidates:
        if p.is_file():
            return p
    return None


def _build_dynamic_char_css() -> str:
    rules = []
    for cid, _name, _role, _raz, color in CHARACTER_DETAILS:
        rules.append(f".psy-char-{cid} {{ background-color: {color}; }}")
    return "\n".join(rules)


def run_gui(
    initial_game_dir: str | None,
    theme_override: str | None = None,
    initial_join: str | None = None,
    start_error: str | None = None,
) -> int:
    import gi

    gi.require_version("Gtk", "4.0")
    gi.require_version("Adw", "1")
    from gi.repository import Adw, Gdk, Gio, GLib, Gtk, Pango

    def esc(text: str) -> str:
        return GLib.markup_escape_text(text or "")

    def make_button(
        label: str,
        on_click=None,
        icon: str = "",
        styles: tuple[str, ...] = (),
    ) -> Gtk.Button:
        btn = Gtk.Button()
        if icon:
            btn.set_child(Adw.ButtonContent(icon_name=icon, label=label))
        else:
            btn.set_label(label)
        for style in styles:
            btn.add_css_class(style)
        if on_click:
            btn.connect("clicked", lambda *_: on_click())
        return btn

    def make_pill(text: str, extra_class: str = "") -> Gtk.Label:
        lbl = Gtk.Label(label=text)
        lbl.add_css_class("psy-pill-badge")
        if extra_class:
            lbl.add_css_class(extra_class)
        return lbl


    class PsyCoopWindow(Adw.ApplicationWindow):
        def __init__(self, app: Adw.Application, game_dir: Path, prefs: dict):
            try:
                win_w = max(780, min(1600, int(prefs.get("window_width", 1040))))
            except (TypeError, ValueError):
                win_w = 1040
            try:
                win_h = max(580, min(1200, int(prefs.get("window_height", 740))))
            except (TypeError, ValueError):
                win_h = 740
            super().__init__(
                application=app,
                title=APP_NAME,
                default_width=win_w,
                default_height=win_h,
            )
            self.set_size_request(360, 480)
            self.prefs = prefs
            saved_dir = prefs.get("game_dir")
            self.game_dir = resolve_game_dir(initial_game_dir or saved_dir or game_dir)
            self.lan_ip = detect_lan_ip()
            self._local_relay_proc = None
            self._local_relay_addr: str = ""
            self._syncing_adv_expander = False
            self.scanner = LanLobbyScanner()
            self.scanner.start()
            self.word_filter = CommunityWordFilter()
            self.word_filter.load_cached()
            threading.Thread(target=self.word_filter.refresh_async_safe, daemon=True).start()
            self._lan_rows: list[Gtk.Widget] = []
            self._lan_snapshot: list[tuple] | None = None
            self._online_rooms_cache: list[RelayLobby] = []
            self._online_relay_target: tuple[str, int] = ("", 27779)
            self._online_last_reachable: bool | None = None
            self._char_buttons: dict[str, Gtk.Button] = {}
            self._char_avatar_slots: dict[str, Gtk.Box] = {}
            self._char_portraits: dict[str, Path] = {}
            self._pending_update: ReleaseUpdate | None = None
            self._syncing_char = False
            self._syncing_relay = False
            self._syncing_mode = False
            self._host_ping_seq = 0
            self._join_ping_seq = 0
            self._online_query_seq = 0
            self._online_answered_seq = 0
            self._online_poll_ticks = 0
            self._online_poll_running = False
            self._online_poll_misses = 0
            self._discovered_psynet: str = DEFAULT_PSYNET_DIRECTORY
            saved_conn = prefs.get("host_conn_mode", "")
            if saved_conn in ("lan", "relay"):
                self._host_conn_mode = saved_conn
            elif saved_conn == "direct":
                self._host_conn_mode = "lan"
            else:
                self._host_conn_mode = "relay"
            self._selected_char_id = prefs.get("character", "raz")
            if self._selected_char_id not in {c[0] for c in CHARACTERS}:
                self._selected_char_id = "raz"
            self._syncing_level = False
            self._save_slot_options: list[tuple[str, str]] = list_coop_save_slot_options()

            self.connect("close-request", self._on_close)
            self._register_actions()

            self.toast_overlay = Adw.ToastOverlay()
            self.set_content(self.toast_overlay)

            self.split_view = Adw.NavigationSplitView(
                min_sidebar_width=210,
                max_sidebar_width=250,
            )
            self.toast_overlay.set_child(self.split_view)

            # Responsive collapse matching Nebula (680sp)
            bp = Adw.Breakpoint.new(Adw.BreakpointCondition.parse("max-width: 680sp"))
            bp.add_setter(self.split_view, "collapsed", True)
            self.add_breakpoint(bp)

            self._build_sidebar()
            self._build_content()
            navigation_keys = Gtk.EventControllerKey()
            navigation_keys.set_propagation_phase(Gtk.PropagationPhase.CAPTURE)
            navigation_keys.connect("key-pressed", self._on_navigation_key)
            self.add_controller(navigation_keys)
            self._last_selected_gamemode = GAMEMODES[self.host_mode_row.get_selected()][0]

            # Restore saved character selection BEFORE toggling mode widgets so prefs are never overwritten
            self._select_character_by_id(self._selected_char_id, silent=True)

            # Select initial page (Join Game first, SM64CoopDX style)
            self.nav_list.select_row(self.nav_rows["join"])
            self._apply_host_conn_mode(self._host_conn_mode, save=False)
            self._refresh_gamemode_controls()
            self._refresh_profile_summary_pills()
            self._refresh_invite_code()
            self._refresh_host_relay_status_hint()
            self._refresh_recent_relays_ui()
            self._refresh_join_code_classification()
            self._refresh_game_install_status()
            self._refresh_mode_preview()

            GLib.timeout_add(1000, self._poll_lan_lobbies)
            GLib.timeout_add_seconds(ONLINE_REFRESH_SECONDS, self._poll_online_lobbies)
            self._check_updates_async(silent=True)
            GLib.idle_add(self._refresh_online_lobbies_startup)
            threading.Thread(target=self._discover_psynet, args=(not saved_conn,), daemon=True).start()

        def _is_local_relay_running(self) -> bool:
            proc = getattr(self, "_local_relay_proc", None)
            return proc is not None and proc.poll() is None

        def _is_custom_relay_active(self) -> bool:
            return bool(self._custom_relay_text())

        def _custom_relay_text(self) -> str:
            """The server the player chose, or "" for the default one. The host and join rows stay in sync."""
            row = getattr(self, "host_relay_row", None) or getattr(self, "join_relay_row", None)
            return row.get_text().strip() if row is not None else ""

        def _on_use_default_relay(self, *_args) -> None:
            self._sync_relay_text("", "reset")
            self.show_toast("Using the default PsyNet server.")
            self._refresh_online_lobbies(silent=True)

        def active_directory_server(self) -> str:
            if self._is_local_relay_running() and getattr(self, "_local_relay_addr", ""):
                return self._local_relay_addr
            return self._custom_relay_text() or self._discovered_psynet or DEFAULT_PSYNET_DIRECTORY

        def _on_adv_expander_toggled(self, source: str) -> None:
            if getattr(self, "_syncing_adv_expander", False):
                return
            self._syncing_adv_expander = True
            try:
                src_exp = getattr(self, f"{source}_adv_expander", None)
                other = "join" if source == "host" else "host"
                other_exp = getattr(self, f"{other}_adv_expander", None)
                if src_exp is not None and other_exp is not None:
                    expanded = src_exp.get_expanded()
                    if other_exp.get_expanded() != expanded:
                        other_exp.set_expanded(expanded)
            finally:
                self._syncing_adv_expander = False
            self._refresh_host_relay_status_hint()
            self._refresh_invite_code()
            self._refresh_join_code_classification()

        def _refresh_online_lobbies_startup(self) -> bool:
            self._refresh_online_lobbies(silent=True)
            return False

        def _discover_psynet(self, first_run: bool) -> None:
            spec = os.environ.get("PSYCOOP_DIRECTORY", "").strip()
            if not spec:
                try:
                    url = "https://raw.githubusercontent.com/coreydwillis/psycoopdx/main/deploy/psynet.txt"
                    with urllib.request.urlopen(url, timeout=5) as response:
                        spec = response.read(265).decode("ascii").strip()
                except (OSError, UnicodeError, ValueError):
                    spec = ""
            if spec and (len(spec) > 260 or not parse_host_port(spec, 27779)):
                spec = ""

            def apply_directory():
                prev_dir = self._discovered_psynet
                if spec:
                    self._discovered_psynet = spec
                if first_run:
                    self._apply_host_conn_mode("relay", save=False)
                self._refresh_host_relay_status_hint()
                self._refresh_invite_code()
                self._refresh_join_code_classification()
                if spec and spec.lower() != prev_dir.lower() and not self._is_local_relay_running():
                    self._refresh_online_lobbies(silent=True)
                return False

            GLib.idle_add(apply_directory)

        # ---- actions & menu ----

        def _register_actions(self) -> None:
            actions = {
                "open-logs": lambda *_: self._on_open_logs_clicked(),
                "check-updates": lambda *_: self._check_updates_async(silent=False),
                "about": lambda *_: self._open_about(),
            }
            for name, cb in actions.items():
                act = Gio.SimpleAction.new(name, None)
                act.connect("activate", cb)
                self.add_action(act)

            theme_act = Gio.SimpleAction.new("set-theme", GLib.VariantType.new("s"))
            theme_act.connect("activate", lambda _a, param: self._set_theme(param.get_string()))
            self.add_action(theme_act)

        def _build_main_menu_model(self) -> Gio.Menu:
            menu = Gio.Menu()
            current_theme = self.prefs.get("theme", "system")

            theme_sub = Gio.Menu()
            for key, label in (("system", "Follow System"), ("dark", "Dark"), ("light", "Light")):
                title = f"✓ {label}" if current_theme == key else label
                item = Gio.MenuItem.new(title, None)
                item.set_action_and_target_value("win.set-theme", GLib.Variant.new_string(key))
                theme_sub.append_item(item)

            s1 = Gio.Menu()
            s1.append_submenu("Appearance", theme_sub)
            s1.append("Open Logs Folder", "win.open-logs")
            menu.append_section(None, s1)

            s2 = Gio.Menu()
            s2.append("Check for Updates", "win.check-updates")
            s2.append(f"About {APP_NAME}", "win.about")
            menu.append_section(None, s2)
            return menu

        def _set_theme(self, theme: str) -> None:
            self.prefs["theme"] = theme
            save_launcher_prefs(self.prefs)
            scheme = {
                "light": Adw.ColorScheme.FORCE_LIGHT,
                "dark": Adw.ColorScheme.FORCE_DARK,
            }.get(theme, Adw.ColorScheme.DEFAULT)
            Adw.StyleManager.get_default().set_color_scheme(scheme)
            self.menu_btn.set_menu_model(self._build_main_menu_model())

        def show_toast(self, message: str, timeout: int = 3) -> None:
            toast = Adw.Toast(title=message, timeout=timeout, use_markup=False)
            self.toast_overlay.add_toast(toast)

        # ---- sidebar ----

        def _build_sidebar(self) -> None:
            side_toolbar = Adw.ToolbarView()
            side_header = Adw.HeaderBar(
                title_widget=Adw.WindowTitle(title=APP_NAME, subtitle=TAG_VERSION)
            )
            self.menu_btn = Gtk.MenuButton(
                icon_name="open-menu-symbolic",
                menu_model=self._build_main_menu_model(),
                tooltip_text="Main Menu",
            )
            side_header.pack_end(self.menu_btn)
            side_toolbar.add_top_bar(side_header)

            self.nav_list = Gtk.ListBox(css_classes=["navigation-sidebar"])
            self.nav_rows: dict[str, Gtk.ListBoxRow] = {}
            self.lan_count_pill = make_pill("0", "psy-pill-accent")
            self.lan_count_pill.set_visible(False)

            for key, label, icon_name in NAV_ITEMS:
                row_box = Gtk.Box(
                    spacing=12, margin_top=6, margin_bottom=6, margin_start=6, margin_end=6
                )
                row_box.append(Gtk.Image.new_from_icon_name(icon_name))
                row_box.append(Gtk.Label(label=label, xalign=0, hexpand=True))
                if key == "join":
                    row_box.append(self.lan_count_pill)
                elif key == "profile":
                    row_box.append(make_pill(str(len(CHARACTERS))))
                row = Gtk.ListBoxRow(child=row_box)
                row._nav_key = key  # type: ignore[attr-defined]
                self.nav_rows[key] = row
                self.nav_list.append(row)

            self.nav_list.connect("row-selected", self._on_nav_selected)
            side_toolbar.set_content(
                Gtk.ScrolledWindow(hscrollbar_policy=Gtk.PolicyType.NEVER, child=self.nav_list)
            )

            # Bottom sidebar footer (Nebula-style status + quick primary action)
            footer = Gtk.Box(
                orientation=Gtk.Orientation.VERTICAL,
                spacing=8,
                css_classes=["psy-sidebar-footer"],
            )
            status_row = Gtk.Box(spacing=6)
            self.sidebar_install_pill = make_pill("Checking…")
            self.sidebar_install_btn = Gtk.Button(
                child=self.sidebar_install_pill,
                css_classes=["flat", "psy-install-pill-btn"],
                tooltip_text="Click to configure Psychonauts game folder",
            )
            self.sidebar_install_btn.connect("clicked", lambda *_: self.nav_list.select_row(self.nav_rows["profile"]))
            status_row.append(self.sidebar_install_btn)
            lan_lbl = Gtk.Label(
                label=self.lan_ip,
                xalign=1,
                hexpand=True,
                css_classes=["caption", "dim-label", "monospace"],
            )
            status_row.append(lan_lbl)
            footer.append(status_row)

            quick_host = make_button(
                "Quick Host",
                self._on_host_launch,
                icon="media-playback-start-symbolic",
                styles=("suggested-action",),
            )
            in_game_menu = make_button("In-Game Menu", self._on_menu_launch, icon="input-gaming-symbolic")
            in_game_menu.set_tooltip_text("Start Psychonauts at its main menu, then host or join from there")
            footer.append(in_game_menu)
            footer.append(quick_host)
            side_toolbar.add_bottom_bar(footer)

            self.split_view.set_sidebar(Adw.NavigationPage(child=side_toolbar, title=APP_NAME))

        def _on_nav_selected(self, _listbox, row: Gtk.ListBoxRow | None) -> None:
            if not row:
                return
            key = getattr(row, "_nav_key", "join")
            titles = {
                "join": ("Join Game", "Browse public online lobbies, enter a room code, or join on LAN"),
                "host": ("Host Game", "Pick a mode, configure rules, and launch"),
                "profile": ("Your Profile", "Set your name, character, and Psychonauts folder once"),
                "guide": ("Controls & Guide", "Hotkeys, online play, and chat commands"),
            }
            t, sub = titles.get(key, (APP_NAME, ""))
            self.content_title.set_title(t)
            self.content_title.set_subtitle(sub)
            self.content_stack.set_visible_child_name(key)
            self.set_title(f"{APP_NAME} / {t}")
            if key == "join":
                self._on_join_tab_changed()
            self.split_view.set_show_content(True)

        def _on_navigation_key(self, _controller, keyval, _keycode, state) -> bool:
            if not state & Gdk.ModifierType.CONTROL_MASK or state & (Gdk.ModifierType.SHIFT_MASK | Gdk.ModifierType.ALT_MASK):
                return False
            pages = {Gdk.KEY_1: "join", Gdk.KEY_2: "host", Gdk.KEY_3: "profile", Gdk.KEY_4: "guide"}
            if keyval in pages:
                self.nav_list.select_row(self.nav_rows[pages[keyval]])
                return True
            if self.content_stack.get_visible_child_name() == "join" and keyval in (Gdk.KEY_Page_Up, Gdk.KEY_Page_Down):
                self.join_stack.set_visible_child_name("online" if keyval == Gdk.KEY_Page_Up else "local")
                return True
            return False

        # ---- main content ----

        def _build_content(self) -> None:
            content_toolbar = Adw.ToolbarView()
            self.content_title = Adw.WindowTitle(title="Join Game")
            header = Adw.HeaderBar(title_widget=self.content_title)

            logs_btn = Gtk.Button(
                icon_name="folder-open-symbolic",
                tooltip_text="Open Logs (~/.local/share/psycoopdx)",
            )
            logs_btn.connect("clicked", lambda *_: self._on_open_logs_clicked())
            header.pack_end(logs_btn)

            update_btn = Gtk.Button(
                icon_name="view-refresh-symbolic",
                tooltip_text=f"Check for Updates ({TAG_VERSION})",
            )
            update_btn.connect("clicked", lambda *_: self._check_updates_async(silent=False))
            header.pack_end(update_btn)
            content_toolbar.add_top_bar(header)

            self.update_banner = Adw.Banner(
                title="Update available", button_label="Update Now", revealed=False
            )
            self.update_banner.connect("button-clicked", self._on_install_update_clicked)
            content_toolbar.add_top_bar(self.update_banner)

            self.content_stack = Gtk.Stack(
                transition_type=Gtk.StackTransitionType.CROSSFADE,
                hhomogeneous=False,
                vhomogeneous=False,
            )
            self.content_stack.add_named(self._build_host_page(), "host")
            self.content_stack.add_named(self._build_join_page(), "join")
            self.content_stack.add_named(self._build_profile_page(), "profile")
            self.content_stack.add_named(self._build_guide_page(), "guide")

            content_toolbar.set_content(self.content_stack)
            self.split_view.set_content(
                Adw.NavigationPage(child=content_toolbar, title="Join Game")
            )

        def _wrap_clamped_page(self, body: Gtk.Box) -> Gtk.ScrolledWindow:
            clamp = Adw.Clamp(
                maximum_size=800,
                margin_top=22,
                margin_bottom=28,
                margin_start=20,
                margin_end=20,
            )
            clamp.set_child(body)
            return Gtk.ScrolledWindow(
                hscrollbar_policy=Gtk.PolicyType.NEVER,
                propagate_natural_width=False,
                propagate_natural_height=False,
                child=clamp,
            )

        # ---- PAGE 1: HOST LOBBY ----

        def _build_host_page(self) -> Gtk.Widget:
            body = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=18)

            hero = Gtk.Box(spacing=12, css_classes=["psy-hero-card"])
            hero.append(Gtk.Label(label="Host a Lobby", xalign=0, hexpand=True, css_classes=["title-2"]))

            host_cta = make_button(
                "Host & Launch",
                self._on_host_launch,
                icon="media-playback-start-symbolic",
                styles=("suggested-action", "pill"),
            )
            host_cta.set_valign(Gtk.Align.CENTER)
            hero.append(host_cta)
            body.append(hero)

            # Compact Profile Bar (edit name & character once on Your Profile!)
            profile_bar = Gtk.Box(spacing=10, css_classes=["psy-hint-box"])
            self.host_profile_avatar_slot = Gtk.Box(valign=Gtk.Align.CENTER)
            self.host_profile_avatar = Gtk.Label(
                label="R",
                valign=Gtk.Align.CENTER,
                css_classes=["psy-avatar-badge-sm", "psy-char-raz"],
            )
            self.host_profile_avatar_slot.append(self.host_profile_avatar)
            self.host_profile_lbl = Gtk.Label(label="", xalign=0, hexpand=True, css_classes=["heading"])
            edit_prof_btn = make_button(
                "Edit Profile",
                lambda: self.nav_list.select_row(self.nav_rows["profile"]),
                icon="avatar-default-symbolic",
                styles=("flat",),
            )
            edit_prof_btn.set_valign(Gtk.Align.CENTER)
            profile_bar.append(self.host_profile_avatar_slot)
            profile_bar.append(self.host_profile_lbl)
            profile_bar.append(edit_prof_btn)
            body.append(profile_bar)

            def make_wide_list_factory() -> Gtk.SignalListItemFactory:
                f = Gtk.SignalListItemFactory()

                def on_setup(_f, item):
                    lbl = Gtk.Label(xalign=0, ellipsize=Pango.EllipsizeMode.NONE)
                    lbl.set_margin_start(6)
                    lbl.set_margin_end(12)
                    item.set_child(lbl)

                def on_bind(_f, item):
                    obj = item.get_item()
                    item.get_child().set_label(obj.get_string() if obj else "")

                f.connect("setup", on_setup)
                f.connect("bind", on_bind)
                return f

            self._wide_list_factory = make_wide_list_factory()

            # Step 1: Game Mode & Rules (mode-aware!)
            lobby_group = Adw.PreferencesGroup(title=esc("Game Mode & Lobby"))
            self.host_mode_row = Adw.ComboRow(use_markup=False)
            self.host_mode_row.set_title("Game Mode")
            self.host_mode_row.set_subtitle("Shared world & progression with teammates")
            self.host_mode_row.set_list_factory(self._wide_list_factory)
            self.host_mode_row.set_model(Gtk.StringList.new([label for _, label in GAMEMODES]))
            mode_ids = [m[0] for m in GAMEMODES]
            if self.prefs.get("gamemode") in mode_ids:
                self.host_mode_row.set_selected(mode_ids.index(self.prefs["gamemode"]))
            self.host_mode_row.connect("notify::selected", lambda *_: self._on_gamemode_changed())
            lobby_group.add(self.host_mode_row)

            self.start_cat_row = Adw.ComboRow(title="Map Category")
            self.start_cat_row.set_list_factory(self._wide_list_factory)
            self.start_cat_row.set_model(Gtk.StringList.new([cat for cat, _items in START_LEVEL_CATEGORIES]))
            saved_ci, saved_li = find_level_category_and_index(self.prefs.get("start_level", "CAMA"))
            self.start_cat_row.set_selected(saved_ci)
            self.start_cat_row.connect("notify::selected", lambda *_: self._on_start_category_changed())
            lobby_group.add(self.start_cat_row)

            self.start_level_row = Adw.ComboRow(title="Starting / Arena Map")
            self.start_level_row.set_list_factory(self._wide_list_factory)
            self.start_level_row.set_model(
                Gtk.StringList.new([lbl for _c, lbl in START_LEVEL_CATEGORIES[saved_ci][1]])
            )
            self.start_level_row.set_selected(saved_li)
            self.start_level_row.connect("notify::selected", lambda *_: self._on_start_level_changed())
            lobby_group.add(self.start_level_row)

            self.host_password_row = Adw.PasswordEntryRow(title="Lobby Password (Optional)")
            lobby_group.add(self.host_password_row)

            self.dedicated_host_row = Adw.SwitchRow(
                title="Always-On Host Mode (Dedicated Lobby)",
                subtitle="Keep this lobby running persistently in the background so friends can drop in and out anytime",
                active=bool(self.prefs.get("dedicated_host", False)),
            )
            self.dedicated_host_row.connect("notify::active", self._save_prefs_from_ui)
            lobby_group.add(self.dedicated_host_row)
            self.dedicated_server_row = Adw.SwitchRow(
                title="Dedicated Server (Host Doesn't Play)",
                subtitle="This PC runs the world but has no character, so everyone who joins plays. "
                "Type host commands in the game's chat. For a headless Linux box, use psycoopdx-server.",
                active=bool(self.prefs.get("dedicated_server", False)),
            )
            self.dedicated_server_row.connect("notify::active", self._save_prefs_from_ui)
            lobby_group.add(self.dedicated_server_row)
            body.append(lobby_group)

            # Live Gamemode Preview Card
            mode_preview = Gtk.Box(
                orientation=Gtk.Orientation.VERTICAL,
                spacing=6,
                css_classes=["psy-mode-preview"],
            )
            mp_top = Gtk.Box(spacing=8)
            self.mode_preview_badge = make_pill("CO-OP CAMPAIGN", "psy-pill-accent")
            mp_top.append(self.mode_preview_badge)
            self.mode_unlock_pill = make_pill("Gated Progression")
            mp_top.append(self.mode_unlock_pill)
            mp_hint = Gtk.Label(
                label="F10 Start Round  |  F11 Switch Mode",
                xalign=1,
                hexpand=True,
                css_classes=["caption", "dim-label", "monospace"],
            )
            mp_top.append(mp_hint)
            self.mode_preview_desc = Gtk.Label(label="", xalign=0, wrap=True, css_classes=["caption"])
            mode_preview.append(mp_top)
            mode_preview.append(self.mode_preview_desc)
            body.append(mode_preview)

            # Co-op Campaign Options (shown ONLY when Co-op Campaign is selected)
            self.coop_rules_group = Adw.PreferencesGroup(
                title=esc("Co-op Campaign Settings"),
                description=esc("Co-op uses natural Psychonauts area progression and supports persistent multiplayer saves."),
            )
            self.save_slot_row = Adw.ComboRow(title="Co-op Save Slot")
            self.save_slot_row.set_list_factory(self._wide_list_factory)
            self.save_slot_row.set_model(Gtk.StringList.new([lbl for _, lbl in self._save_slot_options]))
            saved_slot = self.prefs.get("coop_save_slot", "")
            slot_ids = [s[0] for s in self._save_slot_options]
            if saved_slot in slot_ids:
                self.save_slot_row.set_selected(slot_ids.index(saved_slot))
            self.save_slot_row.connect("notify::selected", lambda *_: self._on_save_slot_changed())
            self.reset_save_btn = make_button(
                "Reset",
                self._on_reset_save_slot,
                icon="user-trash-symbolic",
                styles=("flat",),
            )
            self.reset_save_btn.set_valign(Gtk.Align.CENTER)
            self.reset_save_btn.set_tooltip_text("Reset selected Co-op save slot")
            self.save_slot_row.add_suffix(self.reset_save_btn)
            self.coop_rules_group.add(self.save_slot_row)

            self.show_story_intro_row = Adw.SwitchRow(
                title="Play Opening Story Cutscene",
                subtitle="Show Psychonauts' intro story movie before starting a new Co-op adventure",
                active=bool(self.prefs.get("show_story_intro", False)),
            )
            self.show_story_intro_row.connect("notify::active", self._save_prefs_from_ui)
            self.coop_rules_group.add(self.show_story_intro_row)

            self.keep_cutscenes_row = Adw.SwitchRow(
                title="Keep In-Game Story Cutscenes",
                subtitle="Watch story cutscenes during Co-op; leave off for faster open play",
                active=bool(self.prefs.get("keep_cutscenes", False)),
            )
            self.keep_cutscenes_row.connect("notify::active", self._save_prefs_from_ui)
            self.coop_rules_group.add(self.keep_cutscenes_row)

            self.coop_advanced_row = Adw.SwitchRow(
                title="Advanced Co-op Settings",
                subtitle="Show starting map, progression overrides, team survival, collision, difficulty, and physics",
                active=bool(self.prefs.get("coop_advanced", False)),
            )
            self.coop_advanced_row.connect("notify::active", lambda *_: self._on_gamemode_changed())
            self.coop_rules_group.add(self.coop_advanced_row)

            self.free_roam_override_row = Adw.SwitchRow(
                title=esc("Override Gated Progression (Unlock All 48 Areas & Hub Portal)"),
                subtitle=esc("Off by default so Co-op respects story area unlocks; turn on to pick any level and spawn the Hub Warp Portal"),
                active=bool(self.prefs.get("free_roam_override", False)),
            )
            self.free_roam_override_row.connect("notify::active", lambda *_: self._on_gamemode_changed())
            self.coop_rules_group.add(self.free_roam_override_row)

            self.unlock_all_powers_row = Adw.SwitchRow(
                title="Unlock All 8 PSI Powers in Co-op",
                subtitle="Off by default so powers unlock as you play (party modes always unlock all powers automatically)",
                active=bool(self.prefs.get("unlock_all_powers", False)),
            )
            self.unlock_all_powers_row.connect("notify::active", lambda *_: self._on_lobby_setting_changed())
            self.coop_rules_group.add(self.unlock_all_powers_row)

            self.unlock_all_items_row = Adw.SwitchRow(
                title=esc("Unlock All Key Items & Collective Unconscious Doors"),
                subtitle=esc("Grants Psychic Portal, Smelling Salts, Cobweb Duster, Dowsing Rod, Dream Fluff, Mental Magnet & Bacon, and unlocks all 10 Mental Doors"),
                active=bool(self.prefs.get("unlock_all_items", False)),
            )
            self.unlock_all_items_row.connect("notify::active", lambda *_: self._on_lobby_setting_changed())
            self.coop_rules_group.add(self.unlock_all_items_row)

            self.skip_intro_row = Adw.SwitchRow(
                title="Skip Title Menus on Launch",
                subtitle="Skip opening logos and title screen directly into your Co-op lobby",
                active=bool(self.prefs.get("skip_intro", True)),
            )
            self.skip_intro_row.connect("notify::active", self._save_prefs_from_ui)
            self.coop_rules_group.add(self.skip_intro_row)
            body.append(self.coop_rules_group)

            # Boss Rush Gauntlet Info Card (matches macOS/Windows)
            self.boss_rush_group = Adw.PreferencesGroup(
                title=esc("Co-op Boss Rush Gauntlet"),
                description=esc("Defeat all 7 Psychonauts bosses back-to-back with all 8 PSI powers & key items unlocked automatically."),
            )
            self.boss_rush_group.add(
                Adw.ActionRow(
                    title=esc("7-Stage Boss Sequence"),
                    subtitle=esc("Linda -> Brain Tank -> Kochamara -> Den Mother -> Jasper Rolls -> El Odio -> The Butcher"),
                )
            )
            self.boss_rush_group.set_visible(False)
            body.append(self.boss_rush_group)

            # Shared Team Survival Options (shown for both Co-op Campaign & Boss Rush)
            self.team_support_group = Adw.PreferencesGroup(
                title=esc("Team Survival & Support"),
                description=esc("Customize co-op revives and shared health orbs for Co-op Campaign and Boss Rush."),
            )
            self.coop_revive_row = Adw.SwitchRow(
                title=esc("Co-op Psychic Revive"),
                subtitle=esc("Downed players wait in stasis for 20s so teammates can walk close and revive them"),
                active=bool(self.prefs.get("coop_revive", True)),
            )
            self.coop_revive_row.connect("notify::active", lambda *_: self._on_lobby_setting_changed())
            self.team_support_group.add(self.coop_revive_row)

            self.shared_healing_row = Adw.SwitchRow(
                title=esc("Shared Co-op Healing"),
                subtitle=esc("Picking up health orbs shares +1 HP with teammates in the same map"),
                active=bool(self.prefs.get("shared_healing", True)),
            )
            self.shared_healing_row.connect("notify::active", lambda *_: self._on_lobby_setting_changed())
            self.team_support_group.add(self.shared_healing_row)
            body.append(self.team_support_group)

            # Party / Competitive Rules (shown ONLY for Hide & Seek, Tag, Hunt, KotH, Race, Infection)
            self.party_rules_group = Adw.PreferencesGroup(
                title=esc("Match Rules (All 8 PSI Powers, Key Items & All 48 Maps Unlocked)"),
                description=esc("Customize round timers, seeker count, caught-player rules, and Seeker Start Map."),
            )
            self.round_time_row = Adw.ComboRow(title="Round Length")
            self.round_time_row.set_list_factory(self._wide_list_factory)
            self.round_time_row.set_model(Gtk.StringList.new([lbl for _, lbl in ROUND_TIME_OPTIONS]))
            rt_vals = [v for v, _ in ROUND_TIME_OPTIONS]
            saved_rt = self._pref_int("round_time_sec", 180)
            self.round_time_row.set_selected(rt_vals.index(saved_rt) if saved_rt in rt_vals else 3)
            self.round_time_row.connect("notify::selected", lambda *_: self._on_lobby_setting_changed())
            self.party_rules_group.add(self.round_time_row)

            self.hide_time_row = Adw.ComboRow(title="Hiding Countdown")
            self.hide_time_row.set_list_factory(self._wide_list_factory)
            self.hide_time_row.set_model(Gtk.StringList.new([lbl for _, lbl in HIDE_TIME_OPTIONS]))
            ht_vals = [v for v, _ in HIDE_TIME_OPTIONS]
            saved_ht = self._pref_int("hide_time_sec", 20)
            self.hide_time_row.set_selected(ht_vals.index(saved_ht) if saved_ht in ht_vals else 2)
            self.hide_time_row.connect("notify::selected", lambda *_: self._on_lobby_setting_changed())
            self.party_rules_group.add(self.hide_time_row)

            self.caught_join_row = Adw.SwitchRow(
                title="Caught Players Become Seekers",
                subtitle="When on, every caught Hider joins the Seeker team to hunt remaining Hiders",
                active=bool(self.prefs.get("caught_join_seekers", True)),
            )
            self.caught_join_row.connect("notify::active", lambda *_: self._on_lobby_setting_changed())
            self.party_rules_group.add(self.caught_join_row)

            self.initial_seekers_row = Adw.ComboRow(title="Starting Seekers / Alphas")
            self.initial_seekers_row.set_list_factory(self._wide_list_factory)
            self.initial_seekers_row.set_model(Gtk.StringList.new([lbl for _, lbl in SEEKER_COUNT_OPTIONS]))
            sk_vals = [v for v, _ in SEEKER_COUNT_OPTIONS]
            saved_sk = self._pref_int("initial_seekers", 1)
            self.initial_seekers_row.set_selected(sk_vals.index(saved_sk) if saved_sk in sk_vals else 0)
            self.initial_seekers_row.connect("notify::selected", lambda *_: self._on_lobby_setting_changed())
            self.party_rules_group.add(self.initial_seekers_row)

            self.seeker_cat_row = Adw.ComboRow(title="Seeker Start Category")
            self.seeker_cat_row.set_list_factory(self._wide_list_factory)
            self.seeker_cat_row.set_model(Gtk.StringList.new([cat for cat, _items in START_LEVEL_CATEGORIES]))
            s_ci, s_li = find_level_category_and_index(self.prefs.get("seeker_start_map", "CAMA"))
            self.seeker_cat_row.set_selected(s_ci)
            self.seeker_cat_row.connect("notify::selected", lambda *_: self._on_seeker_category_changed())
            self.party_rules_group.add(self.seeker_cat_row)

            self.seeker_map_row = Adw.ComboRow(
                title="Seeker Start Map",
                subtitle="Seekers hold here during countdown (defaults to Main Hub), then warp into the Arena on release",
            )
            self.seeker_map_row.set_list_factory(self._wide_list_factory)
            self.seeker_map_row.set_model(
                Gtk.StringList.new([lbl for _c, lbl in START_LEVEL_CATEGORIES[s_ci][1]])
            )
            self.seeker_map_row.set_selected(s_li)
            self.seeker_map_row.connect("notify::selected", lambda *_: self._on_seeker_level_changed())
            self.party_rules_group.add(self.seeker_map_row)

            self.tag_shield_row = Adw.ComboRow(title="Tag-Back Shield")
            self.tag_shield_row.set_list_factory(self._wide_list_factory)
            self.tag_shield_row.set_model(Gtk.StringList.new([lbl for _, lbl in TAG_SHIELD_OPTIONS]))
            ts_vals = [v for v, _ in TAG_SHIELD_OPTIONS]
            saved_ts = self._pref_int("tag_shield_sec", 3)
            self.tag_shield_row.set_selected(ts_vals.index(saved_ts) if saved_ts in ts_vals else 1)
            self.tag_shield_row.connect("notify::selected", lambda *_: self._on_lobby_setting_changed())
            self.party_rules_group.add(self.tag_shield_row)

            self.score_goal_row = Adw.ComboRow(title="Target Score")
            self.score_goal_row.set_list_factory(self._wide_list_factory)
            self.score_goal_row.set_model(Gtk.StringList.new([lbl for _, lbl in SCORE_GOAL_OPTIONS]))
            sg_vals = [v for v, _ in SCORE_GOAL_OPTIONS]
            saved_sg = self._pref_int("score_goal", 200)
            self.score_goal_row.set_selected(sg_vals.index(saved_sg) if saved_sg in sg_vals else 2)
            self.score_goal_row.connect("notify::selected", lambda *_: self._on_lobby_setting_changed())
            self.party_rules_group.add(self.score_goal_row)
            body.append(self.party_rules_group)

            # Universal Player Interaction Rules (apply to ALL gamemodes)
            self.interact_group = Adw.PreferencesGroup(title=esc("Player Interaction"))
            self.player_collision_row = Adw.SwitchRow(
                title=esc("Player-to-Player Collision"),
                subtitle=esc("Turn on so players bump into and block each other instead of passing through"),
                active=bool(self.prefs.get("player_collision", False)),
            )
            self.player_collision_row.connect("notify::active", lambda *_: self._on_lobby_setting_changed())
            self.interact_group.add(self.player_collision_row)

            self.friendly_fire_row = Adw.SwitchRow(
                title=esc("Friendly Fire (PvP Damage & Knockback)"),
                subtitle=esc("Allow punches, Palm Bombs, and PSI Blasts to hurt and knock back other players"),
                active=bool(self.prefs.get("friendly_fire", False)),
            )
            self.friendly_fire_row.connect("notify::active", lambda *_: self._on_lobby_setting_changed())
            self.interact_group.add(self.friendly_fire_row)
            body.append(self.interact_group)

            # Enemy & Boss Difficulty + Challenge Rules (synced to all players)
            self.diff_group = Adw.PreferencesGroup(
                title=esc("Difficulty & Challenge"),
                description=esc("Scale enemy/boss difficulty and toggle hardcore challenge rules across the whole server"),
            )
            self._enemy_dmg_opts = [
                (50, "0.5x (Easy - 50%)"),
                (100, "1.0x (Normal - 100%)"),
                (150, "1.5x (Hard - 150%)"),
                (200, "2.0x (Nightmare - 200%)"),
                (300, "3.0x (Brutal - 300%)"),
                (400, "4.0x (One-Hit - 400%)"),
            ]
            self.enemy_dmg_row = Adw.ComboRow(
                use_markup=False,
                model=Gtk.StringList.new([lbl for _, lbl in self._enemy_dmg_opts]),
            )
            self.enemy_dmg_row.set_title("Enemy Damage")
            self.enemy_dmg_row.set_subtitle("Damage dealt to players by enemies and bosses")
            self.enemy_dmg_row.set_list_factory(self._wide_list_factory)
            edmg_vals = [v for v, _ in self._enemy_dmg_opts]
            saved_edmg = self._pref_int("enemy_damage_pct", 100)
            self.enemy_dmg_row.set_selected(edmg_vals.index(saved_edmg) if saved_edmg in edmg_vals else 1)
            self.enemy_dmg_row.connect("notify::selected", lambda *_: self._on_lobby_setting_changed())
            self.diff_group.add(self.enemy_dmg_row)

            self._enemy_hp_opts = [
                (50, "0.5x (Easy - 50%)"),
                (100, "1.0x (Normal - 100%)"),
                (150, "1.5x (Hard - 150%)"),
                (200, "2.0x (Co-op 2P - 200%)"),
                (300, "3.0x (Co-op 4P - 300%)"),
                (500, "5.0x (Boss Raid - 500%)"),
            ]
            self.enemy_hp_row = Adw.ComboRow(
                use_markup=False,
                model=Gtk.StringList.new([lbl for _, lbl in self._enemy_hp_opts]),
            )
            self.enemy_hp_row.set_title("Enemy & Boss Health")
            self.enemy_hp_row.set_subtitle("Higher HP scales bosses for bigger co-op parties")
            self.enemy_hp_row.set_list_factory(self._wide_list_factory)
            ehp_vals = [v for v, _ in self._enemy_hp_opts]
            saved_ehp = self._pref_int("enemy_health_pct", 100)
            self.enemy_hp_row.set_selected(ehp_vals.index(saved_ehp) if saved_ehp in ehp_vals else 1)
            self.enemy_hp_row.connect("notify::selected", lambda *_: self._on_lobby_setting_changed())
            self.diff_group.add(self.enemy_hp_row)

            self._enemy_spd_opts = [
                (75, "0.75x (Slower - 75%)"),
                (100, "1.0x (Normal - 100%)"),
                (125, "1.25x (Fast - 125%)"),
                (150, "1.5x (Turbo - 150%)"),
                (200, "2.0x (Hyper - 200%)"),
            ]
            self.enemy_spd_row = Adw.ComboRow(
                use_markup=False,
                model=Gtk.StringList.new([lbl for _, lbl in self._enemy_spd_opts]),
            )
            self.enemy_spd_row.set_title("Enemy & Boss Speed")
            self.enemy_spd_row.set_subtitle("Movement, chase, and attack speed multiplier")
            self.enemy_spd_row.set_list_factory(self._wide_list_factory)
            espd_vals = [v for v, _ in self._enemy_spd_opts]
            saved_espd = self._pref_int("enemy_speed_pct", 100)
            self.enemy_spd_row.set_selected(espd_vals.index(saved_espd) if saved_espd in espd_vals else 1)
            self.enemy_spd_row.connect("notify::selected", lambda *_: self._on_lobby_setting_changed())
            self.diff_group.add(self.enemy_spd_row)

            self.one_hit_ko_row = Adw.SwitchRow(
                title=esc("One-Hit KO Challenge"),
                subtitle=esc("Hardcore rule: any enemy or PvP hit triggers instant KO / Revive stasis (also /onehit)"),
                active=bool(self.prefs.get("one_hit_ko", False)),
            )
            self.one_hit_ko_row.connect("notify::active", lambda *_: self._on_lobby_setting_changed())
            self.diff_group.add(self.one_hit_ko_row)

            self.enemies_attack_row = Adw.SwitchRow(
                title=esc("Enemies Attack"),
                subtitle=esc("Turn OFF for Peaceful Mode so enemies never attack or hurt players (auto-OFF in Free-Roam; also /peaceful)"),
                active=bool(self.prefs.get("enemies_attack", True)),
            )
            self.enemies_attack_row.connect("notify::active", lambda *_: self._on_lobby_setting_changed())
            self.diff_group.add(self.enemies_attack_row)

            self.attack_passive_animals_row = Adw.SwitchRow(
                title=esc("Attack Passive Animals"),
                subtitle=esc("Allow attacking non-aggressive wildlife like squirrels, birds, crows, bunnies & fish (OFF = cannot harm them; also /passiveanimals)"),
                active=bool(self.prefs.get("attack_passive_animals", True)),
            )
            self.attack_passive_animals_row.connect("notify::active", lambda *_: self._on_lobby_setting_changed())
            self.diff_group.add(self.attack_passive_animals_row)

            self.peaceful_aggressive_animals_row = Adw.SwitchRow(
                title=esc("Peaceful Aggressive Animals"),
                subtitle=esc("Aggressive wildlife (bears, cougars, rats, etc.) will not attack players and cannot be attacked (also /peacefulanimals)"),
                active=bool(self.prefs.get("peaceful_aggressive_animals", False)),
            )
            self.peaceful_aggressive_animals_row.connect("notify::active", lambda *_: self._on_lobby_setting_changed())
            self.diff_group.add(self.peaceful_aggressive_animals_row)
            body.append(self.diff_group)

            # Server-Wide Physics Modifiers (Gravity, Player Speed & Character Scale)
            self.phys_group = Adw.PreferencesGroup(
                title=esc("Physics Modifiers"),
                description=esc("Customize gravity, movement speed, and character scale for everyone in the lobby"),
            )
            self._gravity_opts = [
                (50, "50% (Moon Gravity)"),
                (75, "75% (Low Gravity)"),
                (100, "100% (Normal Gravity)"),
                (150, "150% (Heavy Gravity)"),
            ]
            self.gravity_row = Adw.ComboRow(
                use_markup=False,
                model=Gtk.StringList.new([lbl for _, lbl in self._gravity_opts]),
            )
            self.gravity_row.set_title("Server Gravity")
            self.gravity_row.set_subtitle("Adjust jump hangtime and falling speed (also /moon and /gravity)")
            self.gravity_row.set_list_factory(self._wide_list_factory)
            grav_vals = [v for v, _ in self._gravity_opts]
            saved_grav = self._pref_int("gravity_pct", 100)
            self.gravity_row.set_selected(grav_vals.index(saved_grav) if saved_grav in grav_vals else 2)
            self.gravity_row.connect("notify::selected", lambda *_: self._on_lobby_setting_changed())
            self.phys_group.add(self.gravity_row)

            self._player_spd_opts = [
                (75, "75% (Slow)"),
                (100, "100% (Normal Speed)"),
                (125, "125% (Fast)"),
                (150, "150% (Turbo Speed)"),
                (200, "200% (Hyper Speed)"),
            ]
            self.player_spd_row = Adw.ComboRow(
                use_markup=False,
                model=Gtk.StringList.new([lbl for _, lbl in self._player_spd_opts]),
            )
            self.player_spd_row.set_title("Player Speed")
            self.player_spd_row.set_subtitle("Scale movement, levitation ball, and grind speed (also /turbo and /speed)")
            self.player_spd_row.set_list_factory(self._wide_list_factory)
            pspd_vals = [v for v, _ in self._player_spd_opts]
            saved_pspd = self._pref_int("player_speed_pct", 100)
            self.player_spd_row.set_selected(pspd_vals.index(saved_pspd) if saved_pspd in pspd_vals else 1)
            self.player_spd_row.connect("notify::selected", lambda *_: self._on_lobby_setting_changed())
            self.phys_group.add(self.player_spd_row)

            self._player_scale_opts = [
                (55, "55% (Tiny Mode)"),
                (75, "75% (Small)"),
                (100, "100% (Normal Size)"),
                (135, "135% (Big)"),
                (165, "165% (Giant Mode)"),
            ]
            self.player_scale_row = Adw.ComboRow(
                use_markup=False,
                model=Gtk.StringList.new([lbl for _, lbl in self._player_scale_opts]),
            )
            self.player_scale_row.set_title("Character Scale")
            self.player_scale_row.set_subtitle("Scale all player characters tiny or giant (also /scale, /tiny, /giant)")
            self.player_scale_row.set_list_factory(self._wide_list_factory)
            pscl_vals = [v for v, _ in self._player_scale_opts]
            saved_pscl = self._pref_int("player_scale_pct", 100)
            self.player_scale_row.set_selected(pscl_vals.index(saved_pscl) if saved_pscl in pscl_vals else 2)
            self.player_scale_row.connect("notify::selected", lambda *_: self._on_lobby_setting_changed())
            self.phys_group.add(self.player_scale_row)
            body.append(self.phys_group)

            # Step 2: Simple 2-Way Connection Selector (Online (PsyNet) vs LAN / Direct IP)
            conn_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
            conn_box.append(Gtk.Label(label="How Friends Join", xalign=0, css_classes=["heading"]))

            mode_bar = Gtk.Box(homogeneous=True, css_classes=["linked", "psy-mode-switcher"])
            self._host_mode_btns: dict[str, Gtk.ToggleButton] = {}
            first_btn: Gtk.ToggleButton | None = None
            for key, lbl in (
                ("relay", "Online (PsyNet)"),
                ("lan", "LAN / Direct IP"),
            ):
                btn = Gtk.ToggleButton(label=lbl)
                if first_btn is None:
                    first_btn = btn
                else:
                    btn.set_group(first_btn)
                btn.connect("toggled", lambda b, k=key: self._on_host_conn_toggled(b, k))
                self._host_mode_btns[key] = btn
                mode_bar.append(btn)
            conn_box.append(mode_bar)

            hint_wrap = Gtk.Box(css_classes=["psy-hint-box"])
            self.host_conn_hint_lbl = Gtk.Label(
                label="", xalign=0, wrap=True, hexpand=True, css_classes=["caption", "dim-label"]
            )
            hint_wrap.append(self.host_conn_hint_lbl)
            conn_box.append(hint_wrap)
            body.append(conn_box)

            # Dynamic Share Card
            invite_card = Gtk.Box(spacing=12, css_classes=["psy-invite-card"])
            inv_left = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=2, hexpand=True)
            self.invite_caption_lbl = Gtk.Label(
                label="SHAREABLE INVITE CODE",
                xalign=0,
                css_classes=["caption-heading", "dim-label"],
            )
            self.invite_code_lbl = Gtk.Label(
                label="Calculating...", xalign=0, selectable=True, css_classes=["psy-invite-code"]
            )
            self.invite_addr_lbl = Gtk.Label(
                label="", xalign=0, wrap=True, css_classes=["caption", "dim-label"]
            )
            inv_left.append(self.invite_caption_lbl)
            inv_left.append(self.invite_code_lbl)
            inv_left.append(self.invite_addr_lbl)
            invite_card.append(inv_left)

            self.copy_share_btn = make_button(
                "Copy Invite", self._on_copy_invite, icon="edit-copy-symbolic", styles=("pill",)
            )
            self.copy_share_btn.set_valign(Gtk.Align.CENTER)
            invite_card.append(self.copy_share_btn)
            body.append(invite_card)

            # Online Settings (shown ONLY when "Online (PsyNet)" is selected)
            self.host_online_group = Adw.PreferencesGroup(
                title=esc("Online (PsyNet)"),
                description=esc("Share your Room Code or Invite with friends, or list your lobby in the Online Browser."),
            )
            saved_room = (self.prefs.get("room_code", "") or "").strip() or generate_room_code()
            self.host_room_row = Adw.EntryRow(title="Room Code", text=saved_room)
            self.host_room_row.connect("changed", self._on_host_room_changed)
            gen_room_btn = make_button(
                "Random", self._on_generate_room_code, icon="view-refresh-symbolic", styles=("flat",)
            )
            gen_room_btn.set_valign(Gtk.Align.CENTER)
            gen_room_btn.set_tooltip_text("Generate a random Room Code")
            self.host_room_row.add_suffix(gen_room_btn)
            self.host_online_group.add(self.host_room_row)

            self.host_public_row = Adw.SwitchRow(
                title="List Publicly in Online Browser",
                subtitle="Turn off for an unlisted private room (friends join with your Room Code or Invite)",
            )
            self.host_public_row.set_active(bool(self.prefs.get("public_listing", True)))
            self.host_public_row.connect("notify::active", self._on_host_public_changed)
            self.host_online_group.add(self.host_public_row)

            self.host_server_name_row = Adw.EntryRow(
                title="Lobby Name (Optional)",
                text=self.prefs.get("server_name", ""),
            )
            self.host_server_name_row.connect("changed", self._save_prefs_from_ui)
            self.host_online_group.add(self.host_server_name_row)

            # Advanced: Custom Server & Local Relay (collapsed by default)
            self.host_adv_expander = Adw.ExpanderRow(
                title=esc("Advanced: Custom Server & Local Relay"),
                subtitle=esc("Use a different PsyNet server, test latency, or run a local relay"),
                expanded=bool(self.prefs.get("relay_server", "")),
            )
            self.host_adv_expander.connect("notify::expanded", lambda *_: self._on_adv_expander_toggled("host"))
            self.host_relay_row = Adw.EntryRow(
                title="Custom PsyNet Server (host:port)",
                text=self.prefs.get("relay_server", ""),
            )
            self.host_relay_row.connect("changed", self._on_host_relay_changed)
            self.host_relay_row.connect("entry-activated", self._on_test_host_relay)
            self.test_host_relay_btn = make_button(
                "Test / Ping",
                self._on_test_host_relay,
                icon="network-transmit-receive-symbolic",
                styles=("flat",),
            )
            self.test_host_relay_btn.set_valign(Gtk.Align.CENTER)
            self.host_relay_row.add_suffix(self.test_host_relay_btn)
            host_default_btn = make_button("Use Default", self._on_use_default_relay, styles=("flat",))
            host_default_btn.set_valign(Gtk.Align.CENTER)
            host_default_btn.set_tooltip_text("Clear the custom server and go back to the default one")
            self.host_relay_row.add_suffix(host_default_btn)
            self.host_adv_expander.add_row(self.host_relay_row)

            self.host_recent_relays_row = Adw.ActionRow(title=esc("Recent Relays"))
            self.host_recent_relays_flow = Gtk.FlowBox(
                selection_mode=Gtk.SelectionMode.NONE,
                row_spacing=4,
                column_spacing=6,
                max_children_per_line=4,
                homogeneous=False,
            )
            self.host_recent_relays_flow.set_valign(Gtk.Align.CENTER)
            self.host_recent_relays_row.add_suffix(self.host_recent_relays_flow)
            self.host_recent_relays_row.set_visible(False)
            self.host_adv_expander.add_row(self.host_recent_relays_row)

            self.host_relay_status_row = Adw.ActionRow(
                title=esc("Server Status"),
                subtitle=esc("Using auto-discovered PsyNet directory, or enter a custom host:port above."),
            )
            self.host_relay_status_pill = make_pill("Not Configured")
            self.host_relay_status_pill.set_valign(Gtk.Align.CENTER)
            self.host_relay_status_row.add_suffix(self.host_relay_status_pill)
            self.host_adv_expander.add_row(self.host_relay_status_row)

            self.host_relay_help_row = Adw.ActionRow(
                title=esc("Local or Dedicated Relay Server"),
                subtitle=esc("Start a local relay on UDP 27779 (LAN/testing or forwarded port), or run Docker Compose on a VPS."),
            )
            self.host_local_relay_btn = make_button(
                "Start Local Relay",
                self._on_toggle_local_relay,
                icon="media-playback-start-symbolic",
                styles=("suggested-action",),
            )
            self.host_local_relay_btn.set_valign(Gtk.Align.CENTER)
            self.host_relay_help_row.add_suffix(self.host_local_relay_btn)
            copy_cmd_btn = make_button(
                "Copy Command", self._on_copy_relay_command, icon="edit-copy-symbolic", styles=("flat",)
            )
            copy_cmd_btn.set_valign(Gtk.Align.CENTER)
            self.host_relay_help_row.add_suffix(copy_cmd_btn)
            self.host_adv_expander.add_row(self.host_relay_help_row)

            self.host_online_group.add(self.host_adv_expander)
            body.append(self.host_online_group)

            # Hidden-by-default advanced UDP port row kept cleanly in LAN settings
            self.lan_port_group = Adw.PreferencesGroup()
            self.host_port_row = Adw.EntryRow(
                title="Local UDP Game Port", text=str(self.prefs.get("port", 27777))
            )
            self.host_port_row.connect("changed", self._on_port_changed)
            self.lan_port_group.add(self.host_port_row)
            body.append(self.lan_port_group)
            body.reorder_child_after(conn_box, profile_bar)
            body.reorder_child_after(invite_card, conn_box)
            body.reorder_child_after(self.host_online_group, lobby_group)
            body.reorder_child_after(self.lan_port_group, self.host_online_group)

            return self._wrap_clamped_page(body)

        # ---- PAGE 2: JOIN LOBBY ----

        def _build_join_page(self) -> Gtk.Widget:
            body = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=18)

            # Compact Profile Bar (no duplicated name/character fields!)
            jprof_bar = Gtk.Box(spacing=10, css_classes=["psy-hint-box"])
            self.join_profile_avatar_slot = Gtk.Box(valign=Gtk.Align.CENTER)
            self.join_profile_avatar = Gtk.Label(
                label="R",
                valign=Gtk.Align.CENTER,
                css_classes=["psy-avatar-badge-sm", "psy-char-raz"],
            )
            self.join_profile_avatar_slot.append(self.join_profile_avatar)
            self.join_profile_lbl = Gtk.Label(label="", xalign=0, hexpand=True, css_classes=["heading"])
            jedit_btn = make_button(
                "Edit Profile",
                lambda: self.nav_list.select_row(self.nav_rows["profile"]),
                icon="avatar-default-symbolic",
                styles=("flat",),
            )
            jedit_btn.set_valign(Gtk.Align.CENTER)
            jprof_bar.append(self.join_profile_avatar_slot)
            jprof_bar.append(self.join_profile_lbl)
            jprof_bar.append(jedit_btn)
            body.append(jprof_bar)

            self.join_stack = Gtk.Stack()
            online = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12)
            local = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12)
            self.join_stack.add_titled(online, "online", "Online")
            self.join_stack.add_titled(local, "local", "Local")
            self.join_stack.set_hhomogeneous(False)
            self.join_stack.set_vhomogeneous(False)
            switcher = Gtk.StackSwitcher(stack=self.join_stack, halign=Gtk.Align.START)
            body.append(switcher)

            self.direct_group = Adw.PreferencesGroup(
                title=esc("Join with an invite"),
            )
            self.join_code_row = Adw.EntryRow(title="Room code or invite", text="")
            self.join_code_row.connect("changed", lambda *_: self._refresh_join_code_classification())
            self.join_code_row.connect("entry-activated", self._on_join_launch)
            paste_btn = Gtk.Button(
                icon_name="edit-paste-symbolic",
                valign=Gtk.Align.CENTER,
                tooltip_text="Paste from Clipboard",
                css_classes=["flat"],
            )
            paste_btn.connect("clicked", lambda *_: self._paste_join_code())
            self.join_code_row.add_suffix(paste_btn)
            self.direct_group.add(self.join_code_row)

            join_button = make_button("Join & Launch", self._on_join_launch, styles=("suggested-action",))
            join_button.set_valign(Gtk.Align.CENTER)
            self.join_code_row.add_suffix(join_button)

            self.join_detect_row = Adw.ActionRow(title="Connection Target", visible=False)
            self.join_detect_pill = make_pill("Waiting")
            self.join_detect_row.add_suffix(self.join_detect_pill)
            self.join_detect_row.set_visible(False)
            self.direct_group.add(self.join_detect_row)
            password_options = Adw.ExpanderRow(title="Lobby Password", expanded=False)
            self.join_password_row = Adw.PasswordEntryRow(title="Password")
            self.join_password_row.connect("entry-activated", self._on_join_launch)
            password_options.add_row(self.join_password_row)
            self.direct_group.add(password_options)
            body.append(self.direct_group)

            self.join_stack.connect("notify::visible-child-name", self._on_join_tab_changed)
            body.append(self.join_stack)

            # Section 1: Public Online Lobbies (Online Browser - SM64CoopDX style)
            self._online_rows: list[Gtk.Widget] = []
            self.online_group = Adw.PreferencesGroup(
                title=esc("Public Online Lobbies"),
            )
            self.online_search_row = Adw.EntryRow(title="Filter Public Lobbies (name, host, world, mode)")
            self.online_search_row.connect("changed", lambda *_: self._render_filtered_online_lobbies())
            self.refresh_online_btn = make_button(
                "Refresh",
                self._on_refresh_online_lobbies,
                icon="view-refresh-symbolic",
                styles=("suggested-action", "pill"),
            )
            self.refresh_online_btn.set_valign(Gtk.Align.CENTER)
            self.online_search_row.add_suffix(self.refresh_online_btn)
            self.online_group.add(self.online_search_row)

            self.online_empty_row = Adw.ActionRow(
                title=esc("Loading public online lobbies..."),
                subtitle=esc("Connecting to the PsyNet 2 directory. Click Refresh anytime or enter a Room Code below."),
            )
            self.online_group.add(self.online_empty_row)
            online.append(self.online_group)
            self.online_results_group = Adw.PreferencesGroup()
            self.online_results_scroll = Gtk.ScrolledWindow(
                child=self.online_results_group,
                hscrollbar_policy=Gtk.PolicyType.NEVER,
                vscrollbar_policy=Gtk.PolicyType.AUTOMATIC,
                propagate_natural_height=True,
                max_content_height=340,
                visible=False,
            )
            online.append(self.online_results_scroll)

            self.lan_group = Adw.PreferencesGroup(title="Local Network Lobbies")
            self.lan_empty_row = Adw.ActionRow(
                title="Looking for games on your local network.",
                subtitle=esc("Ask the host to select Host & Launch on the same Wi-Fi or Ethernet network."),
            )
            self.join_status_pill = make_pill("Listening")
            self.join_status_pill.set_valign(Gtk.Align.CENTER)
            self.lan_empty_row.add_suffix(self.join_status_pill)
            self.lan_group.add(self.lan_empty_row)
            local.append(Gtk.ScrolledWindow(
                child=self.lan_group,
                hscrollbar_policy=Gtk.PolicyType.NEVER,
                propagate_natural_height=True,
                max_content_height=340,
            ))

            # Section 4: Advanced: Custom Server & Local Relay (collapsed by default)
            self.join_adv_group = Adw.PreferencesGroup()
            self.join_adv_expander = Adw.ExpanderRow(
                title=esc("Advanced: Custom Server & Local Relay"),
                subtitle=esc("Use a different PsyNet server, test latency, or run a local relay"),
                expanded=bool(self.prefs.get("relay_server", "")),
            )
            self.join_adv_expander.connect("notify::expanded", lambda *_: self._on_adv_expander_toggled("join"))
            self.join_relay_row = Adw.EntryRow(
                title="Custom PsyNet Server (host:port)",
                text=self.prefs.get("relay_server", ""),
            )
            self.join_relay_row.connect("changed", self._on_join_relay_changed)
            self.join_relay_row.connect("entry-activated", self._on_refresh_online_lobbies)
            self.test_join_relay_btn = make_button(
                "Test / Ping",
                self._on_test_join_relay,
                icon="network-transmit-receive-symbolic",
                styles=("flat",),
            )
            self.test_join_relay_btn.set_valign(Gtk.Align.CENTER)
            self.join_relay_row.add_suffix(self.test_join_relay_btn)
            join_default_btn = make_button("Use Default", self._on_use_default_relay, styles=("flat",))
            join_default_btn.set_valign(Gtk.Align.CENTER)
            join_default_btn.set_tooltip_text("Clear the custom server and go back to the default one")
            self.join_relay_row.add_suffix(join_default_btn)
            self.join_adv_expander.add_row(self.join_relay_row)

            self.online_status_row = Adw.ActionRow(
                title=esc("Relay Status"),
                subtitle=esc("Using auto-discovered PsyNet directory, or enter a custom host:port above."),
            )
            self.online_status_pill = make_pill("Connecting...")
            self.online_status_pill.set_valign(Gtk.Align.CENTER)
            self.online_status_row.add_suffix(self.online_status_pill)
            self.join_adv_expander.add_row(self.online_status_row)

            self.join_recent_relays_row = Adw.ActionRow(title=esc("Recent Relays"))
            self.join_recent_relays_flow = Gtk.FlowBox(
                selection_mode=Gtk.SelectionMode.NONE,
                row_spacing=4,
                column_spacing=6,
                max_children_per_line=4,
                homogeneous=False,
            )
            self.join_recent_relays_flow.set_valign(Gtk.Align.CENTER)
            self.join_recent_relays_row.add_suffix(self.join_recent_relays_flow)
            self.join_recent_relays_row.set_visible(False)
            self.join_adv_expander.add_row(self.join_recent_relays_row)

            self.join_local_relay_row = Adw.ActionRow(
                title=esc("Local or Dedicated Relay Server"),
                subtitle=esc("Start a local relay on UDP 27779 (LAN/testing or forwarded port), or run Docker Compose on a VPS."),
            )
            self.join_local_relay_btn = make_button(
                "Start Local Relay",
                self._on_toggle_local_relay,
                icon="media-playback-start-symbolic",
                styles=("suggested-action",),
            )
            self.join_local_relay_btn.set_valign(Gtk.Align.CENTER)
            self.join_local_relay_row.add_suffix(self.join_local_relay_btn)
            join_copy_cmd_btn = make_button(
                "Copy Command", self._on_copy_relay_command, icon="edit-copy-symbolic", styles=("flat",)
            )
            join_copy_cmd_btn.set_valign(Gtk.Align.CENTER)
            self.join_local_relay_row.add_suffix(join_copy_cmd_btn)
            self.join_adv_expander.add_row(self.join_local_relay_row)

            self.join_adv_group.add(self.join_adv_expander)
            online.append(self.join_adv_group)

            return self._wrap_clamped_page(body)

        def _on_join_tab_changed(self, *_args) -> None:
            local = self.join_stack.get_visible_child_name() == "local"
            self.join_code_row.set_title("Invite or IP address" if local else "Room code or invite")
            if self.content_stack.get_visible_child_name() == "join":
                self.set_title(f"{APP_NAME} / Join Game / {'Local' if local else 'Online'}")

        # ---- PAGE 3: YOUR PROFILE (Single place for Name, Character, and Game Folder) ----

        def _build_profile_page(self) -> Gtk.Widget:
            body = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=18)

            ident_group = Adw.PreferencesGroup(title=esc("Player Identity & Installation"))
            default_name = self.prefs.get("player_name") or self.prefs.get("host_name")
            if not default_name:
                default_name = random.choice(CHARACTER_DETAILS)[1]
                self.prefs["player_name"] = default_name
                save_launcher_prefs(self.prefs)
            self.profile_name_row = Adw.EntryRow(title="Display Name", text=default_name)
            self.profile_name_row.connect("changed", self._on_profile_name_changed)
            ident_group.add(self.profile_name_row)
            self.relay_only_row = Adw.SwitchRow(
                title="Keep my IP private from other players",
                subtitle="Skip direct connections to keep your network addresses private from other players.",
            )
            self.relay_only_row.set_active(bool(self.prefs.get("relay_only", True)))
            self.relay_only_row.connect("notify::active", self._save_prefs_from_ui)
            ident_group.add(self.relay_only_row)

            self.dir_row = Adw.EntryRow(title="Psychonauts Game Folder", text=str(self.game_dir))
            self.dir_row.connect("changed", lambda *_: self._refresh_game_install_status())
            browse_btn = Gtk.Button(
                icon_name="folder-open-symbolic",
                valign=Gtk.Align.CENTER,
                tooltip_text="Browse for Psychonauts Directory",
                css_classes=["flat"],
            )
            browse_btn.connect("clicked", lambda *_: self._pick_game_dir())
            self.dir_row.add_suffix(browse_btn)
            ident_group.add(self.dir_row)
            body.append(ident_group)

            hud_group = Adw.PreferencesGroup(title=esc("In-Game HUD Preferences"))
            self.show_radar_row = Adw.SwitchRow(
                title=esc("Psychic Compass Radar"),
                subtitle=esc("Show circular teammate and objective radar in the corner (also /radar on|off)"),
                active=bool(self.prefs.get("show_radar", True)),
            )
            self.show_radar_row.connect("notify::active", lambda *_: self._save_prefs_from_ui())
            hud_group.add(self.show_radar_row)
            self.compact_hud_row = Adw.SwitchRow(
                title=esc("Compact HUD Layout"),
                subtitle=esc("Hide the bottom hotkey strip and trim the status pill (also /compacthud on|off)"),
                active=bool(self.prefs.get("compact_hud", False)),
            )
            self.compact_hud_row.connect("notify::active", lambda *_: self._save_prefs_from_ui())
            hud_group.add(self.compact_hud_row)
            body.append(hud_group)

            char_hdr = Gtk.Box(spacing=10)
            char_hdr.append(
                Gtk.Label(
                    label=f"Playable Characters ({len(CHARACTER_DETAILS)})",
                    xalign=0,
                    hexpand=True,
                    css_classes=["heading"],
                )
            )
            self.char_match_pill = make_pill(f"{len(CHARACTER_DETAILS)} of {len(CHARACTER_DETAILS)}")
            self.char_match_pill.set_valign(Gtk.Align.CENTER)
            self.char_match_pill.set_visible(False)
            char_hdr.append(self.char_match_pill)
            rand_char_btn = Gtk.Button(label="Surprise Me", css_classes=["pill"])
            rand_char_btn.connect("clicked", lambda *_: self._pick_random_character())
            char_hdr.append(rand_char_btn)
            body.append(char_hdr)

            self.char_search_entry = Gtk.SearchEntry(
                placeholder_text=f"Search by name or role"
            )
            self.char_search_entry.connect("search-changed", lambda *_: self._filter_character_cards())
            body.append(self.char_search_entry)

            self._char_portrait_size = max(36, min(96, int(self.prefs.get("char_portrait_size", 48) or 48)))
            size_row = Gtk.Box(spacing=10)
            size_row.append(Gtk.Label(label="Portrait Size", xalign=0, css_classes=["caption", "dim-label"]))
            self.char_size_scale = Gtk.Scale.new_with_range(Gtk.Orientation.HORIZONTAL, 36, 96, 4)
            self.char_size_scale.set_draw_value(False)
            self.char_size_scale.set_hexpand(True)
            self.char_size_scale.set_value(self._char_portrait_size)
            self.char_size_scale.connect("value-changed", self._on_char_portrait_size_changed)
            size_row.append(self.char_size_scale)
            self.char_size_lbl = make_pill(f"{self._char_portrait_size} px")
            self.char_size_lbl.set_valign(Gtk.Align.CENTER)
            size_row.append(self.char_size_lbl)
            body.append(size_row)

            self._char_flow = Gtk.FlowBox(
                selection_mode=Gtk.SelectionMode.NONE,
                row_spacing=12,
                column_spacing=12,
                homogeneous=True,
                min_children_per_line=2,
                max_children_per_line=4 if self._char_portrait_size <= 42 else (3 if self._char_portrait_size < 76 else 2),
                css_classes=["psy-flow"],
            )
            self._char_flow_meta: dict[str, tuple[Gtk.FlowBoxChild, str]] = {}
            self._char_card_boxes: dict[str, Gtk.Box] = {}

            for cid, display_name, role, _uses_raz_rig, _hex in CHARACTER_DETAILS:
                card = Gtk.Box(
                    orientation=Gtk.Orientation.VERTICAL if self._char_portrait_size >= 64 else Gtk.Orientation.HORIZONTAL,
                    spacing=10,
                    css_classes=["psy-card"],
                )
                self._char_card_boxes[cid] = card
                av_slot = Gtk.Box(valign=Gtk.Align.CENTER, halign=Gtk.Align.CENTER)
                cached_p = portrait_path_for(cid)
                if cached_p is not None:
                    self._char_portraits[cid] = cached_p
                    av_slot.append(self._make_portrait_widget(cached_p, self._char_portrait_size, display_name[0].upper(), cid))
                else:
                    badge = Gtk.Label(
                        label=display_name[0].upper(),
                        valign=Gtk.Align.CENTER,
                        css_classes=["psy-avatar-badge", f"psy-char-{cid}"],
                    )
                    badge.set_size_request(self._char_portrait_size, self._char_portrait_size)
                    av_slot.append(badge)
                self._char_avatar_slots[cid] = av_slot
                card.append(av_slot)

                meta = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=3, hexpand=True, valign=Gtk.Align.CENTER)
                name_lbl = Gtk.Label(
                    label=display_name,
                    xalign=0,
                    ellipsize=Pango.EllipsizeMode.END,
                    css_classes=["heading"],
                )
                role_lbl = Gtk.Label(
                    label=role,
                    xalign=0,
                    ellipsize=Pango.EllipsizeMode.END,
                    css_classes=["caption", "dim-label"],
                )
                meta.append(name_lbl)
                meta.append(role_lbl)
                card.append(meta)

                check_ic = Gtk.Image.new_from_icon_name("emblem-ok-symbolic")
                check_ic.set_valign(Gtk.Align.START)
                check_ic.add_css_class("psy-card-check")
                card.append(check_ic)

                btn = Gtk.Button(child=card, css_classes=["flat", "psy-card-btn"])
                btn.set_tooltip_text(f"{display_name} - {role}")
                btn.connect("clicked", lambda _b, c=cid, dn=display_name: self._on_char_card_clicked(c, dn))
                self._char_buttons[cid] = btn
                fbc = Gtk.FlowBoxChild(child=btn)
                self._char_flow.append(fbc)
                self._char_flow_meta[cid] = (fbc, f"{cid} {display_name} {role}".lower())

            body.append(self._char_flow)

            self.char_empty_box = Gtk.Box(spacing=12, css_classes=["psy-hint-box"])
            self.char_empty_lbl = Gtk.Label(label="No matching characters found.", xalign=0, hexpand=True, css_classes=["dim-label"])
            clear_char_btn = make_button("Clear Search", lambda: self.char_search_entry.set_text(""), styles=("pill",))
            clear_char_btn.set_valign(Gtk.Align.CENTER)
            self.char_empty_box.append(self.char_empty_lbl)
            self.char_empty_box.append(clear_char_btn)
            self.char_empty_box.set_visible(False)
            body.append(self.char_empty_box)
            self._start_portrait_extraction_async()
            return self._wrap_clamped_page(body)

        def _make_portrait_widget(self, png_path: Path, size: int, fallback_initial: str, cid: str) -> Gtk.Widget:
            try:
                tex = Gdk.Texture.new_from_filename(str(png_path))
                img = Gtk.Image.new_from_paintable(tex)
                img.set_pixel_size(size)
                img.set_size_request(size, size)
                img.set_valign(Gtk.Align.CENTER)
                img.add_css_class("psy-portrait-circle")
                return img
            except Exception:
                cls = "psy-avatar-badge-sm" if size <= 32 else "psy-avatar-badge"
                return Gtk.Label(
                    label=fallback_initial,
                    valign=Gtk.Align.CENTER,
                    css_classes=[cls, f"psy-char-{cid}"],
                )

        def _start_portrait_extraction_async(self) -> None:
            gdir = self.game_dir
            def worker():
                extracted = extract_character_portraits(gdir)
                if extracted:
                    GLib.idle_add(self._apply_extracted_portraits, extracted)
            threading.Thread(target=worker, daemon=True).start()

        def _apply_extracted_portraits(self, portraits: dict[str, Path]) -> bool:
            self._char_portraits.update(portraits)
            by_id = {c[0]: c[1] for c in CHARACTER_DETAILS}
            for cid, ppath in portraits.items():
                slot = self._char_avatar_slots.get(cid)
                if slot is None:
                    continue
                while True:
                    ch = slot.get_first_child()
                    if ch is None:
                        break
                    slot.remove(ch)
                dn = by_id.get(cid, cid)
                slot.append(self._make_portrait_widget(ppath, getattr(self, "_char_portrait_size", 48), dn[0].upper(), cid))
            self._refresh_profile_summary_pills()
            return False

        def _on_char_portrait_size_changed(self, scale: Gtk.Scale) -> None:
            sz = max(36, min(96, int(round(scale.get_value() / 4.0) * 4)))
            if sz == getattr(self, "_char_portrait_size", 48):
                return
            self._char_portrait_size = sz
            self.prefs["char_portrait_size"] = sz
            if hasattr(self, "char_size_lbl"):
                self.char_size_lbl.set_label(f"{sz} px")
            if hasattr(self, "_char_flow"):
                self._char_flow.set_max_children_per_line(4 if sz <= 42 else (3 if sz < 76 else 2))
            orient = Gtk.Orientation.VERTICAL if sz >= 64 else Gtk.Orientation.HORIZONTAL
            for cid, card in getattr(self, "_char_card_boxes", {}).items():
                card.set_orientation(orient)
                slot = self._char_avatar_slots.get(cid)
                if slot is not None:
                    child = slot.get_first_child()
                    if isinstance(child, Gtk.Image):
                        child.set_pixel_size(sz)
                        child.set_size_request(sz, sz)
                    elif child is not None:
                        child.set_size_request(sz, sz)
            self._save_prefs_from_ui()

        def _filter_character_cards(self) -> None:
            q = self.char_search_entry.get_text().strip().lower() if hasattr(self, "char_search_entry") else ""
            shown = 0
            total = len(self._char_flow_meta)
            for _cid, (fbc, hay) in self._char_flow_meta.items():
                vis = (not q) or (q in hay)
                fbc.set_visible(vis)
                if vis:
                    shown += 1
            if hasattr(self, "char_match_pill"):
                self.char_match_pill.set_visible(bool(q))
                self.char_match_pill.set_label(f"{shown} of {total}")
            if hasattr(self, "char_empty_box"):
                self.char_empty_box.set_visible(shown == 0)
                if shown == 0:
                    self.char_empty_lbl.set_label(f"No characters match '{q}'.")

        def _pick_random_character(self) -> None:
            choices = [c for c in CHARACTER_DETAILS if c[0] != self._selected_char_id] or list(CHARACTER_DETAILS)
            cid, display_name, _role, _raz, _hex = random.choice(choices)
            if hasattr(self, "char_search_entry") and self.char_search_entry.get_text().strip():
                self.char_search_entry.set_text("")
            self._on_char_card_clicked(cid, display_name)

        # ---- PAGE 4: CONTROLS & GUIDE ----

        def _build_guide_page(self) -> Gtk.Widget:
            body = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=18)

            hotkeys_group = Adw.PreferencesGroup(
                title="In-Game Multiplayer Hotkeys",
                description="Works live in-world across Linux, macOS, and Windows.",
            )
            for key_text, title, sub in [
                ("F2", "Interactive Quick-Action Menu & Character Browser", f"Open the in-game menu to browse all {len(CHARACTER_DETAILS)} characters, drop portals, or adjust rules."),
                ("F3 / /", "In-Game Chat & Slash-Command Console", "Type live chat or commands (/char, /char random, /warp, /mode, /invite, /help) with TAB autocomplete."),
                ("B", "Emote Wheel", "Point with the mouse and click, or use the arrow keys and Enter. Your character stays still until you pick."),
                ("F4", "Quick Emote & Co-op Psychic Rally", "Send a callout and restore 2 health to nearby teammates in Co-op."),
                ("F5", "Drop Psychic Waypoint Ping", "Place a floating 3D Thought Bubble beacon + pulsing radar marker for teammates."),
                ("F6", "Cycle Playable Character (2.5s Cooldown)", f"Switch characters during a game."),
                ("F7", "Teleport / Warp to Teammate", "Cycle through connected teammates, warping to their level or beside them."),
                ("F8", "Summon All Players (Host)", "Bring every connected teammate into your current level."),
                ("TAB / F9", "Centered Roster, Ping & Scores Modal", "Hold TAB or press F9 to open the centered live player list, RTT ping (ms), scores, and roles."),
                ("F10", "Start / Restart Round (Host)", "Start or restart the active competitive round (Hide & Seek, Tag, Hunt, KotH, Race, Infection, Boss Rush, Crown, Lava, Freeze Tag, Hot Potato, Bounty Hunt, Battle Royale)."),
                ("F11", "Switch Gamemode Live (Host)", "Cycle across all 15 gameplay modes live without restarting the game."),
                ("F12", "Leave Multiplayer (2x Press)", "Press F12 twice within 5s to cleanly disconnect and return to Main Menu."),
            ]:
                row = Adw.ActionRow(title=esc(title), subtitle=esc(sub))
                kbd = Gtk.Label(label=key_text, valign=Gtk.Align.CENTER, css_classes=["psy-kbd"])
                row.add_suffix(kbd)
                hotkeys_group.add(row)
            body.append(hotkeys_group)

            how_group = Adw.PreferencesGroup(title="How to Play Together")
            for title, sub in [
                (
                    "1. Online (PsyNet)",
                    "Pick 'Online (PsyNet)' in Host Game (default) to play over the internet with direct P2P and no port forwarding or VPN. Share your Room Code or list publicly in the Online Browser.",
                ),
                (
                    "2. LAN / Direct IP",
                    "Pick 'LAN / Direct IP' for same Wi-Fi/LAN auto-discovery under Join Game, or share your Invite Code over Tailscale or Direct UDP.",
                ),
                (
                    "3. Always-On Host Mode",
                    "Enable 'Always-On Host Mode (Dedicated Lobby)' in Host Game to keep your lobby running persistently in the background for friends to drop in and out.",
                ),
                (
                    "4. Crossplay: Linux ↔ macOS ↔ Windows",
                    "Players on Linux, macOS, and Windows can join the same lobby.",
                ),
            ]:
                how_group.add(Adw.ActionRow(title=esc(title), subtitle=esc(sub)))
            body.append(how_group)

            cmd_group = Adw.PreferencesGroup(title="In-Game Chat Commands")
            for cmd, desc in [
                ("/char <name>  |  /char random", "Switch across all 100 playable characters (raz, lili, dogen, sasha, milla, ford, crispin, becky, jasper, phantom, denmother, kochamara, augustus, bulldog, knight, etc.) or open F2 -> Browse All Characters"),
                ("/goto <world>  |  /hub  |  /worlds", "Jump directly to any of the 48 playable levels (Party Modes / Free-Roam), or exit any map back to Main Campgrounds"),
                ("/save  |  /freeroam <on|off>", "Save Co-op Campaign progress to your active slot, or toggle Gated vs Free-Roam Override (Host)"),
                ("/hidetime <sec>  |  /roundtime <sec>  |  /seekers <1-3>  |  /caughtjoin <on|off>  |  /seekermap <world>", "Customize Hide & Seek / Tag / Infection timers, seeker counts, caught-become-seekers, and Seeker Start Map (Host)"),
                ("/portal <on|off>", "Toggle the 3D Psychic Warp Portal in Main Campgrounds (Host)"),
                ("/tp [player]  |  /unstuck", "Teleport/warp beside a teammate (with auto-arrival) or safely unstuck from geometry"),
                ("/w <player> <msg>  |  /ready  |  /readycheck [sec|cancel]  |  /players", "Private whisper, toggle Ready ([RDY]), run a 20s Lobby Ready-Check with auto-start (Host), or list players"),
                ("/merits  |  /title <name|next|clear>", "Inspect your 10 session Psychic Merit Badges and equip an unlocked title on the TAB Roster"),
                ("/mode <coop|freeroam|hideseek|tag|hunt|koth|race|infection|bossrush|keep_away|lava|freeze|potato|bounty|battle_royale>", "Switch across all 15 gamemodes live with synced briefings and chimes (Host)"),
                ("/bountystart [world]  |  /potatostart [world]  |  /freezestart [world]  |  /lavastart [world]  |  /brstart [world]  |  /bossstart [1..7]", "Start Psychic Bounty Hunt, Hot Potato, Freeze Tag, Floor Is Lava, Battle Royale Sky-Drop, or 7-boss Co-op Gauntlet (Host)"),
                ("/freeroam  |  /hangout  |  /peaceful <on|off>  |  /passiveanimals  |  /peacefulanimals  |  /loadout", "Switch to Free-Roam Hangout, toggle Peaceful Mode, protect passive or aggressive animals, or reapply your PSI Power Loadout"),
                ("/chaos [roll|off|1..5]  |  /playlist [on|chaos|off]  |  /nextmode  |  /randommode", "Roll Party Chaos Mutators, auto-rotate party modes each round, or shuffle modes (Host)"),
                ("/firstto <2-10|off>  |  /modeset [name value|reset]  |  /lastround", "Play a match to a number of round wins (Host), change the current mode's settings (Host), or see the last round's results"),
                ("/vote <mode|world>  |  /yes  |  /no  |  /duel <player>  |  /accept  |  /decline", "Vote on next mode/world, or challenge a same-level teammate to a 1v1 Psychic Duel (+50 pts, 1W)"),
                ("/radar [on|off]  |  /compacthud [on|off]  |  /photo [on|off]", "Toggle Psychic Compass Radar, Compact HUD layout, or Photo Mode for screenshots (All)"),
                ("/scale <tiny|normal|giant>  |  /onehit <on|off>  |  /countdown [3-10]  |  /mvp", "Scale characters (50%-175%), toggle One-Hit KO, run a synced 3-2-1-GO! countdown, or view Session MVP"),
                ("/spectate [player|next|off]", "Ghost-cam spectate a teammate in your map, cycle targets, or return to your body"),
                ("/gravity <moon|low|normal|heavy>  |  /moon", "Change server gravity or toggle 50% Moon Gravity (Host)"),
                ("/speed <normal|fast|turbo|hyper>  |  /turbo", "Change player speed or toggle 150% Turbo Speed (Host)"),
                ("/checkpoint (/cp)  |  /returncp  |  /clearcp", "Drop or warp back to a shared Team Psychic Checkpoint beacon"),
                ("/hidestart  |  /tagstart  |  /huntstart  |  /kothstart  |  /racestart  |  /infectstart [world]", "Start a competitive round in any named world or code with Top-3 Podium (Host)"),
                ("/stopround  |  /scores  |  /resetscores", "Cancel an active round cleanly back to Waiting, or view/reset session scores"),
                ("/warp <world>  |  /bring <player>", "Warp everyone to a world (friendly name or code) or summon one player beside Host"),
                ("/allpowers <on|off>  |  /allitems <on|off>  |  /cu  |  /townportal", "Toggle All 8 PSI Powers or All Key Items, visit Collective Unconscious (10 Doors), or drop a shared Town Portal"),
                ("/lock <on|off>  |  /kick  |  /ban  |  /unban", "Lock/unlock lobby access or moderate disruptive players (Host)"),
                ("/mods  |  /reloadmods  |  /invite  |  /leave", "Manage Lua 5.4 community mods, view session invite, or return to Main Menu"),
            ]:
                row = Adw.ActionRow(title=esc(cmd), subtitle=esc(desc))
                cmd_group.add(row)
            body.append(cmd_group)

            return self._wrap_clamped_page(body)

        # ---- state & callbacks ----

        def _set_pill_style(self, pill: Gtk.Label, text: str, style: str = "") -> None:
            for cls in ("psy-pill-accent", "psy-pill-ready", "psy-pill-warn", "psy-pill-error"):
                pill.remove_css_class(cls)
            pill.set_label(text)
            if style:
                pill.add_css_class(style)

        def _on_host_conn_toggled(self, btn: Gtk.ToggleButton, mode: str) -> None:
            if self._syncing_mode or not btn.get_active():
                return
            self._apply_host_conn_mode(mode, save=True)

        def _apply_host_conn_mode(self, mode: str, save: bool = True) -> None:
            if mode not in ("lan", "relay"):
                mode = "lan"
            self._host_conn_mode = mode
            btn = self._host_mode_btns.get(mode)
            if btn and not btn.get_active():
                self._syncing_mode = True
                try:
                    btn.set_active(True)
                finally:
                    self._syncing_mode = False

            hints = {
                "relay": "Play over the internet with anyone (direct P2P, no port forwarding or VPN needed). Share your Room Code or list publicly.",
                "lan": "Play on the same Wi-Fi/LAN (auto-discovered) or over Tailscale / Direct UDP with your Invite Code.",
            }
            self.host_conn_hint_lbl.set_label(hints[mode])
            self.host_online_group.set_visible(mode == "relay")
            self.lan_port_group.set_visible(mode != "relay")
            self._refresh_invite_code()
            self._refresh_mode_preview()
            if save:
                self._save_prefs_from_ui()

        def _sync_relay_text(self, value: str, source: str, save: bool = True) -> None:
            if self._syncing_relay:
                return
            self._syncing_relay = True
            try:
                for name, row in (
                    ("host", getattr(self, "host_relay_row", None)),
                    ("join", getattr(self, "join_relay_row", None)),
                ):
                    if row is not None and name != source and row.get_text().strip() != value:
                        row.set_text(value)
            finally:
                self._syncing_relay = False
            self._refresh_host_relay_status_hint()
            self._refresh_invite_code()
            self._refresh_join_code_classification()
            if save:
                self._save_prefs_from_ui()

        def _on_host_relay_changed(self, *_args) -> None:
            self._sync_relay_text(self.host_relay_row.get_text().strip(), "host")

        def _on_join_relay_changed(self, *_args) -> None:
            self._sync_relay_text(self.join_relay_row.get_text().strip(), "join")

        def _on_host_room_changed(self, *_args) -> None:
            self._refresh_invite_code()
            self._save_prefs_from_ui()

        def _on_host_public_changed(self, *_args) -> None:
            self._refresh_invite_code()
            self._save_prefs_from_ui()

        def _on_generate_room_code(self, *_args) -> None:
            code = generate_room_code()
            self.host_room_row.set_text(code)
            self._refresh_invite_code()
            self._save_prefs_from_ui()
            self.show_toast(f"Generated Room Code: {code}")

        def _on_copy_relay_command(self, *_args) -> None:
            cmd = "./psycoop_relay 27779"
            Gdk.Display.get_default().get_clipboard().set(cmd)
            self.show_toast(f"Copied '{cmd}' to clipboard")

        def _find_local_relay_binary(self) -> Optional[str]:
            found = shutil.which("psycoop_relay")
            if found:
                return found
            here = Path(__file__).resolve()
            candidates = [
                Path("/app/bin/psycoop_relay"),
                Path("/usr/bin/psycoop_relay"),
                Path("/usr/local/bin/psycoop_relay"),
                here.parents[2] / "build-linux32" / "psycoop_relay",
                here.parents[2] / "build" / "psycoop_relay",
            ]
            for c in candidates:
                if c.is_file() and os.access(c, os.X_OK):
                    return str(c)
            return None

        def _stop_local_relay(self, update_ui: bool = True) -> None:
            proc = getattr(self, "_local_relay_proc", None)
            self._local_relay_proc = None
            self._local_relay_addr = ""
            if proc is not None:
                try:
                    if proc.poll() is None:
                        proc.terminate()
                        try:
                            proc.wait(timeout=1.5)
                        except Exception:
                            proc.kill()
                except Exception:
                    pass
            if update_ui:
                for attr in ("host_local_relay_btn", "join_local_relay_btn"):
                    btn = getattr(self, attr, None)
                    if btn is not None:
                        btn.set_child(Adw.ButtonContent(icon_name="media-playback-start-symbolic", label="Start Local Relay"))
                self._refresh_invite_code()
                self._refresh_host_relay_status_hint()
                self._refresh_join_code_classification()

        def _on_toggle_local_relay(self, *_args) -> None:
            proc = getattr(self, "_local_relay_proc", None)
            if proc is not None and proc.poll() is None:
                self._stop_local_relay(update_ui=True)
                self._refresh_online_lobbies(silent=True)
                self.show_toast("Stopped local PsyNet relay")
                return
            exe = self._find_local_relay_binary()
            if not exe:
                self.show_toast("psycoop_relay binary not found in this install", timeout=5)
                return
            try:
                self._local_relay_proc = subprocess.Popen(
                    [exe, "27779"],
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                )
            except Exception as ex:
                self.show_toast(f"Could not start psycoop_relay: {ex}", timeout=5)
                return
            ip = (self.lan_ip or "").strip() or "127.0.0.1"
            addr = f"{ip}:27779"
            self._local_relay_addr = addr
            for attr in ("host_local_relay_btn", "join_local_relay_btn"):
                btn = getattr(self, attr, None)
                if btn is not None:
                    btn.set_child(Adw.ButtonContent(icon_name="media-playback-stop-symbolic", label="Stop Local Relay"))
            if hasattr(self, "host_adv_expander"):
                self.host_adv_expander.set_expanded(True)
            if hasattr(self, "join_adv_expander"):
                self.join_adv_expander.set_expanded(True)
            self._refresh_invite_code()
            self._refresh_host_relay_status_hint()
            self._refresh_join_code_classification()
            self._refresh_online_lobbies(silent=True)
            self.show_toast(f"Local PsyNet relay running on {addr}")

        def _refresh_host_relay_status_hint(self) -> None:
            if not hasattr(self, "host_relay_status_row"):
                return
            if self._is_local_relay_running() and self._local_relay_addr:
                self.host_relay_status_row.set_subtitle(esc(f"Using local PsyNet relay at {self._local_relay_addr}."))
                self._set_pill_style(self.host_relay_status_pill, "Local Relay", "psy-pill-ready")
                return
            raw = self.active_directory_server()
            if not self._is_custom_relay_active():
                self.host_relay_status_row.set_subtitle(esc(f"Using Public Community Directory ({raw})."))
                self._set_pill_style(self.host_relay_status_pill, "Public Directory", "psy-pill-ready")
                return
            parsed = parse_host_port(raw, 27779)
            if not parsed:
                self.host_relay_status_row.set_subtitle(esc(explain_relay_error(raw)))
                self._set_pill_style(self.host_relay_status_pill, "Invalid Address", "psy-pill-error")
                return
            self.host_relay_status_row.set_subtitle(esc(f"Custom server {parsed[0]}:{parsed[1]} (click Test to verify)."))
            self._set_pill_style(self.host_relay_status_pill, "Custom Server", "psy-pill-accent")

        def _on_test_host_relay(self, *_args) -> None:
            raw = self.active_directory_server()
            parsed = parse_host_port(raw, 27779)
            if not parsed:
                err = explain_relay_error(raw)
                self.host_relay_status_row.set_subtitle(esc(err))
                self._set_pill_style(self.host_relay_status_pill, "Invalid Address", "psy-pill-error")
                self.show_toast(err, timeout=5)
                return
            rhost, rport = parsed
            self._host_ping_seq += 1
            req_seq = self._host_ping_seq
            self.host_relay_status_row.set_subtitle(esc(f"Testing {rhost}:{rport}…"))
            self._set_pill_style(self.host_relay_status_pill, "Testing…", "psy-pill-accent")
            if hasattr(self, "test_host_relay_btn"):
                self.test_host_relay_btn.set_sensitive(False)

            def worker():
                res = ping_relay_server(rhost, rport)
                GLib.idle_add(self._apply_host_relay_ping, req_seq, rhost, rport, res)

            threading.Thread(target=worker, daemon=True).start()

        def _record_recent_relay(self, raw_relay: str) -> None:
            updated = record_recent_relay(self.prefs.get("recent_relays", []), raw_relay)
            if updated != self.prefs.get("recent_relays", []):
                self.prefs["recent_relays"] = updated
                save_launcher_prefs(self.prefs)
                self._refresh_recent_relays_ui()

        def _refresh_recent_relays_ui(self) -> None:
            relays = [str(r) for r in (self.prefs.get("recent_relays") or []) if parse_host_port(str(r), 27779)][:6]
            for row, flow in (
                (getattr(self, "host_recent_relays_row", None), getattr(self, "host_recent_relays_flow", None)),
                (getattr(self, "join_recent_relays_row", None), getattr(self, "join_recent_relays_flow", None)),
            ):
                if row is None or flow is None:
                    continue
                while True:
                    child = flow.get_first_child()
                    if child is None:
                        break
                    flow.remove(child)
                for spec in relays:
                    btn = Gtk.Button(label=spec)
                    btn.add_css_class("flat")
                    btn.add_css_class("pill")
                    btn.connect("clicked", lambda _b, s=spec: self._pick_recent_relay(s))
                    flow.append(btn)
                row.set_visible(bool(relays))

        def _pick_recent_relay(self, spec: str) -> None:
            self._sync_relay_text(spec, "recent")
            self.show_toast(f"Selected relay {spec}")

        def start_discord_join(self) -> None:
            """Lets a friend's Discord Join or Invite to Join button open their room here."""
            if getattr(self, "_discord_listener", None) is not None:
                return
            discord_join.register_launch_handler()
            self._discord_listener = discord_join.start_listener(
                lambda invite: GLib.idle_add(self._on_discord_join, invite)
            )

        def _on_discord_join(self, invite: str) -> bool:
            # Only a valid PsyNet invite gets here (discord_join checks it with the normal parser)
            self.apply_join_invite(invite)
            self.present()
            self.show_toast("Joining your friend's room from Discord…", timeout=4)
            self._on_join_launch()
            return False

        def apply_join_invite(self, raw_invite: str) -> None:
            s = "".join(ch for ch in (raw_invite or "") if ord(ch) >= 32 and ord(ch) != 127).strip()[:160]
            if not s:
                return
            self.nav_list.select_row(self.nav_rows["join"])
            self.content_stack.set_visible_child_name("join")
            self.join_code_row.set_text(s)
            bundled = parse_online_invite(s)
            if bundled:
                # Joining uses the invite's own server, so the player's server setting stays as it is
                self._record_recent_relay(f"{bundled[1]}:{bundled[2]}")
            info = self._refresh_join_code_classification()
            self.show_toast(f"Loaded invite: {info.summary}", timeout=5)

        def _apply_host_relay_ping(self, req_seq: int, rhost: str, rport: int, res: RelayPingResult) -> bool:
            if req_seq != self._host_ping_seq:
                return False
            if hasattr(self, "test_host_relay_btn"):
                self.test_host_relay_btn.set_sensitive(True)
            self.host_relay_status_row.set_subtitle(esc(res.message))
            if res.reachable:
                self._record_recent_relay(f"{rhost}:{rport}")
                self._set_pill_style(self.host_relay_status_pill, f"Online ({res.latency_ms} ms)", "psy-pill-ready")
                self.show_toast(f"Relay connected! {res.message}")
            else:
                self._set_pill_style(self.host_relay_status_pill, "Unreachable", "psy-pill-error")
                self.show_toast(res.message, timeout=5)
            return False

        def _on_test_join_relay(self, *_args) -> None:
            raw = self.active_directory_server()
            parsed = parse_host_port(raw, 27779)
            if not parsed:
                err = explain_relay_error(raw)
                self.online_status_row.set_subtitle(esc(err))
                self._set_pill_style(self.online_status_pill, "Invalid Address", "psy-pill-error")
                self.show_toast(err, timeout=5)
                return
            rhost, rport = parsed
            self._join_ping_seq += 1
            req_seq = self._join_ping_seq
            self.online_status_row.set_subtitle(esc(f"Testing {rhost}:{rport}…"))
            self._set_pill_style(self.online_status_pill, "Testing…", "psy-pill-accent")
            if hasattr(self, "test_join_relay_btn"):
                self.test_join_relay_btn.set_sensitive(False)

            def worker():
                res = ping_relay_server(rhost, rport)
                GLib.idle_add(self._apply_join_relay_ping, req_seq, rhost, rport, res)

            threading.Thread(target=worker, daemon=True).start()

        def _apply_join_relay_ping(self, req_seq: int, rhost: str, rport: int, res: RelayPingResult) -> bool:
            if req_seq != self._join_ping_seq:
                return False
            if hasattr(self, "test_join_relay_btn"):
                self.test_join_relay_btn.set_sensitive(True)
            self.online_status_row.set_subtitle(esc(res.message))
            if res.reachable:
                self._record_recent_relay(f"{rhost}:{rport}")
                self._set_pill_style(self.online_status_pill, f"Online ({res.latency_ms} ms)", "psy-pill-ready")
                self.show_toast(f"Relay connected! {res.message}")
            else:
                self._set_pill_style(self.online_status_pill, "Unreachable", "psy-pill-error")
                self.show_toast(res.message, timeout=5)
            return False

        def _refresh_join_code_classification(self) -> JoinTargetInfo:
            raw = self.join_code_row.get_text().strip()
            relay_raw = self.active_directory_server()
            info = classify_join_target(raw, relay_raw)
            self.join_detect_row.set_visible(bool(self.join_code_row.get_text().strip()))
            self.join_detect_row.set_subtitle(esc(info.summary))
            has_bundled_relay = parse_online_invite(raw) is not None
            if info.kind == "invite_code":
                self._set_pill_style(self.join_detect_pill, "Invite Code", "psy-pill-ready")
            elif info.kind == "direct_ip":
                self._set_pill_style(self.join_detect_pill, "Direct IP", "psy-pill-ready")
            elif info.kind == "room_code":
                if info.ready:
                    self._set_pill_style(
                        self.join_detect_pill,
                        "Online Invite" if has_bundled_relay else "Online Room",
                        "psy-pill-ready",
                    )
                else:
                    self._set_pill_style(self.join_detect_pill, "Needs Server", "psy-pill-warn")
            elif info.kind in ("invalid_invite", "invalid"):
                self._set_pill_style(self.join_detect_pill, "Invalid", "psy-pill-error")
            else:
                self._set_pill_style(self.join_detect_pill, "Waiting")
            return info

        def _get_player_name(self) -> str:
            if hasattr(self, "profile_name_row"):
                return self.profile_name_row.get_text().strip() or "Raz"
            return (self.prefs.get("player_name") or self.prefs.get("host_name") or "Raz").strip() or "Raz"

        def _get_character_display_name(self) -> str:
            for cid, label in CHARACTERS:
                if cid == self._selected_char_id:
                    return label.split(" (")[0]
            return "Razputin Aquato"

        def _refresh_profile_summary_pills(self) -> None:
            cname = self._get_character_display_name()
            pname = self._get_player_name()
            initial = cname[0].upper() if cname else "R"
            cid = self._selected_char_id
            char_cls = f"psy-char-{cid}"
            ppath = self._char_portraits.get(cid) or portrait_path_for(cid)
            for slot_attr, lbl_attr, verb in (
                ("host_profile_avatar_slot", "host_profile_lbl", "Playing as"),
                ("join_profile_avatar_slot", "join_profile_lbl", "Joining as"),
            ):
                lbl = getattr(self, lbl_attr, None)
                if lbl is not None:
                    lbl.set_label(f"{verb} {pname}  ·  {cname}")
                slot = getattr(self, slot_attr, None)
                if slot is not None:
                    while True:
                        ch = slot.get_first_child()
                        if ch is None:
                            break
                        slot.remove(ch)
                    if ppath is not None:
                        slot.append(self._make_portrait_widget(ppath, 28, initial, cid))
                    else:
                        slot.append(
                            Gtk.Label(
                                label=initial,
                                valign=Gtk.Align.CENTER,
                                css_classes=["psy-avatar-badge-sm", char_cls],
                            )
                        )

        def _on_profile_name_changed(self, *_args) -> None:
            self._refresh_profile_summary_pills()
            self._save_prefs_from_ui()

        def _current_start_level_code(self) -> str:
            ci = self.start_cat_row.get_selected()
            li = self.start_level_row.get_selected()
            if 0 <= ci < len(START_LEVEL_CATEGORIES):
                items = START_LEVEL_CATEGORIES[ci][1]
                if 0 <= li < len(items):
                    return items[li][0]
            return "CAMA"

        def _current_seeker_map_code(self) -> str:
            ci = self.seeker_cat_row.get_selected()
            li = self.seeker_map_row.get_selected()
            if 0 <= ci < len(START_LEVEL_CATEGORIES):
                items = START_LEVEL_CATEGORIES[ci][1]
                if 0 <= li < len(items):
                    return items[li][0]
            return "CAMA"

        def _on_start_category_changed(self) -> None:
            ci = self.start_cat_row.get_selected()
            if not (0 <= ci < len(START_LEVEL_CATEGORIES)):
                return
            self._syncing_level = True
            try:
                self.start_level_row.set_model(
                    Gtk.StringList.new([lbl for _c, lbl in START_LEVEL_CATEGORIES[ci][1]])
                )
                self.start_level_row.set_selected(0)
            finally:
                self._syncing_level = False
            self._on_lobby_setting_changed()

        def _on_start_level_changed(self) -> None:
            if not self._syncing_level:
                self._on_lobby_setting_changed()

        def _on_seeker_category_changed(self) -> None:
            ci = self.seeker_cat_row.get_selected()
            if not (0 <= ci < len(START_LEVEL_CATEGORIES)):
                return
            self._syncing_level = True
            try:
                self.seeker_map_row.set_model(
                    Gtk.StringList.new([lbl for _c, lbl in START_LEVEL_CATEGORIES[ci][1]])
                )
                self.seeker_map_row.set_selected(0)
            finally:
                self._syncing_level = False
            self._on_lobby_setting_changed()

        def _on_seeker_level_changed(self) -> None:
            if not self._syncing_level:
                self._on_lobby_setting_changed()

        def _refresh_gamemode_controls(self) -> None:
            mode_id = GAMEMODES[self.host_mode_row.get_selected()][0]
            mode_subtitles = {
                "coop": "Shared world, bosses, saves, psychic revive & team healing",
                "freeroam": "Chill sandbox with all 8 PSI powers, items & 48 maps unlocked",
                "hide_and_seek": "Seeker freeze countdown, hidden radar & tag scoring",
                "tag": "Timed hot-potato chase with survival points",
                "figment_hunt": "Race teammates to collect figments & cards to target score",
                "king_of_the_mind": "Hold the rotating golden psychic beacon for points",
                "mental_race": "5-checkpoint circuit race across the map",
                "infection": "Survive the growing swarm of infected Censors",
                "boss_rush": "7-boss Co-op Gauntlet with speedrun timer, all powers & revive",
                "keep_away": "Hold the golden Psychic Crown (+10/s) and evade rivals; tag to steal (+25)",
                "floor_is_lava": "Climb above rising Psychic Lava waves (+30/wave); last standing wins (+150)",
                "freeze_tag": "Taggers freeze Runners (+25); unfrozen teammates touch frozen allies to thaw (+25)",
                "hot_potato": "Pass the ticking Psychic Bomb before detonation (+20); last standing wins (+150)",
                "bounty_hunt": "Hunt the Most Wanted target for escalating 50-150 PT bounties; auto-PvP ON",
                "battle_royale": "Float slowly from the sky into the map, outlast the shrinking Safe Zone!",
            }
            self.host_mode_row.set_subtitle(mode_subtitles.get(mode_id, ""))
            is_coop = mode_id == "coop"
            is_freeroam = mode_id == "freeroam"
            is_boss_rush = mode_id == "boss_rush"
            coop_adv = self.coop_advanced_row.get_active()
            free_roam = self.free_roam_override_row.get_active()
            self.coop_rules_group.set_visible(is_coop)
            self.free_roam_override_row.set_visible(is_coop and coop_adv)
            self.unlock_all_powers_row.set_visible(is_coop and coop_adv)
            self.unlock_all_items_row.set_visible(is_coop and coop_adv)
            self.skip_intro_row.set_visible(is_coop and coop_adv)
            self.boss_rush_group.set_visible(is_boss_rush)
            self.team_support_group.set_visible((is_coop and coop_adv) or is_boss_rush)
            self.party_rules_group.set_visible((not is_coop) and (not is_freeroam) and (not is_boss_rush))
            show_extra_groups = (not is_coop) or coop_adv
            self.interact_group.set_visible(show_extra_groups)
            self.diff_group.set_visible(show_extra_groups)
            self.phys_group.set_visible(show_extra_groups)
            show_map_picker = (not is_boss_rush) and ((not is_coop) or (coop_adv and free_roam))
            self.start_cat_row.set_visible(show_map_picker)
            self.start_level_row.set_visible(show_map_picker)
            if is_boss_rush:
                self._set_pill_style(self.mode_unlock_pill, "7-Boss Gauntlet (All Powers & Revive)", "psy-pill-ready")
            elif is_freeroam:
                self._set_pill_style(self.mode_unlock_pill, "Free-Roam Sandbox (All Powers, Items & 48 Maps)", "psy-pill-ready")
            elif not is_coop:
                self.hide_time_row.set_visible(mode_id == "hide_and_seek")
                self.caught_join_row.set_visible(mode_id == "hide_and_seek")
                self.seeker_cat_row.set_visible(mode_id == "hide_and_seek")
                self.seeker_map_row.set_visible(mode_id == "hide_and_seek")
                self.initial_seekers_row.set_visible(mode_id in ("hide_and_seek", "infection", "freeze_tag"))
                self.tag_shield_row.set_visible(mode_id == "tag")
                self.round_time_row.set_visible(mode_id in TIMED_MODES)
                self.score_goal_row.set_visible(mode_id in SHARED_SCORE_MODES)
                self._set_pill_style(self.mode_unlock_pill, "All 8 Powers & 48 Maps Unlocked", "psy-pill-ready")
            else:
                if free_roam:
                    self._set_pill_style(self.mode_unlock_pill, "Free-Roam Override ON", "psy-pill-accent")
                else:
                    self._set_pill_style(self.mode_unlock_pill, "Story Co-op", "")
                slot_idx = self.save_slot_row.get_selected()
                slot_id = self._save_slot_options[slot_idx][0] if 0 <= slot_idx < len(self._save_slot_options) else ""
                has_existing_save = bool(slot_id and "New Save" not in self._save_slot_options[slot_idx][1])
                self.show_story_intro_row.set_visible(not has_existing_save)
                if hasattr(self, "reset_save_btn"):
                    self.reset_save_btn.set_sensitive(has_existing_save)

        def _on_gamemode_changed(self) -> None:
            mode_id = GAMEMODES[self.host_mode_row.get_selected()][0]
            if hasattr(self, "enemies_attack_row"):
                prev_mode = getattr(self, "_last_selected_gamemode", mode_id)
                if mode_id == "freeroam" and prev_mode != "freeroam":
                    self.enemies_attack_row.set_active(False)
                elif prev_mode == "freeroam" and mode_id != "freeroam":
                    self.enemies_attack_row.set_active(True)
                self._last_selected_gamemode = mode_id
            self._refresh_gamemode_controls()
            self._refresh_mode_preview()
            self._save_prefs_from_ui()

        def _pref_int(self, key: str, default: int) -> int:
            try:
                val = self.prefs.get(key, default)
                return int(val) if val is not None else default
            except (TypeError, ValueError):
                return default

        def _on_save_slot_changed(self) -> None:
            self._refresh_gamemode_controls()
            self._save_prefs_from_ui()

        def _on_reset_save_slot(self, *_args) -> None:
            idx = self.save_slot_row.get_selected()
            if not (0 <= idx < len(self._save_slot_options)):
                return
            slot_id = self._save_slot_options[idx][0]
            if not slot_id:
                self.show_toast("Select Slot 1, 2, or 3 first to reset a saved adventure.")
                return
            slot_label = self._save_slot_options[idx][1]
            dlg = Adw.AlertDialog(
                heading=f"Reset {slot_id}?",
                body=f"This permanently deletes the saved Co-op Campaign progress in '{slot_label}'.",
            )
            dlg.add_response("cancel", "Cancel")
            dlg.add_response("reset", "Reset Save Slot")
            dlg.set_response_appearance("reset", Adw.ResponseAppearance.DESTRUCTIVE)
            dlg.set_default_response("cancel")

            def _on_resp(_d, resp_id: str) -> None:
                if resp_id != "reset":
                    return
                if delete_coop_save_slot(slot_id):
                    self._save_slot_options = list_coop_save_slot_options()
                    self.save_slot_row.set_model(Gtk.StringList.new([lbl for _, lbl in self._save_slot_options]))
                    self.save_slot_row.set_selected(idx)
                    self._refresh_gamemode_controls()
                    self.show_toast(f"Reset {slot_id} to a fresh Co-op adventure.")
                else:
                    self.show_toast(f"{slot_id} is already empty.")

            dlg.connect("response", _on_resp)
            dlg.present(self)

        def _save_prefs_from_ui(self, *_args) -> None:
            pname = self._get_player_name()
            self.prefs["player_name"] = pname
            if hasattr(self, "relay_only_row"):
                self.prefs["relay_only"] = self.relay_only_row.get_active()
            self.prefs["host_name"] = pname
            self.prefs["join_name"] = pname
            self.prefs["port"] = self._current_host_port()
            self.prefs["character"] = self._selected_char_id
            self.prefs["join_character"] = self._selected_char_id
            self.prefs["gamemode"] = GAMEMODES[self.host_mode_row.get_selected()][0]
            self.prefs["start_level"] = self._current_start_level_code()
            self.prefs["skip_intro"] = self.skip_intro_row.get_active()
            self.prefs["keep_cutscenes"] = self.keep_cutscenes_row.get_active()
            self.prefs["unlock_all_powers"] = self.unlock_all_powers_row.get_active()
            self.prefs["unlock_all_items"] = self.unlock_all_items_row.get_active()
            self.prefs["player_collision"] = self.player_collision_row.get_active()
            self.prefs["friendly_fire"] = self.friendly_fire_row.get_active()
            self.prefs["enemy_damage_pct"] = self._enemy_dmg_opts[self.enemy_dmg_row.get_selected()][0]
            self.prefs["enemy_health_pct"] = self._enemy_hp_opts[self.enemy_hp_row.get_selected()][0]
            self.prefs["enemy_speed_pct"] = self._enemy_spd_opts[self.enemy_spd_row.get_selected()][0]
            self.prefs["gravity_pct"] = self._gravity_opts[self.gravity_row.get_selected()][0]
            self.prefs["player_speed_pct"] = self._player_spd_opts[self.player_spd_row.get_selected()][0]
            self.prefs["player_scale_pct"] = self._player_scale_opts[self.player_scale_row.get_selected()][0]
            self.prefs["one_hit_ko"] = self.one_hit_ko_row.get_active()
            self.prefs["enemies_attack"] = self.enemies_attack_row.get_active()
            self.prefs["attack_passive_animals"] = self.attack_passive_animals_row.get_active()
            self.prefs["peaceful_aggressive_animals"] = self.peaceful_aggressive_animals_row.get_active()
            self.prefs["coop_revive"] = self.coop_revive_row.get_active()
            self.prefs["shared_healing"] = self.shared_healing_row.get_active()
            self.prefs["show_radar"] = self.show_radar_row.get_active()
            self.prefs["compact_hud"] = self.compact_hud_row.get_active()
            self.prefs["show_story_intro"] = self.show_story_intro_row.get_active()
            self.prefs["free_roam_override"] = self.free_roam_override_row.get_active()
            self.prefs["coop_advanced"] = self.coop_advanced_row.get_active()
            slot_idx = self.save_slot_row.get_selected()
            self.prefs["coop_save_slot"] = (
                self._save_slot_options[slot_idx][0] if 0 <= slot_idx < len(self._save_slot_options) else ""
            )
            self.prefs["hide_time_sec"] = HIDE_TIME_OPTIONS[self.hide_time_row.get_selected()][0]
            self.prefs["round_time_sec"] = ROUND_TIME_OPTIONS[self.round_time_row.get_selected()][0]
            self.prefs["caught_join_seekers"] = self.caught_join_row.get_active()
            self.prefs["initial_seekers"] = SEEKER_COUNT_OPTIONS[self.initial_seekers_row.get_selected()][0]
            self.prefs["seeker_start_map"] = self._current_seeker_map_code()
            self.prefs["tag_shield_sec"] = TAG_SHIELD_OPTIONS[self.tag_shield_row.get_selected()][0]
            self.prefs["score_goal"] = SCORE_GOAL_OPTIONS[self.score_goal_row.get_selected()][0]
            self.prefs["game_dir"] = self.dir_row.get_text().strip()
            self.prefs["host_conn_mode"] = self._host_conn_mode
            if hasattr(self, "host_relay_row"):
                relay_val = self.host_relay_row.get_text().strip()
                default_specs = {
                    DEFAULT_PSYNET_DIRECTORY.lower(),
                    (self._discovered_psynet or "").lower(),
                    (self._local_relay_addr or "").lower(),
                }
                if relay_val and relay_val.lower() in default_specs:
                    self.prefs["relay_server"] = ""
                else:
                    self.prefs["relay_server"] = relay_val
            if hasattr(self, "host_room_row"):
                self.prefs["room_code"] = self.host_room_row.get_text().strip()
            if hasattr(self, "host_server_name_row"):
                self.prefs["server_name"] = self.host_server_name_row.get_text().strip()
            if hasattr(self, "host_public_row"):
                self.prefs["public_listing"] = self.host_public_row.get_active()
            if hasattr(self, "dedicated_host_row"):
                self.prefs["dedicated_host"] = self.dedicated_host_row.get_active()
            if hasattr(self, "dedicated_server_row"):
                self.prefs["dedicated_server"] = self.dedicated_server_row.get_active()
            save_launcher_prefs(self.prefs)

        def _on_lobby_setting_changed(self) -> None:
            self._refresh_mode_preview()
            self._save_prefs_from_ui()

        def _on_port_changed(self, *_args) -> None:
            self._refresh_invite_code()
            self._refresh_mode_preview()
            self._save_prefs_from_ui()

        def _refresh_mode_preview(self) -> None:
            mode_id, mode_full = GAMEMODES[self.host_mode_row.get_selected()]
            mode_lbl = mode_full.split(" (")[0]
            if hasattr(self, "mode_preview_badge") and hasattr(self, "mode_preview_desc"):
                badge_txt, desc_txt = GAMEMODE_SUMMARIES.get(mode_id, (mode_lbl.upper(), ""))
                self.mode_preview_badge.set_label(badge_txt)
                preview = mode_rules_preview(
                    mode_id,
                    ROUND_TIME_OPTIONS[self.round_time_row.get_selected()][0],
                    SCORE_GOAL_OPTIONS[self.score_goal_row.get_selected()][0],
                    HIDE_TIME_OPTIONS[self.hide_time_row.get_selected()][0],
                    TAG_SHIELD_OPTIONS[self.tag_shield_row.get_selected()][0],
                )
                self.mode_preview_desc.set_label(f"{desc_txt}\n{preview}" if preview else desc_txt)

        def _select_character_by_id(self, char_id: str, silent: bool = False) -> None:
            ids = [c[0] for c in CHARACTERS]
            if char_id not in ids:
                return
            self._selected_char_id = char_id
            for cid, btn in self._char_buttons.items():
                if cid == char_id:
                    btn.add_css_class("psy-card-selected")
                else:
                    btn.remove_css_class("psy-card-selected")
            self._refresh_profile_summary_pills()
            if not silent:
                self._save_prefs_from_ui()

        def _on_char_card_clicked(self, char_id: str, display_name: str) -> None:
            self._select_character_by_id(char_id, silent=False)
            self.show_toast(f"Selected {display_name}")

        def _refresh_game_install_status(self) -> None:
            d = resolve_game_dir(self.dir_row.get_text().strip())
            edition = detect_install_edition(d)
            self.sidebar_install_pill.remove_css_class("psy-pill-ready")
            self.sidebar_install_pill.remove_css_class("psy-pill-warn")
            if edition:
                self.sidebar_install_pill.set_label(edition)
                self.sidebar_install_pill.add_css_class("psy-pill-ready")
                if hasattr(self, "sidebar_install_btn"):
                    self.sidebar_install_btn.set_tooltip_text(f"{edition} install ready: {d} (click to edit)")
                if d and d != self.game_dir:
                    self.game_dir = d
                    self._start_portrait_extraction_async()
            else:
                self.sidebar_install_pill.set_label("Game Not Found")
                self.sidebar_install_pill.add_css_class("psy-pill-warn")
                if hasattr(self, "sidebar_install_btn"):
                    self.sidebar_install_btn.set_tooltip_text("Psychonauts not found yet - click to pick your game folder")

        def _pick_game_dir(self) -> None:
            dialog = Gtk.FileDialog(title="Select Psychonauts Game Directory")

            def on_done(dlg, res):
                try:
                    folder = dlg.select_folder_finish(res)
                    if folder and folder.get_path():
                        resolved = resolve_game_dir(folder.get_path())
                        self.game_dir = resolved
                        self.dir_row.set_text(str(resolved))
                        self._save_prefs_from_ui()
                        self._refresh_game_install_status()
                        self._start_portrait_extraction_async()
                except Exception:
                    pass

            dialog.select_folder(self, None, on_done)

        def _paste_join_code(self) -> None:
            clipboard = Gdk.Display.get_default().get_clipboard()

            def on_text(cb, res):
                try:
                    txt = cb.read_text_finish(res)
                    if txt:
                        self.join_code_row.set_text(txt.strip())
                except Exception:
                    pass

            clipboard.read_text_async(None, on_text)

        def _on_open_logs_clicked(self) -> None:
            log_dir = Path.home() / ".local" / "share" / "psycoopdx"
            log_dir.mkdir(parents=True, exist_ok=True)
            Gtk.FileLauncher.new(Gio.File.new_for_path(str(log_dir))).launch(self, None, None, None)

        def _open_about(self) -> None:
            about = Adw.AboutDialog(
                application_name=APP_NAME,
                application_icon=APP_ID,
                version=VERSION,
                developer_name="Corey Willis",
                website="https://github.com/coreydwillis/psycoopdx",
                issue_url="https://github.com/coreydwillis/psycoopdx/issues",
                license_type=Gtk.License.MIT_X11,
                comments=(
                    "Cross-platform cooperative & multiplayer mod for Psychonauts (2005). "
                    "No copyrighted game files included."
                ),
            )
            about.add_credit_section(
                "Inspired By & References",
                [
                    "sm64coopdx (coop-deluxe)",
                    "psychonauts-decomp (DrDecki)",
                ],
            )
            about.present(self)

        def _check_updates_async(self, silent: bool = False) -> None:
            if not silent:
                self.show_toast("Checking GitHub Releases for updates…")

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
                    self.show_toast(f"Update check failed: {err}", timeout=5)
                return False
            if upd is None:
                if not silent:
                    self.show_toast(f"{APP_NAME} is up to date ({TAG_VERSION}).")
                return False

            self._pending_update = upd
            self.update_banner.set_title(f"Update available: {upd.tag}")
            self.update_banner.set_button_label(
                "Install Update" if is_flatpak() and upd.asset_url else "Open Release"
            )
            self.update_banner.set_revealed(True)
            if not silent:
                self.show_toast(f"New version {upd.tag} available!")
            return False

        def _on_install_update_clicked(self, *_args) -> None:
            upd = self._pending_update
            if not upd:
                return
            if not is_flatpak() or not upd.asset_url:
                webbrowser.open(upd.html_url)
                return

            self.update_banner.set_revealed(False)
            self.show_toast(f"Downloading {upd.tag}…")

            def worker():
                try:
                    tag = download_and_install_flatpak_update(
                        upd,
                        on_progress=lambda msg: GLib.idle_add(self.show_toast, msg),
                    )
                    GLib.idle_add(self._on_update_installed_relaunch, tag)
                except Exception as exc:
                    def on_err(msg=str(exc)):
                        self.update_banner.set_revealed(True)
                        self.show_toast(f"Update failed: {msg}", 6)
                        return False

                    GLib.idle_add(on_err)

            threading.Thread(target=worker, daemon=True).start()

        def _on_update_installed_relaunch(self, tag: str) -> bool:
            if tag.startswith("MANUAL_INSTALL|"):
                parts = tag.split("|", 2)
                ver = parts[1] if len(parts) > 1 else "latest"
                bundle_path = parts[2] if len(parts) > 2 else ""
                reinstall_cmd = f'flatpak install --user -y --reinstall "{bundle_path}"'
                dlg = Adw.AlertDialog(
                    heading=f"{APP_NAME} {ver} Downloaded",
                    body=(
                        f"Saved to:\n{bundle_path}\n\n"
                        "Because Flatpak Software Centers cannot overwrite an existing single-file bundle directly, "
                        "copy and paste this command in your terminal to finish updating (or click Update inside Nebula):\n\n"
                        f"{reinstall_cmd}"
                    ),
                )
                dlg.add_response("close", "Close")
                dlg.add_response("releases", "Open Releases")
                dlg.add_response("copy", "Copy Update Command")
                dlg.set_response_appearance("copy", Adw.ResponseAppearance.SUGGESTED)
                dlg.set_default_response("copy")

                def _on_resp(_d, resp_id: str) -> None:
                    if resp_id == "copy":
                        disp = Gdk.Display.get_default()
                        if disp is not None:
                            disp.get_clipboard().set(reinstall_cmd)
                        self.show_toast("Update command copied! Paste in Terminal to finish updating.", timeout=6)
                    elif resp_id == "releases":
                        rel_url = (self._pending_update.html_url if getattr(self, "_pending_update", None) else "") or "https://github.com/coreydwillis/psycoopdx/releases/latest"
                        webbrowser.open(rel_url)

                dlg.connect("response", _on_resp)
                dlg.present(self)
                if getattr(self, "_pending_update", None) is not None and hasattr(self, "update_banner"):
                    self.update_banner.set_revealed(True)
                return False
            try:
                if relaunch_after_update(APP_ID):
                    self.show_toast(f"Updated to {tag}! Relaunching {APP_NAME}…", timeout=4)
                    GLib.timeout_add(450, self._quit_after_update)
                else:
                    self.show_toast(
                        f"Downloaded {tag}. Restart {APP_NAME} after installing.",
                        timeout=7,
                    )
            except Exception as exc:
                self.show_toast(
                    f"Updated to {tag}! Please restart {APP_NAME} manually ({exc}).",
                    timeout=6,
                )
            return False

        def _quit_after_update(self) -> bool:
            self.scanner.stop()
            app = self.get_application()
            if app is not None:
                app.quit()
            else:
                self.close()
            return False

        def _on_close(self, *_args) -> bool:
            try:
                w = int(self.get_width() or 0)
                h = int(self.get_height() or 0)
                if w >= 600 and h >= 480:
                    self.prefs["window_width"] = w
                    self.prefs["window_height"] = h
                    save_launcher_prefs(self.prefs)
            except Exception:
                pass
            self._stop_local_relay(update_ui=False)
            self.scanner.stop()
            if getattr(self, "_discord_listener", None) is not None:
                self._discord_listener.stop()
                self._discord_listener = None
            return False

        def _current_host_port(self) -> int:
            try:
                p = int(self.host_port_row.get_text().strip() or "27777")
                return p if 1 <= p <= 65535 else 27777
            except ValueError:
                return 27777

        def _refresh_invite_code(self, *_args) -> None:
            port = self._current_host_port()
            invite = encode_room_code(self.lan_ip, port) or f"{self.lan_ip}:{port}"
            if self._host_conn_mode == "relay":
                rcode = self.host_room_row.get_text().strip() or "CAMP-101"
                raw_relay = self.active_directory_server()
                parsed = parse_host_port(raw_relay, 27779)
                self.invite_caption_lbl.set_label("ONLINE INVITE (PSYNET)")
                vis_str = "Public Online Browser" if self.host_public_row.get_active() else "Private (Invite Only)"
                if parsed:
                    custom_srv = self._is_custom_relay_active() or self._is_local_relay_running()
                    bundled = format_online_invite(rcode, raw_relay) if custom_srv else rcode
                    self.invite_code_lbl.set_label(bundled)
                    self.invite_addr_lbl.set_label(f"Friends paste this under Join -> Room Code / Invite  |  {vis_str}")
                    self.copy_share_btn.set_child(Adw.ButtonContent(icon_name="edit-copy-symbolic", label="Copy Room Code" if not custom_srv else "Copy Invite"))
                else:
                    self.invite_code_lbl.set_label(rcode)
                    self.invite_addr_lbl.set_label("Enter a valid Custom PsyNet Server below (hostname:27779) before launching.")
                    self.copy_share_btn.set_child(Adw.ButtonContent(icon_name="edit-copy-symbolic", label="Copy Room Code"))
            else:
                self.invite_caption_lbl.set_label("LOCAL NETWORK (LAN) - AUTOMATIC DISCOVERY")
                self.invite_code_lbl.set_label(invite)
                self.invite_addr_lbl.set_label(f"Address: {self.lan_ip}:{port}  |  Friends on your Wi-Fi see this lobby automatically")
                self.copy_share_btn.set_child(Adw.ButtonContent(icon_name="edit-copy-symbolic", label="Copy Invite"))

        def _on_copy_invite(self, *_args) -> None:
            port = self._current_host_port()
            if self._host_conn_mode == "relay":
                rcode = self.host_room_row.get_text().strip() or "CAMP-101"
                raw_relay = self.active_directory_server()
                to_copy = format_online_invite(rcode, raw_relay)
                if "@" in to_copy:
                    room, server = to_copy.split("@", 1)
                    to_copy = f"Join my PsyCoopDX room. Paste this in Join Game: psycoop://{server}/{room}"
                Gdk.Display.get_default().get_clipboard().set(to_copy)
                self.show_toast("Invite copied. Share it in Discord or chat.")
            else:
                code = encode_room_code(self.lan_ip, port) or f"{self.lan_ip}:{port}"
                Gdk.Display.get_default().get_clipboard().set(code)
                self.show_toast(f"Copied {code} to clipboard")

        def _poll_lan_lobbies(self) -> bool:
            lobbies = self.scanner.poll()
            snapshot = [
                (
                    l.host_ip,
                    l.game_port,
                    l.player_count,
                    l.max_players,
                    l.gamemode,
                    l.host_level,
                    l.host_name,
                    l.has_password,
                    l.server_name,
                )
                for l in lobbies
            ]
            if snapshot == self._lan_snapshot:
                return True
            self._lan_snapshot = snapshot
            for row in self._lan_rows:
                self.lan_group.remove(row)
            self._lan_rows.clear()

            if not lobbies:
                self.lan_empty_row.set_visible(True)
                self.lan_count_pill.set_visible(False)
                self.join_status_pill.set_label("Scanning LAN (UDP 27778)...")
                self.join_status_pill.remove_css_class("psy-pill-ready")
                return True

            self.lan_empty_row.set_visible(False)
            self.lan_count_pill.set_label(str(len(lobbies)))
            self.lan_count_pill.set_visible(True)
            noun = "Lobby" if len(lobbies) == 1 else "Lobbies"
            self.join_status_pill.set_label(f"{len(lobbies)} Live LAN {noun}")
            self.join_status_pill.add_css_class("psy-pill-ready")

            for lobby in lobbies:
                title_text = lobby.server_name or f"{lobby.host_name}'s Lobby"
                row = Adw.ActionRow(
                    title=esc(title_text),
                    subtitle=esc(f"{lobby.host_ip}:{lobby.game_port} • Host: {lobby.host_name} • World: {lobby.host_level}"),
                )
                dot = Gtk.Box(valign=Gtk.Align.CENTER, css_classes=["psy-live-dot"])
                row.add_prefix(dot)

                badges = Gtk.Box(spacing=6, valign=Gtk.Align.CENTER)
                if lobby.has_password:
                    lock_ic = Gtk.Image.new_from_icon_name("changes-prevent-symbolic")
                    lock_ic.set_tooltip_text("Password Protected")
                    badges.append(lock_ic)
                    badges.append(make_pill("Locked", "psy-pill-warn"))
                _gm_names = {gid: glbl for gid, glbl in GAMEMODES}
                badges.append(make_pill(_gm_names.get(lobby.gamemode, lobby.gamemode.replace("_", " ").title()), "psy-pill-accent"))
                badges.append(make_pill(f"{lobby.player_count}/{lobby.max_players}"))
                row.add_suffix(badges)

                btn = make_button(
                    "Join",
                    lambda l=lobby: self._on_join_lan_lobby(l),
                    styles=("suggested-action", "pill"),
                )
                btn.set_valign(Gtk.Align.CENTER)
                row.add_suffix(btn)
                self.lan_group.add(row)
                self._lan_rows.append(row)
            return True

        def _on_refresh_online_lobbies(self, *_args) -> None:
            self._refresh_online_lobbies(silent=False)

        def _refresh_online_lobbies(self, silent: bool = False) -> None:
            raw = self.active_directory_server()
            parsed = parse_host_port(raw, 27779)
            if not parsed:
                err = explain_relay_error(raw)
                self.online_status_row.set_subtitle(esc(err))
                self._set_pill_style(self.online_status_pill, "Invalid Address", "psy-pill-error")
                if not silent:
                    if hasattr(self, "join_adv_expander"):
                        self.join_adv_expander.set_expanded(True)
                    self.show_toast(err, timeout=5)
                return
            rhost, rport = parsed
            self._online_query_seq += 1
            req_seq = self._online_query_seq
            self.online_status_row.set_subtitle(esc(f"Querying {rhost}:{rport}..."))
            self._set_pill_style(self.online_status_pill, "Scanning...", "psy-pill-accent")
            if hasattr(self, "refresh_online_btn"):
                self.refresh_online_btn.set_sensitive(False)
            if not silent:
                self.show_toast(f"Refreshing public online lobbies from {rhost}:{rport}...")

            def worker():
                res = query_relay_lobbies_ex(rhost, rport)
                GLib.idle_add(self._apply_online_lobbies, req_seq, rhost, rport, res, silent)

            threading.Thread(target=worker, daemon=True).start()

        def _poll_online_lobbies(self) -> bool:
            """Keeps the open Online list current, without touching anything that hasn't changed."""
            self._online_poll_ticks += 1
            suspended = getattr(self, "is_suspended", lambda: False)()  # GTK 4.12 and later
            if (
                self._online_poll_running
                or self._online_answered_seq != self._online_query_seq  # a refresh is still running
                or suspended
                or not self.join_stack.get_mapped()
                or self.join_stack.get_visible_child_name() != "online"
                # Slower while another window is in front
                or (not self.is_active() and self._online_poll_ticks % 3)
            ):
                return True
            target = parse_host_port(self.active_directory_server(), 27779)
            # A different address may still be half typed. It's used once the player refreshes.
            if not target or target != self._online_relay_target:
                return True
            self._online_poll_running = True
            seq = self._online_query_seq

            def worker():
                res = query_relay_lobbies_ex(*target)
                GLib.idle_add(self._apply_online_poll, seq, target, res)

            threading.Thread(target=worker, daemon=True).start()
            return True

        def _apply_online_poll(self, seq: int, target: tuple[str, int], res: RelayQueryResult) -> bool:
            self._online_poll_running = False
            if seq != self._online_query_seq or parse_host_port(self.active_directory_server(), 27779) != target:
                return False
            if res.reachable:
                self._online_poll_misses = 0
                if self._online_last_reachable and res.lobbies == self._online_rooms_cache:
                    return False
            else:
                self._online_poll_misses += 1
                if not self._online_last_reachable or self._online_poll_misses < 3:
                    return False  # one lost reply doesn't mean the server is down
            return self._apply_online_lobbies(seq, *target, res, silent=True)

        def _apply_online_lobbies(
            self, req_seq: int, rhost: str, rport: int, res: RelayQueryResult, silent: bool = False
        ) -> bool:
            if req_seq != self._online_query_seq:
                return False
            self._online_answered_seq = req_seq
            if hasattr(self, "refresh_online_btn"):
                self.refresh_online_btn.set_sensitive(True)
            self._online_rooms_cache = list(res.lobbies)
            self._online_relay_target = (rhost, rport)
            self._online_last_reachable = res.reachable
            self.online_status_row.set_subtitle(esc(res.message))
            if res.reachable:
                self._record_recent_relay(f"{rhost}:{rport}")
                self._set_pill_style(self.online_status_pill, f"Online ({res.latency_ms} ms)", "psy-pill-ready")
            else:
                self._set_pill_style(self.online_status_pill, "Unreachable", "psy-pill-error")
                if not silent:
                    self.show_toast(res.message, timeout=5)
            self._render_filtered_online_lobbies(reachable=res.reachable)
            return False

        def _render_filtered_online_lobbies(self, reachable: bool | None = None) -> None:
            if reachable is None:
                reachable = self._online_last_reachable
            for row in self._online_rows:
                self.online_results_group.remove(row)
            self._online_rows.clear()
            rhost, rport = self._online_relay_target
            query = self.online_search_row.get_text().strip().lower() if hasattr(self, "online_search_row") else ""
            rooms = []
            for room in self._online_rooms_cache:
                if self.word_filter.contains_blocked(room.server_name) or self.word_filter.contains_blocked(room.host_name):
                    continue
                hay = f"{room.server_name} {room.host_name} {room.room_code} {room.host_level} {room.gamemode}".lower()
                if not query or query in hay:
                    rooms.append(room)
            self.online_results_scroll.set_visible(bool(rooms))
            if not rooms:
                self.online_empty_row.set_visible(True)
                if rhost:
                    if reachable is False:
                        self.online_empty_row.set_title(esc(f"Could not reach relay {rhost}:{rport}"))
                        self.online_empty_row.set_subtitle(esc("Verify the hostname/IP and ensure UDP port 27779 is open on the relay server."))
                    elif query:
                        self.online_empty_row.set_title(esc(f"No servers match '{query}'"))
                        self.online_empty_row.set_subtitle(esc("Clear the search filter to see all public online lobbies."))
                    else:
                        self.online_empty_row.set_title(esc(f"No public lobbies active on {rhost}:{rport}"))
                        self.online_empty_row.set_subtitle(esc("Host a public lobby from Host Game, or enter a room code."))
                return
            self.online_empty_row.set_visible(False)
            for room in rooms:
                title_text = room.server_name or f"{room.host_name}'s Online Room"
                row = Adw.ActionRow(
                    title=esc(title_text),
                    subtitle=esc(f"Host: {room.host_name} • Code: {room.room_code} • World: {room.host_level}"),
                )
                dot = Gtk.Box(valign=Gtk.Align.CENTER, css_classes=["psy-live-dot"])
                row.add_prefix(dot)
                badges = Gtk.Box(spacing=6, valign=Gtk.Align.CENTER)
                if room.has_password:
                    lock_ic = Gtk.Image.new_from_icon_name("changes-prevent-symbolic")
                    lock_ic.set_tooltip_text("Password Protected")
                    badges.append(lock_ic)
                    badges.append(make_pill("Locked", "psy-pill-warn"))
                _gm_names = {gid: glbl for gid, glbl in GAMEMODES}
                badges.append(make_pill(_gm_names.get(room.gamemode, room.gamemode.replace("_", " ").title()), "psy-pill-accent"))
                badges.append(make_pill(f"{room.player_count}/{room.max_players}"))
                row.add_suffix(badges)
                btn = make_button(
                    "Join",
                    lambda r=room, h=rhost, p=rport: self._on_join_online_room(r, h, p),
                    styles=("suggested-action", "pill"),
                )
                btn.set_valign(Gtk.Align.CENTER)
                if not room.joinable:
                    btn.set_label("Other Version")
                    row.set_tooltip_text(OTHER_VERSION_MESSAGE)
                    row.set_sensitive(False)
                row.add_suffix(btn)
                self.online_results_group.add(row)
                self._online_rows.append(row)

        def _prompt_password_for_server(self, label: str, on_submit) -> None:
            dlg = Adw.AlertDialog(
                heading="Password Required",
                body=f"'{label}' is password protected. Enter the server password to join.",
            )
            pw_entry = Gtk.PasswordEntry(show_peek_icon=True, placeholder_text="Server password")
            dlg.set_extra_child(pw_entry)
            dlg.add_response("cancel", "Cancel")
            dlg.add_response("join", "Join Server")
            dlg.set_response_appearance("join", Adw.ResponseAppearance.SUGGESTED)
            dlg.set_default_response("join")

            def on_resp(_d, resp):
                if resp == "join":
                    pw = pw_entry.get_text().strip()
                    if not pw:
                        self.show_toast("Please enter a password to join this server.")
                        return
                    on_submit(pw)

            def on_pw_enter(_entry):
                pw = pw_entry.get_text().strip()
                if not pw:
                    self.show_toast("Please enter a password to join this server.")
                    return
                dlg.close()
                on_submit(pw)

            pw_entry.connect("activate", on_pw_enter)
            dlg.connect("response", on_resp)
            dlg.present(self)

        def _prompt_password_and_join(self, room: RelayLobby, rhost: str, rport: int, target_level: str) -> None:
            self._prompt_password_for_server(
                room.server_name or room.room_code,
                lambda pw: self._launch_client(
                    room.host_ip, room.game_port, target_level, rhost, rport, room.room_code, password=pw
                ),
            )

        def _on_join_online_room(self, room: RelayLobby, rhost: str, rport: int) -> None:
            lvl = room.host_level.strip()
            target_level = (
                lvl if (lvl and lvl.upper() != "MENU" and not lvl.upper().startswith("ST")) else ""
            )
            if room.has_password:
                self._prompt_password_and_join(room, rhost, rport, target_level)
                return
            self._launch_client(room.host_ip, room.game_port, target_level, rhost, rport, room.room_code)

        def _on_join_lan_lobby(self, lobby: LanLobby) -> None:
            lvl = lobby.host_level.strip()
            target_level = (
                lvl if (lvl and lvl.upper() != "MENU" and not lvl.upper().startswith("ST")) else ""
            )
            existing_pw = self.join_password_row.get_text().strip()
            if lobby.has_password and not existing_pw:
                self._prompt_password_for_server(
                    lobby.server_name or f"{lobby.host_name}'s Lobby",
                    lambda pw: self._launch_client(lobby.host_ip, lobby.game_port, target_level, password=pw),
                )
                return
            self._launch_client(
                lobby.host_ip,
                lobby.game_port,
                target_level,
                password=existing_pw,
            )

        def _validate_public_text(self, label: str, value: str) -> bool:
            from .content_filter import valid_public_name
            limit = 48 if label == "Server Name" else 32
            if not valid_public_name(value, limit):
                self.show_toast(f"{label} must fit in {limit} UTF-8 bytes and contain visible characters without |.", timeout=5)
                return False
            if value and self.word_filter.contains_blocked(value):
                self.show_toast(f"{label} contains blocked language. Please choose a different name.", timeout=5)
                return False
            return True

        def _on_menu_launch(self, *_args) -> None:
            self._launch_hosting("menu")

        def _on_host_launch(self, *_args) -> None:
            self._launch_hosting("host")

        def _launch_hosting(self, mode: str) -> None:
            """Starts the game with the Host Game settings. In "menu" mode the Host door uses them."""
            self._save_prefs_from_ui()
            player_name = self._get_player_name()
            server_name = self.host_server_name_row.get_text().strip()
            rcode = self.host_room_row.get_text().strip()
            if not (
                self._validate_public_text("Player Name", player_name)
                and self._validate_public_text("Server Name", server_name)
                and self._validate_public_text("Room Code", rcode)
            ):
                return
            rhost, rport = "", 27779
            final_room = ""
            is_public = False
            if self._host_conn_mode == "relay":
                raw_relay = self.active_directory_server()
                parsed_relay = parse_host_port(raw_relay, 27779)
                if not parsed_relay:
                    err = explain_relay_error(raw_relay)
                    self.host_relay_status_row.set_subtitle(esc(err))
                    self._set_pill_style(self.host_relay_status_pill, "Invalid Address", "psy-pill-error")
                    if hasattr(self, "host_adv_expander"):
                        self.host_adv_expander.set_expanded(True)
                    self.show_toast(err, timeout=5)
                    return
                rhost, rport = parsed_relay
                self._record_recent_relay(f"{rhost}:{rport}")
                if not rcode:
                    rcode = generate_room_code()
                    self.host_room_row.set_text(rcode)
                clean_rc = "".join(ch for ch in rcode if ch.isalnum() or ch in "_-")[:32]
                if len(clean_rc) < 2 or clean_rc.isdigit():
                    self.show_toast("Room Code must be 2-32 letters/numbers (and not all digits, e.g. CAMP-482).", timeout=5)
                    return
                final_room = clean_rc
                is_public = self.host_public_row.get_active()
            elif mode == "menu":
                # No room, so the Host door starts as a local game. The Join door still needs the server.
                parsed_relay = parse_host_port(self.active_directory_server(), 27779)
                if parsed_relay:
                    rhost, rport = parsed_relay
                is_public = self.host_public_row.get_active()
            mode_id = GAMEMODES[self.host_mode_row.get_selected()][0]
            is_coop = mode_id == "coop"
            free_roam = self.free_roam_override_row.get_active()
            slot_idx = self.save_slot_row.get_selected()
            save_slot = self._save_slot_options[slot_idx][0] if (is_coop and 0 <= slot_idx < len(self._save_slot_options)) else ""
            cfg = LauncherConfig(
                mode=mode,
                host="127.0.0.1",
                port=self._current_host_port(),
                name=player_name,
                character=self._selected_char_id,
                gamemode=mode_id,
                skip_intro=self.skip_intro_row.get_active() if is_coop else True,
                keep_cutscenes=self.keep_cutscenes_row.get_active() if is_coop else False,
                start_level="CAMA" if (is_coop and not free_roam) else ("LLLL" if mode_id == "boss_rush" else self._current_start_level_code()),
                relay_host=rhost,
                relay_port=rport,
                room_code=final_room,
                server_name=server_name or f"{player_name}'s Lobby",
                lobby_password=self.host_password_row.get_text().strip(),
                public_listing=is_public,
                unlock_all_powers=self.unlock_all_powers_row.get_active() if is_coop else True,
                unlock_all_items=self.unlock_all_items_row.get_active() if is_coop else True,
                hub_warp_portal=free_roam if is_coop else True,
                show_story_intro=self.show_story_intro_row.get_active() if is_coop else False,
                free_roam_override=free_roam if is_coop else True,
                coop_save_slot=save_slot,
                hide_time_sec=HIDE_TIME_OPTIONS[self.hide_time_row.get_selected()][0],
                round_time_sec=ROUND_TIME_OPTIONS[self.round_time_row.get_selected()][0],
                caught_join_seekers=self.caught_join_row.get_active(),
                initial_seekers=SEEKER_COUNT_OPTIONS[self.initial_seekers_row.get_selected()][0],
                seeker_start_map=self._current_seeker_map_code(),
                tag_shield_sec=TAG_SHIELD_OPTIONS[self.tag_shield_row.get_selected()][0],
                score_goal=SCORE_GOAL_OPTIONS[self.score_goal_row.get_selected()][0],
                player_collision=self.player_collision_row.get_active(),
                friendly_fire=self.friendly_fire_row.get_active(),
                enemy_damage_pct=self._enemy_dmg_opts[self.enemy_dmg_row.get_selected()][0],
                enemy_health_pct=self._enemy_hp_opts[self.enemy_hp_row.get_selected()][0],
                enemy_speed_pct=self._enemy_spd_opts[self.enemy_spd_row.get_selected()][0],
                gravity_pct=self._gravity_opts[self.gravity_row.get_selected()][0],
                player_speed_pct=self._player_spd_opts[self.player_spd_row.get_selected()][0],
                player_scale_pct=self._player_scale_opts[self.player_scale_row.get_selected()][0],
                one_hit_ko=self.one_hit_ko_row.get_active(),
                enemies_attack=self.enemies_attack_row.get_active(),
                attack_passive_animals=self.attack_passive_animals_row.get_active(),
                peaceful_aggressive_animals=self.peaceful_aggressive_animals_row.get_active(),
                coop_revive=self.coop_revive_row.get_active() if (is_coop or mode_id == "boss_rush") else False,
                shared_healing=self.shared_healing_row.get_active() if (is_coop or mode_id == "boss_rush") else False,
                show_radar=self.show_radar_row.get_active(),
                compact_hud=self.compact_hud_row.get_active(),
                dedicated_host=self.dedicated_host_row.get_active() or self.dedicated_server_row.get_active(),
                dedicated_server=self.dedicated_server_row.get_active(),
            )
            self._do_launch(cfg)

        def _on_join_launch(self, *_args) -> None:
            raw = self.join_code_row.get_text().strip()
            pw = self.join_password_row.get_text().strip()
            if not raw:
                self.show_toast("Click Join on a public or LAN lobby, or enter a Room Code (e.g. CAMP-571), Invite, or IP:Port.")
                return
            info = self._refresh_join_code_classification()
            if info.kind in ("invite_code", "direct_ip") and info.ready:
                if not pw:
                    for lan in self.scanner.poll():
                        if lan.host_ip == info.host and lan.game_port == info.port and lan.has_password:
                            self._prompt_password_for_server(
                                lan.server_name or f"{lan.host_name}'s Lobby",
                                lambda p: self._launch_client(info.host, info.port, "", password=p),
                            )
                            return
                self._launch_client(info.host, info.port, "", password=pw)
                return
            if info.kind == "room_code":
                if info.ready:
                    relay_host, relay_port = self._online_relay_target
                    if (info.host.lower(), info.port) == (relay_host.lower(), relay_port):
                        for rm in self._online_rooms_cache:
                            if rm.room_code.lower() != info.room_code.lower():
                                continue
                            if not rm.joinable:
                                self.show_toast(OTHER_VERSION_MESSAGE, timeout=5)
                                return
                            if rm.has_password and not pw:
                                self._prompt_password_for_server(
                                    rm.server_name or rm.room_code,
                                    lambda p: self._launch_client(
                                        info.host, info.port, "", info.host, info.port, info.room_code, password=p,
                                        host_fingerprint=info.host_fingerprint,
                                    ),
                                )
                                return
                    self._launch_client(
                        info.host, info.port, "", info.host, info.port, info.room_code, password=pw,
                        host_fingerprint=info.host_fingerprint,
                    )
                    return
                if hasattr(self, "join_adv_expander"):
                    self.join_adv_expander.set_expanded(True)
                err = explain_relay_error(self.active_directory_server())
                self.show_toast(f"Room '{info.room_code}' needs a PsyNet server: {err}", timeout=5)
                return
            self.show_toast(info.summary, timeout=5)

        def _launch_client(
            self,
            ip: str,
            port: int,
            start_level: str = "",
            relay_host: str = "",
            relay_port: int = 27779,
            room_code: str = "",
            password: str = "",
            host_fingerprint: str = "",
        ) -> None:
            self._save_prefs_from_ui()
            join_name = self._get_player_name()
            if not self._validate_public_text("Player Name", join_name):
                return
            cfg = LauncherConfig(
                mode="client",
                host=ip,
                port=port,
                name=join_name,
                character=self._selected_char_id,
                gamemode="coop",
                skip_intro=True,
                keep_cutscenes=False,
                start_level=start_level,
                relay_host=relay_host,
                relay_port=relay_port,
                room_code=room_code,
                host_fingerprint=host_fingerprint,
                lobby_password=password,
                show_radar=self.show_radar_row.get_active(),
                compact_hud=self.compact_hud_row.get_active(),
            )
            self._do_launch(cfg)

        def _do_launch(self, cfg: LauncherConfig) -> None:
            game_dir = resolve_game_dir(self.dir_row.get_text().strip())
            try:
                cfg.relay_only = self.relay_only_row.get_active()
                proc = launch_psychonauts(game_dir, cfg)
                log_role = cfg.mode if cfg.mode in ("host", "client") else "standby"
                log_path = Path.home() / ".local" / "share" / "psycoopdx" / f"game-{log_role}.log"
                GLib.timeout_add(750, self._check_launch_health, proc, log_path)
                if cfg.mode == "menu":
                    self.show_toast("Psychonauts launched! Walk to a door in the main menu to host or join.", timeout=5)
                elif cfg.mode == "host":
                    if cfg.relay_host and cfg.room_code:
                        self.show_toast(
                            f"Hosting online room {cfg.room_code} via {cfg.relay_host}:{cfg.relay_port} - Psychonauts launched!",
                            timeout=5,
                        )
                    else:
                        self.show_toast(f"Hosting on UDP {cfg.port} - Psychonauts launched!", timeout=4)
                else:
                    if cfg.relay_host and cfg.room_code:
                        self.show_toast(
                            f"Joining online room {cfg.room_code} via {cfg.relay_host}:{cfg.relay_port} - Psychonauts launched!",
                            timeout=5,
                        )
                    else:
                        self.show_toast(f"Joining {cfg.host}:{cfg.port} - Psychonauts launched!", timeout=4)
            except Exception as exc:
                self.show_toast(f"Launch failed: {exc}", timeout=6)

        def _check_launch_health(self, proc, log_path: Path) -> bool:
            rc = proc.poll()
            if rc is not None and rc != 0:
                detail = ""
                try:
                    if log_path.is_file():
                        lines = [ln.strip() for ln in log_path.read_text(encoding="utf-8", errors="replace").splitlines() if ln.strip()]
                        if lines:
                            detail = f": {lines[-1][:180]}"
                except OSError:
                    pass
                self.show_toast(f"Psychonauts failed to start (exit {rc}){detail}", timeout=8)
            return False

    class PsyCoopApp(Adw.Application):
        def __init__(self, game_dir: Path, pending_join: str | None = None):
            super().__init__(
                application_id=APP_ID,
                flags=Gio.ApplicationFlags.HANDLES_COMMAND_LINE,
            )
            self.game_dir = game_dir
            self._pending_join = pending_join

        def _apply_theme_and_css(self, prefs: dict) -> None:
            display = Gdk.Display.get_default()
            css = Gtk.CssProvider()
            css_path = Path(__file__).resolve().parent / "style.css"
            if css_path.is_file():
                css.load_from_path(str(css_path))
                Gtk.StyleContext.add_provider_for_display(
                    display, css, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION
                )

            dyn = Gtk.CssProvider()
            dyn.load_from_string(_build_dynamic_char_css())
            Gtk.StyleContext.add_provider_for_display(
                display, dyn, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION
            )

            theme = theme_override or prefs.get("theme", "system")
            scheme = {
                "light": Adw.ColorScheme.FORCE_LIGHT,
                "dark": Adw.ColorScheme.FORCE_DARK,
            }.get(theme, Adw.ColorScheme.DEFAULT)
            Adw.StyleManager.get_default().set_color_scheme(scheme)

        def _ensure_window(self) -> PsyCoopWindow:
            win = self.props.active_window
            if not win:
                prefs = load_launcher_prefs()
                self._apply_theme_and_css(prefs)
                win = PsyCoopWindow(self, self.game_dir, prefs)
                win.start_discord_join()
            return win

        def do_activate(self):
            win = self._ensure_window()
            if self._pending_join:
                inv = self._pending_join
                self._pending_join = None
                win.apply_join_invite(inv)
            win.present()
            if start_error:
                win.show_toast(f"Couldn't start Psychonauts: {start_error}", timeout=10)

        def do_command_line(self, command_line):
            cli_args = command_line.get_arguments()[1:]
            forwarded_join: str | None = None
            i = 0
            while i < len(cli_args):
                tok = cli_args[i]
                if tok == "--join" and i + 1 < len(cli_args):
                    forwarded_join = cli_args[i + 1]
                    i += 2
                    continue
                if discord_join.is_discord_launch_arg(tok):
                    # Discord started us for a Join; the invite arrives over Discord's socket
                    pass
                elif tok.startswith("--join="):
                    forwarded_join = tok.split("=", 1)[1]
                elif not tok.startswith("-"):
                    forwarded_join = tok
                i += 1
            win = self._ensure_window()
            invite_to_apply = forwarded_join or self._pending_join
            self._pending_join = None
            if invite_to_apply:
                win.apply_join_invite(invite_to_apply)
            win.present()
            return 0

    app = PsyCoopApp(resolve_game_dir(initial_game_dir), pending_join=initial_join)
    app_argv = [sys.argv[0]]
    if initial_join:
        app_argv.extend(["--join", initial_join])
    return app.run(app_argv)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="PsyCoopDX Lobby Launcher for Psychonauts")
    parser.add_argument("--game-dir", default=None, help="Path to Psychonauts installation directory")
    parser.add_argument("--theme", choices=("system", "light", "dark"), default=None, help="Override color scheme")
    parser.add_argument("--join", default=None, help="Pre-fill Join Lobby with an Online Invite, psycoop:// URI, or PSY code")
    parser.add_argument("uri", nargs="?", default=None, help="Optional psycoop:// invite URI or room invite")
    parser.add_argument("--discord-join", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("--launcher", action="store_true", help="Open the launcher window instead of starting the game")
    args = parser.parse_args(argv)
    discord_launch = bool(args.discord_join or (args.uri and discord_join.is_discord_launch_arg(args.uri)))
    uri = None if (args.uri and discord_join.is_discord_launch_arg(args.uri)) else args.uri
    join_arg = args.join or uri
    # Without --launcher, start the game on its own multiplayer menu, after any update the player
    # wants (starter.py). A psycoop:// link or --join goes to the game too, which joins it from the
    # menu. A join from Discord still opens the window, because its invite arrives later over IPC.
    start_error = None
    if not (args.launcher or discord_launch):
        from . import starter

        if starter.update_if_wanted():
            return 0
        start_error = starter.start_game(args.game_dir, join_arg)
        if start_error is None:
            return 0
    return run_gui(args.game_dir, theme_override=args.theme, initial_join=join_arg, start_error=start_error)


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
