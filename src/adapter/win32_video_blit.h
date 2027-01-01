#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>

namespace psycoop {

// Find the call to BlitTexture in the original game's Bink playback loop.
// The argument setup and destination must both match, and the match must be unique.
inline std::optional<std::size_t> find_video_blit_call(
    const std::uint8_t* code, std::size_t size, std::uint32_t code_rva) {
    constexpr std::uint8_t args[] = {
        0x8d, 0x45, 0xac, 0x50, 0x8d, 0x4d, 0x9c, 0x51, 0x6a, 0x02, 0x6a, 0xff,
        0x8b, 0x55, 0xe8, 0x52, 0x8b, 0x8d, 0x68, 0xff, 0xff, 0xff
    };
    if (!code || size < sizeof(args) + 5) return std::nullopt;
    std::optional<std::size_t> found;
    for (std::size_t i = sizeof(args); i + 5 <= size; ++i) {
        if (code[i] != 0xe8 || std::memcmp(code + i - sizeof(args), args, sizeof(args)) != 0) continue;
        std::uint32_t rel;
        std::memcpy(&rel, code + i + 1, sizeof(rel));
        if (code_rva + static_cast<std::uint32_t>(i) + 5u + rel != 0x1163b0u) continue;
        if (found) return std::nullopt;
        found = i;
    }
    return found;
}

} // namespace psycoop
