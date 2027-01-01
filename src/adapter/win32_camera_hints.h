#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace psycoop {

// Find the two chase-camera reads of the pending SmartCamera hint in the
// original x86 game. Require both comparison sequences and unique matches.
inline std::optional<std::array<std::size_t, 2>> find_camera_hint_reads(
    const std::uint8_t* code, std::size_t size, bool* ambiguous = nullptr) {
    if (ambiguous) *ambiguous = false;
    if (!code || size < 25) return std::nullopt;
    std::array<std::size_t, 2> found{};
    std::array<unsigned, 2> counts{};
    for (std::size_t i = 0; i + 25 <= size; ++i) {
        const auto* p = code + i;
        if (p[0] != 0xd9 || (p[1] != 0x82 && p[1] != 0x80) ||
            p[2] != 0x14 || p[3] != 0x09 || p[4] || p[5] ||
            p[6] != 0xd9 || p[7] != 0x05 ||
            p[12] != 0xda || p[13] != 0xe9 || p[14] != 0xdf || p[15] != 0xe0 ||
            p[16] != 0xf6 || p[17] != 0xc4 || p[18] != 0x44) continue;
        unsigned kind;
        if (p[1] == 0x82 && p[19] == 0x7b) kind = 0;
        else if (p[1] == 0x80 && p[19] == 0x0f && p[20] == 0x8b) kind = 1;
        else continue;
        found[kind] = i;
        ++counts[kind];
    }
    if (ambiguous) *ambiguous = counts[0] > 1 || counts[1] > 1;
    if (counts[0] != 1 || counts[1] != 1) return std::nullopt;
    return found;
}

} // namespace psycoop
