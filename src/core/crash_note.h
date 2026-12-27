#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace psycoop {

// The Windows errors that end a program. Others are used for messages, by debuggers and for C++ exceptions.
inline bool is_crash_code(std::uint32_t code) {
    switch (code) {
        case 0xC0000005: // reading or writing memory that isn't there
        case 0xC0000006: // memory that couldn't be loaded
        case 0xC000001D: // not an instruction
        case 0xC0000094: // dividing by zero
        case 0xC0000096: // an instruction that isn't allowed
        case 0xC00000FD: // out of stack
        case 0xC0000374: // damaged heap
        case 0xC0000409: // damaged stack
            return true;
        default:
            return false;
    }
}

// Decides which of the crashes that the game may recover from get a line in the log
class CrashRepeats {
public:
    // Each place gets a line at most once a second, also when several take turns
    bool worth_a_line(std::uintptr_t where, std::uint32_t now_ms) {
        if (lines_ >= kMost) return false;
        Seen* slot = &seen_[0];   // where this place goes: its own, or a free one, or the oldest
        for (Seen& s : seen_) {
            if (s.used && s.where == where) {
                if (now_ms - s.when_ms < 1000) return false;
                slot = &s;
                break;
            }
            if (slot->used && (!s.used || now_ms - s.when_ms > now_ms - slot->when_ms)) slot = &s;
        }
        *slot = {where, now_ms, true};
        ++lines_;
        return true;
    }

private:
    struct Seen {
        std::uintptr_t where = 0;
        std::uint32_t when_ms = 0;
        bool used = false;
    };
    static constexpr int kMost = 50;   // so the log stays small
    static constexpr int kPlaces = 8;
    Seen seen_[kPlaces];
    int lines_ = 0;
};

// What multiplayer last asked the game to do, for the line that a crash leaves in the log. It's kept in
// fixed memory, because a crash handler can't count on anything else.
class CrashNote {
public:
    // Keeps the start of the script, up to the first bracket, quote or value. What comes after can be a
    // name or a chat message, which don't belong in a log.
    void begin(const char* script) {
        std::size_t n = 0;
        while (*script == ' ' || *script == '\n') ++script;
        while (n + 1 < sizeof(call_) && script[n] && !std::strchr("('\"=\n", script[n])) {
            call_[n] = script[n];
            ++n;
        }
        call_[n] = '\0';
        running_ = true;
    }
    void end() { running_ = false; }

    void set_level(const char* level) {
        std::strncpy(level_, level, sizeof(level_) - 1);
        level_[sizeof(level_) - 1] = '\0';
    }

    const char* call() const { return call_; }
    const char* level() const { return level_; }
    bool running() const { return running_; }

private:
    char call_[80] = {};
    char level_[24] = {};
    bool running_ = false;
};

} // namespace psycoop
