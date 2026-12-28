#pragma once

// DirectInput key mapping and macOS Option+key hotkey translation for Recomp.
// Kept in a header so unit tests can verify every F2..F12 hotkey and its macOS Option alias.

#include "ui/ingame_overlay_controller.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace psycoop {

struct RecompKeys {
    std::uint8_t down[256] = {};

    bool operator[](std::size_t scan) const { return (down[scan] & 0x80u) != 0; }
    bool alt() const { return (*this)[0x38] || (*this)[0xB8]; }

    // DirectInput scancode paired with Option on macOS for F2..F12:
    // Option+2..9 -> F2..F9, Option+0 -> F10, Option+- -> F11, Option+Delete -> F12.
    static constexpr std::uint8_t option_alias_scan(int f_num) {
        if (f_num >= 2 && f_num <= 9) return static_cast<std::uint8_t>(f_num + 1); // 0x03..0x0A
        if (f_num == 10) return 0x0B; // '0'
        if (f_num == 11) return 0x0C; // '-'
        if (f_num == 12) return 0x0E; // Backspace / macOS Delete
        return 0;
    }

    // Physical F1..F12, plus macOS Option+2..0 / Option+- / Option+Delete for F2..F12.
    bool f(int n, bool macos) const {
        if (n < 1 || n > 12) return false;
        const std::size_t f_scan = static_cast<std::size_t>(n <= 10 ? 0x3A + n : 0x4C + n);
        if ((*this)[f_scan]) return true;
        if (macos && alt()) {
            const std::uint8_t alias = option_alias_scan(n);
            if (alias != 0 && (*this)[alias]) return true;
        }
        return false;
    }
};

inline OverlayKeySnapshot read_recomp_input(const RecompKeys& k, bool macos) {
    OverlayKeySnapshot snap{};
    snap.f2 = k.f(2, macos);
    snap.f3 = k.f(3, macos);
    snap.slash = k[0x35];
    snap.enter = k[0x1C] || k[0x9C];
    snap.escape = k[0x01];
    snap.tab = k[0x0F];
    snap.up = k[0xC8];
    snap.down = k[0xD0];
    snap.left = k[0xCB];
    snap.right = k[0xCD];
    snap.shift = k[0x2A] || k[0x36];
    snap.alt = k.alt();
    snap.space = k[0x39];
    snap.period = k[0x34];
    snap.comma = k[0x33];
    snap.quote = k[0x28];
    snap.semicolon = k[0x27];
    static constexpr std::uint8_t kLetters[26] = {0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                                                  0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C};
    for (std::size_t i = 0; i < 26; ++i) snap.letters[i] = k[kLetters[i]];
    // Suppress number, minus, and Delete keys while Option is held on macOS so Option+hotkeys
    // don't also trigger menu shortcuts or edit text.
    const bool suppress_option_aliases = macos && snap.alt;
    if (!suppress_option_aliases) {
        snap.backspace = k[0x0E];
        snap.minus = k[0x0C];
        for (std::size_t i = 0; i < 10; ++i) snap.digits[i] = k[i == 0 ? 0x0B : i + 1];
    }
    return snap;
}

// Hides macOS Option+hotkey keys (2..0, -, Delete) from the game while Option is held,
// keeping a key suppressed until released even if Option is lifted first.
inline void filter_recomp_option_keys(std::uint8_t down[256], std::array<bool, 256>& suppressed, bool macos) {
    if (!macos) return;
    const bool opt = (down[0x38] & 0x80u) != 0 || (down[0xB8] & 0x80u) != 0;
    for (int f_num = 2; f_num <= 12; ++f_num) {
        const std::uint8_t sc = RecompKeys::option_alias_scan(f_num);
        if (sc == 0) continue;
        const bool held = (down[sc] & 0x80u) != 0;
        if (!held) {
            suppressed[sc] = false;
        } else if (opt) {
            suppressed[sc] = true;
        }
        if (suppressed[sc]) down[sc] = 0;
    }
}

inline const char* recomp_leave_confirm_alert(bool macos) {
    return macos ? "PRESS OPT+DELETE (OR F12) AGAIN TO LEAVE -> MAIN MENU"
                 : "PRESS F12 AGAIN TO LEAVE MULTIPLAYER -> MAIN MENU";
}

} // namespace psycoop
