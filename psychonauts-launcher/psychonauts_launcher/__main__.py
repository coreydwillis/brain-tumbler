"""CLI entrypoint: psychonauts-launcher [--game-dir PATH]."""
from __future__ import annotations

import argparse
import os
import sys
from pathlib import Path

from . import APP_ID, APP_NAME


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="psychonauts-launcher", description=APP_NAME)
    parser.add_argument("--game-dir", help="Path to your Psychonauts install directory.")
    args, remaining = parser.parse_known_args(argv)

    # GTK4's default Vulkan renderer can render a blank window on KDE Plasma Wayland
    # when --device=dri is enabled in the Flatpak for 3D game rendering. Cairo renders
    # the settings UI reliably across all GPUs while Psychonauts still gets full DRI.
    os.environ.setdefault("GSK_RENDERER", "cairo")

    import gi

    gi.require_version("Gtk", "4.0")
    gi.require_version("Adw", "1")
    from gi.repository import Adw, Gio  # noqa: E402

    from .ui.window import PsychonautsWindow  # noqa: E402

    initial_dir = Path(args.game_dir).expanduser().resolve() if args.game_dir else None

    class App(Adw.Application):
        def __init__(self) -> None:
            super().__init__(application_id=APP_ID, flags=Gio.ApplicationFlags.DEFAULT_FLAGS)
            self.connect("activate", self.on_activate)

        def on_activate(self, _app: Adw.Application) -> None:
            win = self.get_active_window()
            if win:
                win.present()
                return
            PsychonautsWindow(self, initial_game_dir=initial_dir).present()

    return App().run([sys.argv[0], *remaining])


if __name__ == "__main__":
    raise SystemExit(main())
