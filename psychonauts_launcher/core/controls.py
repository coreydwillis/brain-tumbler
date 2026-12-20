"""Camera behavior, sensitivity, presets, and full key/gamepad binding sync for Psychonauts."""
from __future__ import annotations

from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

# Ordered action definitions: (ini_key, label, group)
INPUT_ACTIONS: tuple[tuple[str, str, str], ...] = (
    ("MoveForward", "Move Forward", "movement"),
    ("MoveBackward", "Move Backward", "movement"),
    ("MoveLeft", "Strafe Left", "movement"),
    ("MoveRight", "Strafe Right", "movement"),
    ("Jump", "Jump / Double Jump / Glide", "actions"),
    ("Attack", "Melee Attack / PSI-Punch", "actions"),
    ("Use", "Interact / Talk / Pick Up", "actions"),
    ("Cancel", "Cancel / Put Away", "actions"),
    ("LockOn/Float", "Lock-On / Levitation Ball", "actions"),
    ("FirstPerson", "First-Person Look / Aim", "actions"),
    ("PsiPower1", "PSI Power Slot 1", "psi"),
    ("PsiPower2", "PSI Power Slot 2", "psi"),
    ("PsiPower3", "PSI Power Slot 3", "psi"),
    ("InventoryMenu", "Inventory Ring", "menus"),
    ("PsiPowersMenu", "PSI Powers Ring", "menus"),
    ("Stats", "Cadet Stats", "menus"),
    ("Journal", "Pause / Journal", "menus"),
)

# Exact valid tokens from Psychonauts SDLInput.cpp: (token, friendly_label)
KEYBOARD_MOUSE_OPTIONS: tuple[tuple[str, str], ...] = (
    ("LeftMouse", "Left Mouse"),
    ("RightMouse", "Right Mouse"),
    ("MiddleMouse", "Middle Mouse"),
    ("W", "W"),
    ("A", "A"),
    ("S", "S"),
    ("D", "D"),
    ("E", "E"),
    ("F", "F"),
    ("Q", "Q"),
    ("R", "R"),
    ("C", "C"),
    ("V", "V"),
    ("X", "X"),
    ("Z", "Z"),
    ("G", "G"),
    ("T", "T"),
    ("B", "B"),
    ("Spacebar", "Spacebar"),
    ("LShift", "Left Shift"),
    ("LCtrl", "Left Ctrl"),
    ("LAlt", "Left Alt"),
    ("Tab", "Tab"),
    ("Escape", "Escape"),
    ("Enter", "Enter"),
    ("Backspace", "Backspace"),
    ("1", "1"),
    ("2", "2"),
    ("3", "3"),
    ("4", "4"),
    ("5", "5"),
    ("6", "6"),
    ("7", "7"),
    ("8", "8"),
    ("9", "9"),
    ("0", "0"),
    ("RShift", "Right Shift"),
    ("RCtrl", "Right Ctrl"),
    ("RAlt", "Right Alt"),
    ("Up", "Arrow Up"),
    ("Down", "Arrow Down"),
    ("Left", "Arrow Left"),
    ("Right", "Arrow Right"),
    ("H", "H"),
    ("I", "I"),
    ("J", "J"),
    ("K", "K"),
    ("L", "L"),
    ("M", "M"),
    ("N", "N"),
    ("O", "O"),
    ("P", "P"),
    ("U", "U"),
    ("Y", "Y"),
    ("F1", "F1"),
    ("F2", "F2"),
    ("F3", "F3"),
    ("F4", "F4"),
    ("F5", "F5"),
    ("F6", "F6"),
    ("F7", "F7"),
    ("F8", "F8"),
    ("F9", "F9"),
    ("F10", "F10"),
    ("Ins", "Insert"),
    ("Del", "Delete"),
    ("Home", "Home"),
    ("End", "End"),
    ("PgUp", "Page Up"),
    ("PgDn", "Page Down"),
    ("Numpad0", "Numpad 0"),
    ("Numpad1", "Numpad 1"),
    ("Numpad2", "Numpad 2"),
    ("Numpad3", "Numpad 3"),
    ("Numpad4", "Numpad 4"),
    ("Numpad5", "Numpad 5"),
    ("Numpad6", "Numpad 6"),
    ("Numpad7", "Numpad 7"),
    ("Numpad8", "Numpad 8"),
    ("Numpad9", "Numpad 9"),
    ("NumpadEnter", "Numpad Enter"),
)

GAMEPAD_OPTIONS: tuple[tuple[str, str], ...] = (
    ("Joy1", "A / Cross (Joy1)"),
    ("Joy2", "B / Circle (Joy2)"),
    ("Joy3", "X / Square (Joy3)"),
    ("Joy4", "Y / Triangle (Joy4)"),
    ("Joy5", "LB / L1 Bumper (Joy5)"),
    ("Joy6", "RB / R1 Bumper (Joy6)"),
    ("DPadUp", "D-Pad Up"),
    ("DPadDown", "D-Pad Down"),
    ("DPadLeft", "D-Pad Left"),
    ("DPadRight", "D-Pad Right"),
    ("Joy7", "View / Select (Joy7)"),
    ("Joy8", "Menu / Start (Joy8)"),
    ("Joy9", "L3 / Guide (Joy9)"),
    ("Joy10", "Stick Click (Joy10)"),
    ("Joy11", "Stick Click (Joy11)"),
    ("Joy12", "Stick Click (Joy12)"),
    ("Joy13", "Joy13"),
    ("Joy14", "Joy14"),
    ("Joy15", "Joy15"),
    ("Joy16", "Joy16"),
    ("Up", "Arrow Up"),
    ("Down", "Arrow Down"),
    ("Left", "Arrow Left"),
    ("Right", "Arrow Right"),
)

CLASSIC_KB_BINDINGS: dict[str, str] = {
    "MoveForward": "W",
    "MoveBackward": "S",
    "MoveLeft": "A",
    "MoveRight": "D",
    "Jump": "Spacebar",
    "Attack": "LeftMouse",
    "Use": "F",
    "Cancel": "X",
    "LockOn/Float": "LShift",
    "FirstPerson": "Z",
    "PsiPower1": "RightMouse",
    "PsiPower2": "Q",
    "PsiPower3": "E",
    "InventoryMenu": "1",
    "PsiPowersMenu": "2",
    "Stats": "Tab",
    "Journal": "Escape",
}

MODERN_KB_BINDINGS: dict[str, str] = {
    "MoveForward": "W",
    "MoveBackward": "S",
    "MoveLeft": "A",
    "MoveRight": "D",
    "Jump": "Spacebar",
    "Attack": "LeftMouse",
    "Use": "E",
    "Cancel": "C",
    "LockOn/Float": "LShift",
    "FirstPerson": "V",
    "PsiPower1": "RightMouse",
    "PsiPower2": "Q",
    "PsiPower3": "F",
    "InventoryMenu": "1",
    "PsiPowersMenu": "2",
    "Stats": "Tab",
    "Journal": "Escape",
}

ESDF_KB_BINDINGS: dict[str, str] = {
    "MoveForward": "E",
    "MoveBackward": "D",
    "MoveLeft": "S",
    "MoveRight": "F",
    "Jump": "Spacebar",
    "Attack": "LeftMouse",
    "Use": "R",
    "Cancel": "C",
    "LockOn/Float": "LShift",
    "FirstPerson": "V",
    "PsiPower1": "RightMouse",
    "PsiPower2": "W",
    "PsiPower3": "G",
    "InventoryMenu": "1",
    "PsiPowersMenu": "2",
    "Stats": "Tab",
    "Journal": "Escape",
}

CLASSIC_GAMEPAD_BINDINGS: dict[str, str] = {
    "MoveForward": "Up",
    "MoveBackward": "Down",
    "MoveLeft": "Left",
    "MoveRight": "Right",
    "Jump": "Joy2",
    "Attack": "Joy1",
    "Use": "Joy4",
    "Cancel": "Joy3",
    "LockOn/Float": "Joy5",
    "FirstPerson": "Joy12",
    "PsiPower1": "Joy6",
    "PsiPower2": "Joy7",
    "PsiPower3": "Joy8",
    "InventoryMenu": "DPadLeft",
    "PsiPowersMenu": "DPadRight",
    "Stats": "Joy11",
    "Journal": "Joy9",
}

MODERN_GAMEPAD_BINDINGS: dict[str, str] = {
    "MoveForward": "Up",
    "MoveBackward": "Down",
    "MoveLeft": "Left",
    "MoveRight": "Right",
    "Jump": "Joy1",          # A / Cross
    "Attack": "Joy3",        # X / Square
    "Use": "Joy4",           # Y / Triangle
    "Cancel": "Joy2",        # B / Circle
    "LockOn/Float": "Joy5",  # LB / L1
    "FirstPerson": "Joy10",  # Stick Click
    "PsiPower1": "Joy6",     # RB / R1
    "PsiPower2": "DPadUp",   # D-Pad Up
    "PsiPower3": "DPadDown", # D-Pad Down
    "InventoryMenu": "DPadLeft",
    "PsiPowersMenu": "DPadRight",
    "Stats": "Joy7",         # View / Select
    "Journal": "Joy8",       # Menu / Start
}

KB_PRESETS: dict[str, dict[str, str]] = {
    "modern": MODERN_KB_BINDINGS,
    "classic": CLASSIC_KB_BINDINGS,
    "esdf": ESDF_KB_BINDINGS,
}

GAMEPAD_PRESETS: dict[str, dict[str, str]] = {
    "modern": MODERN_GAMEPAD_BINDINGS,
    "classic": CLASSIC_GAMEPAD_BINDINGS,
}

_VALID_KB_TOKENS = {tok.lower(): tok for tok, _ in KEYBOARD_MOUSE_OPTIONS}
_VALID_GP_TOKENS = {tok.lower(): tok for tok, _ in GAMEPAD_OPTIONS}
for _d in (CLASSIC_KB_BINDINGS, MODERN_KB_BINDINGS, ESDF_KB_BINDINGS):
    for _v in _d.values():
        _VALID_KB_TOKENS.setdefault(_v.lower(), _v)
for _d in (CLASSIC_GAMEPAD_BINDINGS, MODERN_GAMEPAD_BINDINGS):
    for _v in _d.values():
        _VALID_GP_TOKENS.setdefault(_v.lower(), _v)


def _canon_token(raw: str, valid_map: dict[str, str], fallback: str) -> str:
    cleaned = (raw or "").strip()
    if not cleaned:
        return fallback
    return valid_map.get(cleaned.lower(), cleaned)


@dataclass
class ControlSettings:
    """Complete camera behavior, feel, and input binding configuration."""

    # Note: In Psychonauts, InvertCamHoriz=true and InvertCamVert=true correspond to
    # modern camera controls (push right/up -> look right/up). We expose clean booleans
    # where True = Modern (non-inverted look) and False = Inverted (classic orbital/flight).
    modern_cam_horiz: bool = True
    modern_cam_vert: bool = True
    invert_fp_vert: bool = False
    auto_center_camera: bool = False        # Maps to SmartCamera in [Global]
    auto_level_camera_pitch: bool = False   # Off by default: keeps aimed vertical camera pitch while moving Raz
    enable_rumble: bool = True              # Maps to EnableRumble in [Global]
    mouse_sensitivity: float = 0.50         # Maps to MouseSensitivity (0.10 - 2.00)
    joystick_deadzone: float = 0.15         # Maps to JoystickDeadzone (0.05 - 0.40)
    controller_prompts: str = "original"    # "original" | "xbox" | "playstation" | "switch"
    controller_hotplug_fix: bool = True     # Windows XInput hot-plug & slot routing proxy
    controller_swap_abxy: bool = False      # Swap A/B & X/Y for Nintendo Switch controllers

    keyboard_bindings: dict[str, str] = field(default_factory=lambda: dict(MODERN_KB_BINDINGS))
    gamepad_bindings: dict[str, str] = field(default_factory=lambda: dict(MODERN_GAMEPAD_BINDINGS))

    @classmethod
    def from_dict(cls, data: dict[str, Any] | None) -> "ControlSettings":
        defaults = cls()
        if not isinstance(data, dict):
            return defaults

        kb = dict(defaults.keyboard_bindings)
        raw_kb = data.get("keyboard_bindings")
        if isinstance(raw_kb, dict):
            for action, _, _ in INPUT_ACTIONS:
                if action in raw_kb:
                    kb[action] = _canon_token(str(raw_kb[action]), _VALID_KB_TOKENS, kb[action])

        gp = dict(defaults.gamepad_bindings)
        raw_gp = data.get("gamepad_bindings")
        if isinstance(raw_gp, dict):
            for action, _, _ in INPUT_ACTIONS:
                if action in raw_gp:
                    gp[action] = _canon_token(str(raw_gp[action]), _VALID_GP_TOKENS, gp[action])

        try:
            sens = max(0.05, min(2.00, float(data.get("mouse_sensitivity", defaults.mouse_sensitivity))))
        except (TypeError, ValueError):
            sens = defaults.mouse_sensitivity

        try:
            dz = max(0.00, min(0.50, float(data.get("joystick_deadzone", defaults.joystick_deadzone))))
        except (TypeError, ValueError):
            dz = defaults.joystick_deadzone

        prompts = str(data.get("controller_prompts", defaults.controller_prompts)).strip().lower()
        if prompts not in ("original", "xbox", "playstation", "switch"):
            prompts = defaults.controller_prompts

        return cls(
            modern_cam_horiz=bool(data.get("modern_cam_horiz", defaults.modern_cam_horiz)),
            modern_cam_vert=bool(data.get("modern_cam_vert", defaults.modern_cam_vert)),
            invert_fp_vert=bool(data.get("invert_fp_vert", defaults.invert_fp_vert)),
            auto_center_camera=bool(data.get("auto_center_camera", defaults.auto_center_camera)),
            auto_level_camera_pitch=bool(
                data.get("auto_level_camera_pitch", defaults.auto_level_camera_pitch)
            ),
            enable_rumble=bool(data.get("enable_rumble", defaults.enable_rumble)),
            mouse_sensitivity=round(sens, 2),
            joystick_deadzone=round(dz, 2),
            controller_prompts=prompts,
            controller_hotplug_fix=bool(
                data.get("controller_hotplug_fix", defaults.controller_hotplug_fix)
            ),
            controller_swap_abxy=bool(
                data.get("controller_swap_abxy", defaults.controller_swap_abxy)
            ),
            keyboard_bindings=kb,
            gamepad_bindings=gp,
        )

    def to_dict(self) -> dict[str, Any]:
        return {
            "modern_cam_horiz": self.modern_cam_horiz,
            "modern_cam_vert": self.modern_cam_vert,
            "invert_fp_vert": self.invert_fp_vert,
            "auto_center_camera": self.auto_center_camera,
            "auto_level_camera_pitch": self.auto_level_camera_pitch,
            "enable_rumble": self.enable_rumble,
            "mouse_sensitivity": round(float(self.mouse_sensitivity), 2),
            "joystick_deadzone": round(float(self.joystick_deadzone), 2),
            "controller_prompts": self.controller_prompts,
            "controller_hotplug_fix": self.controller_hotplug_fix,
            "controller_swap_abxy": self.controller_swap_abxy,
            "keyboard_bindings": dict(self.keyboard_bindings),
            "gamepad_bindings": dict(self.gamepad_bindings),
        }

    def apply_keyboard_preset(self, name: str) -> None:
        preset = KB_PRESETS.get(name.lower())
        if preset:
            self.keyboard_bindings = dict(preset)

    def apply_gamepad_preset(self, name: str) -> None:
        preset = GAMEPAD_PRESETS.get(name.lower())
        if preset:
            self.gamepad_bindings = dict(preset)

    def detect_keyboard_preset(self) -> str:
        for name, preset in KB_PRESETS.items():
            if all(self.keyboard_bindings.get(k) == v for k, v in preset.items()):
                return name
        return "custom"

    def detect_gamepad_preset(self) -> str:
        for name, preset in GAMEPAD_PRESETS.items():
            if all(self.gamepad_bindings.get(k) == v for k, v in preset.items()):
                return name
        return "custom"

    def set_binding_with_swap(self, action: str, new_token: str, *, gamepad: bool = False) -> str | None:
        """Assigns new_token to action, automatically swapping if another action already uses it.

        Returns the other action key if a swap occurred, otherwise None.
        """
        table = self.gamepad_bindings if gamepad else self.keyboard_bindings
        valid_map = _VALID_GP_TOKENS if gamepad else _VALID_KB_TOKENS
        if action not in table:
            return None
        old_token = table[action]
        canon = _canon_token(new_token, valid_map, old_token)
        if canon.lower() == old_token.lower():
            table[action] = canon
            return None

        swapped_with: str | None = None
        for other_action, other_token in list(table.items()):
            if other_action != action and other_token.lower() == canon.lower():
                table[other_action] = old_token
                swapped_with = other_action
                break
        table[action] = canon
        return swapped_with


def _parse_bool(raw: str, fallback: bool) -> bool:
    low = raw.strip().lower()
    if low in ("true", "1", "yes"):
        return True
    if low in ("false", "0", "no"):
        return False
    return fallback


def read_controls_from_profile_ini(ini_path: Path) -> ControlSettings:
    """Reads ControlSettings from an existing Psychonauts Profile *.ini file."""
    ctrl = ControlSettings(
        keyboard_bindings=dict(CLASSIC_KB_BINDINGS),
        gamepad_bindings=dict(CLASSIC_GAMEPAD_BINDINGS),
    )
    if not ini_path.is_file():
        return ctrl

    raw = ini_path.read_bytes().decode("utf-8", errors="replace").lstrip("\ufeff")
    section = ""
    action_by_low = {act.lower(): act for act, _, _ in INPUT_ACTIONS}
    alt_by_low = {f"{act.lower()}_alt": act for act, _, _ in INPUT_ACTIONS}

    for line in raw.splitlines():
        stripped = line.strip()
        if not stripped or stripped.startswith(("#", ";")):
            continue
        if stripped.startswith("[") and stripped.endswith("]"):
            section = stripped[1:-1].strip().lower()
            continue
        if "=" not in stripped:
            continue
        k_raw, v_raw = stripped.split("=", 1)
        k_low = k_raw.strip().lower()
        val = v_raw.strip()

        if section == "global":
            if k_low == "invertcamhoriz":
                ctrl.modern_cam_horiz = _parse_bool(val, ctrl.modern_cam_horiz)
            elif k_low == "invertcamvert":
                ctrl.modern_cam_vert = _parse_bool(val, ctrl.modern_cam_vert)
            elif k_low == "invertfpcam":
                ctrl.invert_fp_vert = _parse_bool(val, ctrl.invert_fp_vert)
            elif k_low == "smartcamera":
                ctrl.auto_center_camera = _parse_bool(val, ctrl.auto_center_camera)
            elif k_low == "cameraaltitudedampening":
                ctrl.auto_level_camera_pitch = _parse_bool(val, ctrl.auto_level_camera_pitch)
            elif k_low == "enablerumble":
                ctrl.enable_rumble = _parse_bool(val, ctrl.enable_rumble)
            elif k_low == "mousesensitivity":
                try:
                    ctrl.mouse_sensitivity = round(max(0.05, min(2.00, float(val))), 2)
                except ValueError:
                    pass
            elif k_low == "joystickdeadzone":
                try:
                    ctrl.joystick_deadzone = round(max(0.00, min(0.50, float(val))), 2)
                except ValueError:
                    pass
        elif section == "input":
            if k_low in action_by_low:
                act = action_by_low[k_low]
                ctrl.keyboard_bindings[act] = _canon_token(val, _VALID_KB_TOKENS, ctrl.keyboard_bindings[act])
            elif k_low in alt_by_low:
                act = alt_by_low[k_low]
                ctrl.gamepad_bindings[act] = _canon_token(val, _VALID_GP_TOKENS, ctrl.gamepad_bindings[act])

    return ctrl


def build_profile_updates_from_controls(
    controls: ControlSettings,
    *,
    fix_controller_spin: bool = True,
) -> tuple[dict[str, str], dict[str, str]]:
    """Builds ([Global] updates, [Input] updates) dicts for patch_profile_ini."""
    def _b(v: bool) -> str:
        return "true" if v else "false"

    global_updates: dict[str, str] = {
        "InvertCamVert": _b(controls.modern_cam_vert),
        "InvertCamHoriz": _b(controls.modern_cam_horiz),
        "InvertFPCam": _b(controls.invert_fp_vert),
        "SmartCamera": _b(controls.auto_center_camera),
        "CameraAltitudeDampening": _b(controls.auto_level_camera_pitch),
        "EnableRumble": _b(controls.enable_rumble),
        "MouseSensitivity": f"{float(controls.mouse_sensitivity):.6f}",
        "JoystickDeadzone": f"{float(controls.joystick_deadzone):.6f}",
    }

    input_updates: dict[str, str] = {}
    for action, _, _ in INPUT_ACTIONS:
        kb_val = controls.keyboard_bindings.get(action)
        if kb_val:
            input_updates[action] = kb_val
    for action, _, _ in INPUT_ACTIONS:
        gp_val = controls.gamepad_bindings.get(action)
        if gp_val:
            input_updates[f"{action}_Alt"] = gp_val

    if fix_controller_spin:
        input_updates["LookUp_Alt"] = "JoyRotY"
        input_updates["LookDown_Alt"] = "JoyRotY"
        input_updates["LookLeft_Alt"] = "JoyRotX"
        input_updates["LookRight_Alt"] = "JoyRotX"

    return global_updates, input_updates
