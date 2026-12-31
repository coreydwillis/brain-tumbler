#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>

namespace psycoop {

struct SmartCameraLocation {
    std::uint32_t app_slot;
    std::uint32_t field_offset;
};

// Find the field passed to the SmartCamera profile reader in RefreshGlobalSettings.
// The image must be mapped at its PE virtual base, with relocated pointers if needed.
inline std::optional<SmartCameraLocation> find_win32_smart_camera(
    const std::uint8_t* image, std::uint32_t base, std::size_t size) {
    if (!image || size < 20) return std::nullopt;
    const auto read = [image](std::size_t at) {
        std::uint32_t value;
        std::memcpy(&value, image + at, sizeof(value));
        return value;
    };
    const auto in_image = [base, size](std::uint32_t address, std::size_t length) {
        return address >= base && length <= size && address - base <= size - length;
    };
    std::optional<SmartCameraLocation> found;
    for (std::size_t i = 0; i <= size - 20; ++i) {
        // mov ecx,[app_slot]; add ecx,offset; push ecx; mov edx,[name_slot]; push edx
        if (image[i] != 0x8b || image[i+1] != 0x0d || image[i+6] != 0x81 || image[i+7] != 0xc1 ||
            image[i+12] != 0x51 || image[i+13] != 0x8b || image[i+14] != 0x15 || image[i+19] != 0x52) continue;
        const auto slot = read(i+2), offset = read(i+8), name_slot = read(i+15);
        if (!in_image(slot, 4) || !in_image(name_slot, 4) || offset < 0x80 || offset > 0x1000) continue;
        const auto name = read(name_slot - base);
        constexpr char key[] = "SmartCamera";
        if (!in_image(name, sizeof(key)) || std::memcmp(image + (name - base), key, sizeof(key)) != 0) continue;
        if (found) return std::nullopt;
        found = SmartCameraLocation{slot, offset};
    }
    return found;
}

} // namespace psycoop
