"""What the launcher can tell about its own Flatpak from inside the sandbox."""

from __future__ import annotations

import configparser
from pathlib import Path
from typing import Callable

ROOT = Path("/")
# Where the app is installed from. The page has a button for each branch
INSTALL_PAGE = "https://coreydwillis.github.io/brain-tumbler/linux.html"
PORTAL = "org.freedesktop.portal.Flatpak"
RUNNING, EMPTY, DONE, FAILED = range(4)  # The portal's names for how an update is going
COMPAT = "org.freedesktop.Platform.Compat.i386//25.08"


def is_flatpak(root: Path = ROOT) -> bool:
    return (root / ".flatpak-info").is_file()


def branch(root: Path = ROOT) -> str:
    """stable for official versions, or beta for test versions. Both can be installed side by side."""
    info = configparser.ConfigParser(interpolation=None, strict=False)
    try:
        info.read_string((root / ".flatpak-info").read_text(encoding="utf-8"))
    except (OSError, UnicodeDecodeError, configparser.Error):
        return "stable"
    return info.get("Instance", "branch", fallback="stable")


def _drivers(folder: Path) -> set[str]:
    try:
        return {d.name for d in folder.iterdir() if d.is_dir() and any(d.iterdir())}
    except OSError:
        return set()


def missing_parts(root: Path = ROOT) -> list[str]:
    """The parts from Flathub that the 32-bit game needs and that aren't installed.

    Flatpak only looks for an app's extensions where the app came from. This one doesn't come from Flathub,
    so they're missing unless another app brought them.
    """
    if not is_flatpak(root):
        return []
    lib32 = root / "app/lib/i386-linux-gnu"
    missing = [] if (lib32 / "ld-linux.so.2").exists() else [COMPAT]
    wanted = _drivers(root / "usr/lib/x86_64-linux-gnu/GL")
    have = _drivers(lib32 / "GL")
    # NVIDIA's own driver has to match the 64-bit one that Flatpak already installed
    nvidia = sorted(name for name in wanted if name.startswith("nvidia-"))
    missing += [f"org.freedesktop.Platform.GL32.{name}//1.4" for name in nvidia if name not in have]
    if "default" not in have:
        missing.append("org.freedesktop.Platform.GL32.default//25.08")
    return missing


def install_command(parts: list[str]) -> str:
    return "flatpak install flathub " + " ".join(parts)


class NoUpdate(RuntimeError):
    """The place this copy was installed from has nothing newer, or it came from a file that names no place."""


def update_problem(name: str, message: str) -> str:
    """What to tell the player when Flatpak refuses an update."""
    if name.endswith(".NotSupported"):
        return "This version needs new permissions, so update it in your app store."
    if name.endswith(".AccessDenied"):
        return "Your desktop doesn't let this app update itself. Allow it in the privacy settings, or update in your app store."
    return message or "Flatpak couldn't install the update."


def percent(info: dict) -> int:
    """How much of the whole update is done. Flatpak counts each part, such as the app and its runtime, by itself."""
    parts = max(info.get("n_ops", 1), 1)
    return min(100, (info.get("op", 0) * 100 + info.get("progress", 0)) // parts)


def install_update(on_progress: Callable[[int], None] | None = None) -> None:
    """Asks Flatpak to update this app from where it was installed, and waits until that's done.

    The desktop asks the player for permission the first time. The running copy stays as it is until restart().
    Call it from a thread of its own.
    """
    from gi.repository import Gio, GLib

    context = GLib.MainContext.new()
    context.push_thread_default()
    try:
        # A connection of its own, so its signals arrive here and not in the window's thread
        bus = Gio.DBusConnection.new_for_address_sync(
            Gio.dbus_address_get_for_bus_sync(Gio.BusType.SESSION, None),
            Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
        loop = GLib.MainLoop.new(context, False)
        result: dict = {}

        def on_signal(_bus, _sender, _path, _iface, _signal, params) -> None:
            info = params.unpack()[0]
            if info.get("status", RUNNING) != RUNNING:
                result.update(info)
                loop.quit()
            elif on_progress:
                on_progress(percent(info))

        def on_closed(*_args) -> None:
            result.update(status=FAILED, error_message="The connection to Flatpak was lost.")
            loop.quit()

        def call(path: str, iface: str, method: str, args: GLib.Variant) -> tuple:
            return bus.call_sync(PORTAL, path, iface, method, args, None, Gio.DBusCallFlags.NONE, -1, None).unpack()

        monitor = call("/org/freedesktop/portal/Flatpak", PORTAL, "CreateUpdateMonitor", GLib.Variant("(a{sv})", ({},)))[0]
        iface = f"{PORTAL}.UpdateMonitor"
        bus.signal_subscribe(PORTAL, iface, "Progress", monitor, None, Gio.DBusSignalFlags.NONE, on_signal)
        bus.connect("closed", on_closed)
        call(monitor, iface, "Update", GLib.Variant("(sa{sv})", ("", {})))
        loop.run()
        if not bus.is_closed():
            call(monitor, iface, "Close", GLib.Variant("()", ()))
            bus.close_sync(None)
    finally:
        context.pop_thread_default()
    if result["status"] == EMPTY:
        raise NoUpdate
    if result["status"] == FAILED:
        raise RuntimeError(update_problem(result.get("error", ""), result.get("error_message", "")))


def restart(command: list[str]) -> None:
    """Starts the installed version of this app, which isn't the running one after an update. Quit right after."""
    from gi.repository import Gio, GLib

    latest_version = 2
    # A second copy would only bring this window to the front, so it waits for this one to close
    argv = ["sh", "-c", 'sleep 1; exec "$@"', "sh", *command]
    args = GLib.Variant("(ayaaya{uh}a{ss}ua{sv})", (
        b"/\0", [arg.encode() + b"\0" for arg in argv], {}, {}, latest_version, {}))
    Gio.bus_get_sync(Gio.BusType.SESSION, None).call_sync(
        PORTAL, "/org/freedesktop/portal/Flatpak", PORTAL, "Spawn", args, None, Gio.DBusCallFlags.NONE, -1, None)
