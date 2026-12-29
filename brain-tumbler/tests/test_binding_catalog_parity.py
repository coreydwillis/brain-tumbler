"""Keep binding choices available in all three launcher editors."""
import re
import unittest
from pathlib import Path

from brain_tumbler.core.controls import GAMEPAD_OPTIONS, KEYBOARD_MOUSE_OPTIONS

ROOT = Path(__file__).resolve().parents[1]


class TestBindingCatalogParity(unittest.TestCase):
    def test_native_binding_choices(self):
        cs = (ROOT / "platforms/windows/launcher/LauncherCore.cs").read_text(encoding="utf-8-sig")
        swift = (ROOT / "platforms/macos/Sources/BrainTumblerApp.swift").read_text(encoding="utf-8-sig")
        for expected, cs_name, swift_name in (
            (KEYBOARD_MOUSE_OPTIONS, "KeyboardOptions", "keyboardOptions"),
            (GAMEPAD_OPTIONS, "GamepadOptions", "gamepadOptions"),
        ):
            with self.subTest(catalog=cs_name):
                cs_block = re.search(r"KeyChoice\[\] " + cs_name + r"\s*=\s*\{(.*?)\};", cs, re.S)
                swift_block = re.search(r"static let " + swift_name + r": \[TokenOptionItem\] = \[(.*?)\n    \]", swift, re.S)
                self.assertIsNotNone(cs_block)
                self.assertIsNotNone(swift_block)
                cs_tokens = re.findall(r'new KeyChoice\("([^"]+)"', cs_block[1])
                swift_tokens = re.findall(r'\.init\(token: "([^"]+)"', swift_block[1])
                wanted = {token for token, _ in expected}
                for tokens in (cs_tokens, swift_tokens):
                    self.assertEqual(len(tokens), len(set(tokens)))
                    self.assertEqual(set(tokens), wanted)


if __name__ == "__main__":
    unittest.main()
