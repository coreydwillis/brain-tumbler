"""JSON CLI bridge for Psychonauts Launcher's native macOS (SwiftUI) and Windows (WPF) UIs."""
from __future__ import annotations

import argparse
import json
from dataclasses import asdict
from pathlib import Path
from typing import Any

from .controls import (
    GAMEPAD_OPTIONS,
    INPUT_ACTIONS,
    KEYBOARD_MOUSE_OPTIONS,
    ControlSettings,
)
from .fixes import (
    ModernizationFixes,
    apply_linux_openal_fix,
    apply_profile_fixes,
    find_profile_inis,
    list_profile_names,
)
from .gameplay import GameplaySettings, load_gameplay_settings
from .settings import (
    DisplaySettings,
    current_os,
    display_settings_path,
    find_game_dir,
    is_valid_game_dir,
    launch_psychonauts,
    load_control_settings,
    load_display_settings,
    load_launcher_config,
    load_modernization_fixes,
    save_display_settings,
    save_launcher_config,
    sync_fixes_from_controls,
)
from .updater import ReleaseUpdate, can_self_install, check_for_update, install_update, wants_test_versions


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
    fixes = load_modernization_fixes(cfg)
    controls = load_control_settings(cfg, data_dir=ini.parent, game_dir=gdir)
    if isinstance(cfg.get("controls"), dict):
        apply_profile_fixes(fixes, data_dir=ini.parent, game_dir=gdir, controls=controls)
    profiles = find_profile_inis(data_dir=ini.parent, game_dir=gdir)
    profile_names = list_profile_names(data_dir=ini.parent, game_dir=gdir)
    return {
        "settings": asdict(s),
        "fixes": fixes.to_dict(),
        "gameplay": load_gameplay_settings(cfg).to_dict(),
        "controls": controls.to_dict(),
        "control_catalog": {
            "actions": [
                {"key": key, "label": label, "group": grp}
                for key, label, grp in INPUT_ACTIONS
            ],
            "keyboard_options": [
                {"token": tok, "label": lbl} for tok, lbl in KEYBOARD_MOUSE_OPTIONS
            ],
            "gamepad_options": [
                {"token": tok, "label": lbl} for tok, lbl in GAMEPAD_OPTIONS
            ],
        },
        "config": cfg,
        "os": current_os(),
        "ini_path": str(ini),
        "valid_game": is_valid_game_dir(gdir),
        "profiles_found": len(profiles),
        "profile_names": profile_names,
    }


def _cmd_save(args: argparse.Namespace) -> Any:
    payload = json.loads(args.json_payload)
    cfg = load_launcher_config()
    if "game_dir" in payload:
        cfg["game_dir"] = str(payload["game_dir"] or "")
    if "extra_args" in payload:
        cfg["extra_args"] = str(payload["extra_args"] or "")
    if "multiplayer" in payload:
        cfg["multiplayer"] = bool(payload["multiplayer"])

    merged_fixes = ModernizationFixes.from_dict(
        cfg.get("fixes") if isinstance(cfg.get("fixes"), dict) else None
    )
    if isinstance(payload.get("fixes"), dict):
        raw_merged = merged_fixes.to_dict()
        raw_merged.update(payload["fixes"])
        merged_fixes = ModernizationFixes.from_dict(raw_merged)

    saved_controls: ControlSettings | None = None
    if isinstance(payload.get("controls"), dict):
        saved_controls = ControlSettings.from_dict(payload["controls"])
        sync_fixes_from_controls(merged_fixes, saved_controls)
        cfg["controls"] = saved_controls.to_dict()
    elif isinstance(cfg.get("controls"), dict):
        saved_controls = ControlSettings.from_dict(cfg["controls"])
        if isinstance(payload.get("fixes"), dict):
            if "uninvert_camera" in payload["fixes"]:
                uninv = bool(payload["fixes"]["uninvert_camera"])
                saved_controls.modern_cam_horiz = uninv
                saved_controls.modern_cam_vert = uninv
            if "disable_smart_camera" in payload["fixes"]:
                saved_controls.auto_center_camera = not bool(payload["fixes"]["disable_smart_camera"])
            cfg["controls"] = saved_controls.to_dict()

    if isinstance(payload.get("gameplay"), dict):
        merged_gameplay = load_gameplay_settings(cfg).to_dict()
        merged_gameplay.update(payload["gameplay"])
        cfg["gameplay"] = GameplaySettings.from_dict(merged_gameplay).to_dict()

    cfg["fixes"] = merged_fixes.to_dict()
    save_launcher_config(cfg)

    s = DisplaySettings(
        screen_width=int(payload.get("screen_width", 1920)),
        screen_height=int(payload.get("screen_height", 1080)),
        fullscreen=bool(payload.get("fullscreen", True)),
        vsync=bool(payload.get("vsync", False)),
        fsaa=bool(payload.get("fsaa", True)),
        fsfx=bool(payload.get("fsfx", True)),
        advanced_shading=bool(payload.get("advanced_shading", True)),
        shadows=bool(payload.get("shadows", True)),
        gamma_correction=float(payload.get("gamma_correction", 1.0)),
    )
    gdir = cfg.get("game_dir") or None
    ini = save_display_settings(s, path=display_settings_path(gdir), game_dir=gdir)
    modified, total = apply_profile_fixes(
        merged_fixes,
        data_dir=ini.parent,
        game_dir=gdir,
        controls=saved_controls,
    )
    return {
        "ini_path": str(ini),
        "valid_game": is_valid_game_dir(gdir),
        "profiles_patched": modified,
        "profiles_found": total,
        "profile_names": list_profile_names(data_dir=ini.parent, game_dir=gdir),
    }


def _cmd_apply_fixes(_args: argparse.Namespace) -> Any:
    cfg = load_launcher_config()
    gdir = cfg.get("game_dir") or None
    ini = display_settings_path(gdir)
    fixes = load_modernization_fixes(cfg)
    saved_controls = (
        ControlSettings.from_dict(cfg["controls"])
        if isinstance(cfg.get("controls"), dict)
        else None
    )
    modified, total = apply_profile_fixes(
        fixes,
        data_dir=ini.parent,
        game_dir=gdir,
        controls=saved_controls,
    )
    openal_msg = ""
    if current_os() == "linux" and gdir and is_valid_game_dir(gdir):
        _, openal_msg = apply_linux_openal_fix(gdir, fixes.linux_use_system_openal)
    return {
        "modified": modified,
        "total": total,
        "profile_names": list_profile_names(data_dir=ini.parent, game_dir=gdir),
        "openal": openal_msg,
    }


def _cmd_play(_args: argparse.Namespace) -> Any:
    cfg = load_launcher_config()
    gdir = cfg.get("game_dir") or ""
    if not is_valid_game_dir(gdir):
        raise RuntimeError("Choose your Psychonauts install folder first.")
    ini = display_settings_path(gdir)
    s = load_display_settings(ini)
    fixes = load_modernization_fixes(cfg)
    proc = launch_psychonauts(Path(gdir), settings=s, extra_args=cfg.get("extra_args", ""), fixes=fixes)
    return {"pid": proc.pid}


def _cmd_check_update(_args: argparse.Namespace) -> Any:
    upd = check_for_update(include_prereleases=wants_test_versions(load_launcher_config()))
    if upd is None:
        return {"available": False}
    data = upd.to_dict()
    data["available"] = True
    data["can_self_install"] = can_self_install(upd)
    return data


def _cmd_install_update(args: argparse.Namespace) -> Any:
    payload = json.loads(args.json_payload)
    upd = ReleaseUpdate(
        tag=str(payload.get("tag") or ""),
        title=str(payload.get("title") or ""),
        notes=str(payload.get("notes") or ""),
        html_url=str(payload.get("html_url") or ""),
        asset_name=str(payload.get("asset_name") or ""),
        asset_url=str(payload.get("asset_url") or ""),
        prerelease=bool(payload.get("prerelease", False)),
        sha256=str(payload.get("sha256") or ""),
    )
    msg = install_update(upd)
    return {"message": msg, "tag": upd.tag}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="psychonauts-bridge")
    sub = parser.add_subparsers(dest="cmd", required=True)
    sub.add_parser("load").set_defaults(fn=_cmd_load)
    p_save = sub.add_parser("save")
    p_save.add_argument("json_payload")
    p_save.set_defaults(fn=_cmd_save)
    sub.add_parser("apply-fixes").set_defaults(fn=_cmd_apply_fixes)
    sub.add_parser("play").set_defaults(fn=_cmd_play)
    sub.add_parser("check-update").set_defaults(fn=_cmd_check_update)
    p_upd = sub.add_parser("install-update")
    p_upd.add_argument("json_payload")
    p_upd.set_defaults(fn=_cmd_install_update)

    args = parser.parse_args(argv)
    try:
        return _emit(True, args.fn(args))
    except Exception as exc:
        return _emit(False, error=str(exc))


if __name__ == "__main__":
    raise SystemExit(main())
