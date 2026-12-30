#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace psycoop {

struct Win32InputBindings {
    std::uintptr_t get = 0;
    std::uintptr_t set = 0;
    explicit operator bool() const { return get && set; }
};

// Find the paired GetBinding and SetBinding functions in executable PE sections.
// Both functions must match the known layout and refer to an in-image binding table.
inline Win32InputBindings find_win32_input_bindings(const std::uint8_t* image, std::uintptr_t base, std::size_t size) {
    if (!image || size < 0x100 || image[0] != 'M' || image[1] != 'Z') return {};
    const auto u16 = [&](std::size_t at) { std::uint16_t v; std::memcpy(&v, image + at, 2); return v; };
    const auto u32 = [&](std::size_t at) { std::uint32_t v; std::memcpy(&v, image + at, 4); return v; };
    const std::size_t pe = u32(0x3c);
    if (pe > size - 24 || u32(pe) != 0x4550) return {};
    const std::size_t count = u16(pe + 6), sections = pe + 24 + u16(pe + 20);
    if (sections > size || count > (size - sections) / 40) return {};
    constexpr std::uint8_t get_prefix[] = {0x55,0x8b,0xec,0x8b,0x45,0x0c,0x6b,0xc0,0x54,0x8b,0x4d,0x08,0x8b,0x84,0x88};
    constexpr std::uint8_t set_prefix[] = {0x55,0x8b,0xec,0x83,0xec,0x10,0x83,0x7d,0x0c,0x00,0x75};
    Win32InputBindings found{};
    for (std::size_t s = 0; s < count; ++s) {
        const std::size_t sh = sections + s * 40;
        if (!(u32(sh + 36) & 0x20000000u)) continue;
        const std::size_t start = u32(sh + 12), length = u32(sh + 8);
        if (start > size || length > size - start || length < 0x180 + 22) continue;
        for (std::size_t i = start + 0x180; i <= start + length - 22; ++i) {
            if (std::memcmp(image + i, get_prefix, sizeof(get_prefix)) != 0 ||
                image[i + 19] != 0x5d || image[i + 20] != 0xc3 ||
                std::memcmp(image + i - 0x180, set_prefix, sizeof(set_prefix)) != 0) continue;
            const std::uint32_t table = u32(i + 15);
            if (table < base || table - base >= size) continue;
            if (found) return {};
            found = {base + i, base + i - 0x180};
        }
    }
    return found;
}

} // namespace psycoop
