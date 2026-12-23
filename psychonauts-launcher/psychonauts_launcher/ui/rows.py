"""Settings rows that more than one page uses."""
from __future__ import annotations

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("Adw", "1")
from gi.repository import Adw, Gtk, Pango  # noqa: E402


def make_combo_row(
    title: str,
    items: list[str],
    subtitle: str = "",
) -> Adw.ComboRow:
    """Create an Adw.ComboRow whose selected value and subtitle never clip awkwardly."""
    row = Adw.ComboRow(
        title=title,
        subtitle=subtitle,
        model=Gtk.StringList.new(items),
        title_lines=0,
        subtitle_lines=0,
    )

    # Render the closed selected value without truncation so options stay readable
    sel_factory = Gtk.SignalListItemFactory()

    def _on_setup(_f, list_item: Gtk.ListItem) -> None:
        lbl = Gtk.Label(xalign=1.0)
        lbl.set_ellipsize(Pango.EllipsizeMode.NONE)
        lbl.set_single_line_mode(True)
        list_item.set_child(lbl)

    def _on_bind(_f, list_item: Gtk.ListItem) -> None:
        item = list_item.get_item()
        lbl = list_item.get_child()
        if item is not None and lbl is not None:
            lbl.set_label(item.get_string())

    sel_factory.connect("setup", _on_setup)
    sel_factory.connect("bind", _on_bind)
    row.set_factory(sel_factory)
    return row
