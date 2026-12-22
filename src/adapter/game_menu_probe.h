#pragma once

// Finds where the game keeps its menu object, to tell when its own pause menu or journal is open.
// The object's first field is its state: 0 closed, 1 the in-game menu. The game checks the same
// field. Linux has a named function for it (IsInGameMenuActive) and doesn't need this.

#include "adapter/win32_scanner.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <utility>

namespace psycoop {

struct GameMenuLocation {
    std::uintptr_t game_app_slot = 0; // address of the global GameApp pointer (Windows)
    std::uint32_t menu_offset = 0;    // where GameApp keeps the menu object
};

// Windows: the script function DebugToggleInGameMenu loads the menu object and calls it, so its
// code gives both numbers in every build. It's registered as push name, push function, mov ecx.
inline std::optional<GameMenuLocation> find_win32_game_menu(const std::uint8_t* image, std::uintptr_t base,
                                                            std::size_t size) {
    const std::uintptr_t name = detail::find_ascii_string_va(image, base, size, "DebugToggleInGameMenu");
    if (name == 0 || size < 64) return std::nullopt;
    const auto u32 = [&](std::size_t off) {
        std::uint32_t v = 0;
        std::memcpy(&v, image + off, 4);
        return v;
    };
    // mov eax,[app]; mov ecx,[eax+offset]; call
    const auto read = [&](std::size_t fn) -> std::optional<GameMenuLocation> {
        for (std::size_t i = fn; i < fn + 24 && i + 12 <= size; ++i) {
            if (image[i] == 0xA1 && image[i + 5] == 0x8B && image[i + 6] == 0x88 && image[i + 11] == 0xE8) {
                const GameMenuLocation at{u32(i + 1), u32(i + 7)};
                if (at.game_app_slot >= base && at.game_app_slot < base + size && at.menu_offset < 0x20000) return at;
            }
        }
        return std::nullopt;
    };
    for (std::size_t i = 0; i + 11 < size; ++i) {
        if (image[i] != 0x68 || u32(i + 1) != static_cast<std::uint32_t>(name) || image[i + 5] != 0x68) continue;
        const std::uintptr_t va = u32(i + 6);
        if (va < base || va + 64 > base + size) continue;
        const std::size_t fn = va - base;
        if (const auto at = read(fn)) return at;
        // Some builds wrap it in a function that checks the arguments first
        for (std::size_t c = fn; c < fn + 94 && c + 5 <= size; ++c) {
            if (image[c] != 0xE8) continue;
            const std::int64_t inner = static_cast<std::int64_t>(c) + 5 + static_cast<std::int32_t>(u32(c + 1)); // may be before it
            if (inner >= 0 && inner + 64 < static_cast<std::int64_t>(size)) {
                if (const auto at = read(static_cast<std::size_t>(inner))) return at;
            }
        }
    }
    return std::nullopt;
}

// macOS (64-bit Intel): every call to IsInGameMenuActive is preceded by loading the menu object into
// rdi (48 8B B8..BF, then the offset). The offset most calls use wins, and it takes at least two.
inline std::uint32_t find_macos_game_menu_offset(const std::uint8_t* text, std::uintptr_t base, std::size_t size,
                                                 std::uintptr_t is_menu_active) {
    std::array<std::pair<std::uint32_t, int>, 8> seen{};
    for (std::size_t i = 7; i + 5 <= size; ++i) {
        if (text[i] != 0xE8) continue;
        std::int32_t rel = 0;
        std::memcpy(&rel, text + i + 1, 4);
        if (base + i + 5 + static_cast<std::intptr_t>(rel) != is_menu_active) continue;
        const std::uint8_t* load = text + i - 7;
        if (load[0] != 0x48 || load[1] != 0x8B || (load[2] & 0xF8) != 0xB8) continue;
        std::uint32_t offset = 0;
        std::memcpy(&offset, load + 3, 4);
        if (offset < 0x1000 || offset > 0x20000 || (offset & 7) != 0) continue;
        for (auto& [value, count] : seen) {
            if (count != 0 && value != offset) continue;
            value = offset;
            ++count;
            break;
        }
    }
    std::uint32_t best = 0;
    int most = 1;
    for (const auto& [value, count] : seen) {
        if (count > most) {
            best = value;
            most = count;
        }
    }
    return best;
}

} // namespace psycoop
