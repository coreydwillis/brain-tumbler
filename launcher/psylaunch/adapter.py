#!/usr/bin/env python3
"""Preview-safe Psylaunch Game Adapter (protocol v1) for Brain Tumbler.

This adapter is intentionally non-destructive for the Windows-only add-on test:
- It verifies real Psychonauts installations (Psychonauts.exe).
- It scans Psychonauts profile INI filenames read-only (never modifying them).
- It stores preview-only adapter state in Psylaunch's own preview dataDir.
- It never overwrites DisplaySettings.ini, save profiles, mods, configs, or URI registrations.
"""
from __future__ import annotations

import argparse
import json
import os
import sys
from pathlib import Path

PROTOCOL_VERSION = 1
SECRET_KEYS = ("password", "token", "secret", "api_key", "authorization", "room_code", "roomcode", "invite")
REQUIRED_MARKERS = ("Psychonauts.exe",)
IGNORED_INI_NAMES = frozenset({
    "displaysettings.ini",
    "brain-tumbler.ini",
    "savegameprefs.ini",
})

ACTION_MESSAGES = {
    "graphics_recommended": "Preview mode: recommended graphics preset noted (no game files changed).",
    "graphics_game_defaults": "Preview mode: 2005 game default graphics noted (no game files changed).",
    "audio_streaming_defaults": "Preview mode: default audio streaming values are 250 ms / 350 ms.",
    "apply_narrative_combat": "Preview mode: narrative combat preset noted (no game files changed).",
    "gog_backup_installer": "Preview mode: GOG offline installer execution is disabled in this read-only build.",
    "pc_cd_patch": "Preview mode: PC CD 1.04 patching is disabled in this read-only build.",
    "reset_to_recommended": "Preview mode: reset to recommended defaults is disabled in this read-only build.",
    "reset_to_game_defaults": "Preview mode: reset to 2005 game defaults is disabled in this read-only build.",
    "visit_museum": "Preview mode: Museum launch is noted (read-only preview does not modify game files).",
    "choose_ps2_disc": "Preview mode: PS2 disc conversion is disabled in this read-only build.",
    "play_cut_level": "Preview mode: cut level launch is disabled in this read-only build.",
    "remove_cut_levels": "Preview mode: removing cut levels is disabled in this read-only build.",
    "choose_xbox_prototype": "Preview mode: Xbox prototype scanning is disabled in this read-only build.",
    "add_xbox_prototype": "Preview mode: adding Xbox prototype levels is disabled in this read-only build.",
    "open_mp_mods_folder": "Preview mode: open brain_tumbler_mods inside your Psychonauts install folder.",
    "open_mp_logs": "Preview mode: brain-tumbler.log is written inside your Psychonauts install folder.",
    "remove_multiplayer": "Preview mode: removing multiplayer is disabled in this read-only build.",
}


def _ok(result: dict) -> dict:
    return {"protocolVersion": PROTOCOL_VERSION, "ok": True, "result": result}


def _err(code: str, message: str, recoverable: bool = True) -> dict:
    lowered = message.lower()
    safe = "[REDACTED]" if any(k in lowered for k in SECRET_KEYS) else message
    return {
        "protocolVersion": PROTOCOL_VERSION,
        "ok": False,
        "error": {"code": code, "fallbackMessage": safe, "recoverable": recoverable},
    }


def _emit(obj: dict) -> None:
    sys.stdout.write(json.dumps(obj, separators=(",", ":")) + "\n")
    sys.stdout.flush()


def _state_path(data_dir: str) -> Path:
    return Path(data_dir) / "bt_preview_adapter_state.json"


def _load_state(data_dir: str) -> dict:
    p = _state_path(data_dir)
    if p.is_file():
        try:
            return json.loads(p.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError):
            pass
    return {
        "cut_content_items": [],
    }


def _save_state(data_dir: str, state: dict) -> None:
    p = _state_path(data_dir)
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(json.dumps(state, indent=2), encoding="utf-8")


def _find_profile_names(game_dir: str | None) -> list[str]:
    roots: list[Path] = []
    if game_dir:
        g = Path(game_dir)
        roots.append(g / "Profiles")
        roots.append(g / "game" / "Profiles")
    if sys.platform.startswith("win"):
        home = Path.home()
        for env_key in ("LOCALAPPDATA", "APPDATA"):
            base = os.environ.get(env_key)
            if base:
                roots.append(Path(base) / "Psychonauts" / "Profiles")
        roots.append(home / "Documents" / "Psychonauts" / "Profiles")
        roots.append(home / "Saved Games" / "Psychonauts" / "Profiles")

    names: list[str] = []
    seen: set[str] = set()
    for root in roots:
        if not root.is_dir():
            continue
        try:
            entries = sorted(root.iterdir())
        except OSError:
            continue
        for entry in entries:
            if not entry.is_file() or entry.suffix.lower() != ".ini":
                continue
            if entry.name.lower() in IGNORED_INI_NAMES:
                continue
            stem = entry.stem.strip() or entry.parent.name or "Profile"
            if " - " not in stem and "- " in stem:
                stem = stem.replace("- ", " - ")
            low = stem.lower()
            if low not in seen:
                seen.add(low)
                names.append(stem)
    return names


def _profiles_status(game_dir: str | None) -> str:
    names = _find_profile_names(game_dir)
    if not names:
        return "No profiles found yet (preview read-only)"
    return f"Found {len(names)} profile(s): {', '.join(names)} (preview read-only)"


def handle_detect_game(req: dict) -> dict:
    return _ok({"candidates": []})


def handle_verify_edition(req: dict) -> dict:
    game_dir = req.get("gameDir")
    if not game_dir:
        return _ok({
            "status": "unknown",
            "editionId": None,
            "summary": "No game folder selected.",
            "missingFiles": list(REQUIRED_MARKERS),
        })
    root = Path(game_dir)
    missing = [rel for rel in REQUIRED_MARKERS if not (root / rel).is_file()]
    if not missing:
        return _ok({
            "status": "supported",
            "editionId": "psychonauts_pc",
            "summary": "Found Psychonauts.exe.",
            "missingFiles": [],
        })
    return _ok({
        "status": "unsupported",
        "editionId": None,
        "summary": "Missing required game files.",
        "missingFiles": missing,
    })


def handle_prepare_install(req: dict) -> None:
    _emit({
        "protocolVersion": PROTOCOL_VERSION,
        "event": "progress",
        "fraction": 0.5,
        "step": "check",
        "message": "Preview mode: skipping destructive install steps",
    })
    _emit({
        "protocolVersion": PROTOCOL_VERSION,
        "event": "done",
        "ok": True,
        "result": {"prepared": True},
    })


def handle_read_settings(req: dict) -> dict:
    state = _load_state(req["dataDir"])
    return _ok({
        "settings": {
            "profiles_status": _profiles_status(req.get("gameDir")),
            "cut_content_items": state.get("cut_content_items", []),
        }
    })


def handle_on_setting_changed(req: dict) -> dict:
    payload = req.get("payload") or {}
    key = str(payload.get("settingKey") or "")
    if not key:
        return _err("missing_setting_key", "settingKey is required.")
    state = _load_state(req["dataDir"])
    if key == "cut_content_items":
        state["cut_content_items"] = payload.get("value") or []
        _save_state(req["dataDir"], state)
        return _ok({"applied": True, "message": "Saved preview cut content list.", "refreshSettings": False})
    return _ok({"applied": True, "message": f"Preview recorded {key}.", "refreshSettings": False})


def handle_run_action(req: dict) -> dict:
    payload = req.get("payload") or {}
    action_id = str(payload.get("actionId") or "")
    if action_id == "sync_profiles":
        status = _profiles_status(req.get("gameDir"))
        return _ok({"message": status, "refreshSettings": True})
    msg = ACTION_MESSAGES.get(action_id)
    if msg is not None:
        return _ok({"message": msg, "refreshSettings": False})
    return _err("unknown_action", f"Unknown action: {action_id}")


def handle_list_prompt_packs(req: dict) -> dict:
    return _ok({
        "packs": [
            {"value": "original", "label": "Original (Game Default)"},
            {"value": "xbox", "label": "Xbox"},
            {"value": "playstation", "label": "PlayStation"},
            {"value": "nintendo", "label": "Nintendo Switch"},
        ]
    })


def handle_list_local_rooms(req: dict) -> dict:
    return _ok({"rooms": []})


def handle_build_launch_plan(req: dict) -> dict:
    game_dir = req.get("gameDir")
    if not game_dir:
        return _err("missing_game_dir", "Select a game folder before launching.")
    exe = Path(game_dir) / "Psychonauts.exe"
    return _ok({
        "executable": str(exe),
        "args": [],
        "cwd": str(Path(game_dir)),
        "env": {},
        "preflightWarnings": [],
    })


HANDLERS = {
    "detect_game": handle_detect_game,
    "verify_edition": handle_verify_edition,
    "read_settings": handle_read_settings,
    "on_setting_changed": handle_on_setting_changed,
    "run_action": handle_run_action,
    "list_prompt_packs": handle_list_prompt_packs,
    "list_local_rooms": handle_list_local_rooms,
    "build_launch_plan": handle_build_launch_plan,
}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Brain Tumbler Psylaunch preview adapter")
    parser.add_argument("--json", dest="hook", required=True, help="Protocol hook name")
    args = parser.parse_args(argv)

    try:
        if hasattr(sys.stdin, "buffer"):
            raw = sys.stdin.buffer.read().decode("utf-8-sig")
        else:
            raw = sys.stdin.read().lstrip("\ufeff")
        req = json.loads(raw) if raw.strip() else {}
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        _emit(_err("invalid_json", f"Could not parse request JSON: {exc}", recoverable=False))
        return 0

    if req.get("protocolVersion") != PROTOCOL_VERSION:
        _emit(_err("unsupported_protocol", "Unsupported protocolVersion.", recoverable=False))
        return 0
    if req.get("hook") != args.hook:
        _emit(_err("hook_mismatch", "CLI hook does not match request payload hook.", recoverable=False))
        return 0

    if args.hook == "prepare_install":
        handle_prepare_install(req)
        return 0

    handler = HANDLERS.get(args.hook)
    if handler is None:
        _emit(_err("unknown_hook", f"Unknown hook: {args.hook}", recoverable=False))
        return 0

    _emit(handler(req))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
