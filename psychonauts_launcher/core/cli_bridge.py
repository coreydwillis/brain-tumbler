"""JSON CLI bridge for Psychonauts Launcher's native macOS (SwiftUI) and Windows (WPF) UIs."""
from __future__ import annotations

import argparse
import json
from dataclasses import asdict
from pathlib import Path
from typing import Any

from .settings import (
    DisplaySettings,
    display_settings_path,
    find_game_dir,
    is_valid_game_dir,
    launch_psychonauts,
    load_display_settings,
    load_launcher_config,
    save_display_settings,
    save_launcher_config,
)


def _emit(ok: bool, data: Any = None, error: str = "") -> int:
    print(json.dumps({"ok": ok, "data": data} if ok else {"ok": False, "error": error}))
    return 0 if ok else 1


def _cmd_load(_args: argparse.Namespace) -> Any:
    cfg = load_launcher_config()
    if not is_valid_game_dir(cfg.get("game_dir")):
        found = find_game_dir()
        if found:
            cfg["game_dir"] = str(found)
            save_launcher_config(cfg)
    gdir = cfg.get("game_dir") or None
    ini = display_settings_path(gdir)
    s = load_display_settings(ini)
    return {
        "settings": asdict(s),
        "config": cfg,
        "ini_path": str(ini),
        "valid_game": is_valid_game_dir(gdir),
    }


def _cmd_save(args: argparse.Namespace) -> Any:
    payload = json.loads(args.json_payload)
    cfg = load_launcher_config()
    if "game_dir" in payload:
        cfg["game_dir"] = str(payload["game_dir"] or "")
    if "extra_args" in payload:
        cfg["extra_args"] = str(payload["extra_args"] or "")
    save_launcher_config(cfg)

    s = DisplaySettings(
        screen_width=int(payload.get("screen_width", 1920)),
        screen_height=int(payload.get("screen_height", 1080)),
        fullscreen=bool(payload.get("fullscreen", True)),
        vsync=bool(payload.get("vsync", True)),
        fsaa=bool(payload.get("fsaa", True)),
        fsfx=bool(payload.get("fsfx", True)),
        advanced_shading=bool(payload.get("advanced_shading", True)),
        shadows=bool(payload.get("shadows", True)),
        gamma_correction=float(payload.get("gamma_correction", 1.0)),
    )
    gdir = cfg.get("game_dir") or None
    ini = save_display_settings(s, path=display_settings_path(gdir), game_dir=gdir)
    return {"ini_path": str(ini), "valid_game": is_valid_game_dir(gdir)}


def _cmd_play(_args: argparse.Namespace) -> Any:
    cfg = load_launcher_config()
    gdir = cfg.get("game_dir") or ""
    if not is_valid_game_dir(gdir):
        raise RuntimeError("Choose your Psychonauts install folder first.")
    ini = display_settings_path(gdir)
    s = load_display_settings(ini)
    proc = launch_psychonauts(Path(gdir), settings=s, extra_args=cfg.get("extra_args", ""))
    return {"pid": proc.pid}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="psychonauts-bridge")
    sub = parser.add_subparsers(dest="cmd", required=True)
    sub.add_parser("load").set_defaults(fn=_cmd_load)
    p_save = sub.add_parser("save")
    p_save.add_argument("json_payload")
    p_save.set_defaults(fn=_cmd_save)
    sub.add_parser("play").set_defaults(fn=_cmd_play)

    args = parser.parse_args(argv)
    try:
        return _emit(True, args.fn(args))
    except Exception as exc:
        return _emit(False, error=str(exc))


if __name__ == "__main__":
    raise SystemExit(main())
