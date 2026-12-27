#pragma once

// Turns the game's own saving off in multiplayer. Journal > Save would put the room's game in one of the player's
// single player slots, and Continue opens the newest save. The game asks ELoadSaveGame::CanSaveGameInSlot before
// every save, by the player or by itself, and leaves everything as it is when the answer is no. So its code is
// replaced with a jump to an answer that is always no, and put back in the start menu.

#include "adapter/win32_scanner.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>

namespace psycoop {

inline constexpr char kSaveOffMessage[] =
    "Save is off in multiplayer, so your single player saves stay as they are. A co-op story saves by itself.";
inline constexpr char kSaveStillOnWarning[] =
    "[multiplayer] WARN: the game's save check wasn't found; Journal > Save still writes to single player slots";

inline std::atomic<bool>& save_refused() {
    static std::atomic<bool> refused{false};
    return refused;
}

// The answer to "can the game save in this slot?". 1 to 5 are the journal's slots. The game saves in 0 and 6 by itself,
// which needs no message.
inline bool refuse_save(int slot) {
    if (slot >= 1 && slot <= 5) save_refused().store(true, std::memory_order_relaxed);
    return false;
}

// Once a frame: true when the player tried to save, and the last message about it is gone.
inline bool save_message_due(std::chrono::steady_clock::time_point now) {
    static std::optional<std::chrono::steady_clock::time_point> last;
    if (!save_refused().exchange(false, std::memory_order_relaxed)) return false;
    if (last && now - *last < std::chrono::seconds(10)) return false;
    last = now;
    return true;
}

// Windows: finds CanSaveGameInSlot by its code. Linux and macOS have its name.
inline std::optional<std::size_t> find_win32_save_check(const std::uint8_t* image, std::size_t size) {
    static const std::string kCode =
        "55 8B EC 83 EC 08 89 4D F8 8B 45 08 50 8B 4D F8 E8 ?? ?? ?? ?? 89 45 FC 0F B6 4D 10 51 8B 55 FC 52 "
        "8B 45 0C 50 8B 4D F8 E8 ?? ?? ?? ?? 8B E5 5D C2 0C 00";
    const auto at = find_byte_pattern(image, size, kCode);
    if (!at || find_byte_pattern(image + *at + 1, size - *at - 1, kCode)) return std::nullopt; // one match, or none
    return at;
}

struct CodeJump {
    std::array<std::uint8_t, 12> code{};
    std::size_t size = 0;
};

// A jump from `from` to `to`, for 32-bit or 64-bit Intel code.
inline CodeJump make_code_jump(std::uint64_t from, std::uint64_t to, bool is_64_bit) {
    CodeJump jump;
    if (is_64_bit) {
        jump.code = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0}; // mov rax, to; jmp rax
        std::memcpy(jump.code.data() + 2, &to, 8);
        jump.size = 12;
    } else {
        const auto distance = static_cast<std::uint32_t>(to - (from + 5));
        jump.code[0] = 0xE9; // jmp to
        std::memcpy(jump.code.data() + 1, &distance, 4);
        jump.size = 5;
    }
    return jump;
}

// Puts the jump in and takes it out. `write_code(at, bytes, size)` makes the code writable and returns whether it worked.
class SaveBlock {
public:
    template <class WriteCode>
    void set(bool block, std::uint8_t* save_check, const void* answer, WriteCode&& write_code) {
        if (!save_check || block == blocked_) return;
        const auto from = reinterpret_cast<std::uintptr_t>(save_check);
        const CodeJump jump = make_code_jump(from, reinterpret_cast<std::uintptr_t>(answer), sizeof(void*) == 8);
        if (block) std::memcpy(original_.data(), save_check, jump.size);
        if (write_code(save_check, block ? jump.code.data() : original_.data(), jump.size)) blocked_ = block;
    }

    bool blocked() const { return blocked_; }

private:
    std::array<std::uint8_t, 12> original_{};
    bool blocked_ = false;
};

} // namespace psycoop
