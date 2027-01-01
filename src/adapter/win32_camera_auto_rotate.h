#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>

namespace psycoop {

// ECamera::testAutoRotateMode checks the target pointer and bit 0 of m_90c.
// Match the complete x86 function, which contains no absolute addresses.
inline std::optional<std::size_t> find_camera_auto_rotate(
    const std::uint8_t* code, std::size_t size, bool* ambiguous = nullptr) {
    if (ambiguous) *ambiguous = false;
    constexpr std::uint8_t signature[] = {
        0x55,0x8b,0xec,0x83,0xec,0x08,0x89,0x4d,0xfc,0x8b,0x45,0xfc,
        0x83,0xb8,0x80,0x04,0,0,0,0x74,0x17,0x8b,0x4d,0xfc,0x8b,0x91,
        0x0c,0x09,0,0,0x83,0xe2,0x01,0x74,0x09,0xc7,0x45,0xf8,0x01,
        0,0,0,0xeb,0x07,0xc7,0x45,0xf8,0,0,0,0,0x8a,0x45,0xf8,0x8b,
        0xe5,0x5d,0xc3
    };
    if (!code || size < sizeof(signature)) return std::nullopt;
    std::optional<std::size_t> found;
    for (std::size_t i = 0; i <= size - sizeof(signature); ++i) {
        if (std::memcmp(code + i, signature, sizeof(signature)) != 0) continue;
        if (found) {
            if (ambiguous) *ambiguous = true;
            return std::nullopt;
        }
        found = i;
    }
    return found;
}

} // namespace psycoop
