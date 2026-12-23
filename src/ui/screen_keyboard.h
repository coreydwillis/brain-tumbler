#pragma once

// The keyboard a controller types with, drawn as lines of text inside the panel that wants the text.
// It only shows while a controller is in use, and a real keyboard keeps working beside it.

#include "ui/pad_input.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace psycoop {

class ScreenKeyboard {
public:
    struct Result {
        char typed = 0;
        bool erase = false;
        bool done = false;
    };
    static constexpr const char* kHint = "D-PAD MOVE | A TYPE | X DELETE | Y SPACE | B BACK";

    // Call when a panel that takes text opens
    void reset() {
        row_ = 1;
        col_ = 0;
        shift_ = false;
        held_ = 0;
        held_sec_ = 0.0f;
    }

    // `pad` and `before` are the PadButton bits held now and on the last frame
    Result tick(std::uint32_t pad, std::uint32_t before, float dt) {
        Result out;
        move(pad & (kPadUp | kPadDown | kPadLeft | kPadRight), before, dt);
        const std::uint32_t pressed = pad & ~before;
        if (pressed & kPadX) out.erase = true;
        else if (pressed & kPadY) out.typed = ' ';
        else if (pressed & kPadA) {
            if (row_ < kLetterRows) {
                out.typed = key(row_, col_);
            } else {
                switch (col_) {
                case 0: shift_ = !shift_; break;
                case 1: out.typed = ' '; break;
                case 2: out.erase = true; break;
                default: out.done = true; break;
                }
            }
        }
        return out;
    }

    std::vector<std::string> lines() const {
        std::vector<std::string> out;
        for (int r = 0; r < kLetterRows; ++r) {
            std::string line;
            for (int c = 0; c < kColumns; ++c) line += mark(std::string(1, key(r, c)), r == row_ && c == col_);
            out.push_back(line);
        }
        std::string last;
        for (int c = 0; c < kActions; ++c) {
            const std::string name = c == 0 && shift_ ? "SHIFT ON" : kActionNames[static_cast<std::size_t>(c)];
            last += mark(name, row_ == kLetterRows && c == col_);
        }
        out.push_back(last);
        return out;
    }

private:
    static constexpr int kLetterRows = 5;
    static constexpr int kColumns = 10;
    static constexpr int kActions = 4;
    static constexpr std::array<const char*, 5> kLower{"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm._/", "@#:;,'!?&+"};
    static constexpr std::array<const char*, 5> kUpper{"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM._/", "()$%^*\"<>~"};
    static constexpr std::array<const char*, 4> kActionNames{"SHIFT", "SPACE", "DELETE", "DONE"};

    char key(int row, int col) const {
        return (shift_ ? kUpper : kLower)[static_cast<std::size_t>(row)][col];
    }
    static std::string mark(const std::string& text, bool on) { return on ? "[" + text + "]" : " " + text + " "; }

    void move(std::uint32_t way, std::uint32_t before, float dt) {
        if (way == 0 || (way & ~before) != 0 || way != held_) {
            held_sec_ = 0.0f;
            held_ = way;
            step(way & ~before);
            return;
        }
        held_sec_ += dt;
        if (held_sec_ < 0.35f) return;
        held_sec_ -= 0.09f;
        step(way);
    }

    void step(std::uint32_t way) {
        const int rows = kLetterRows + 1;
        const int before = row_;
        if (way & kPadUp) row_ = (row_ + rows - 1) % rows;
        if (way & kPadDown) row_ = (row_ + 1) % rows;
        // The four wide keys at the bottom sit under the ten letters
        if (before != kLetterRows && row_ == kLetterRows) col_ = col_ * kActions / kColumns;
        else if (before == kLetterRows && row_ != kLetterRows) col_ = (col_ * kColumns + kColumns / 2) / kActions;
        const int n = row_ == kLetterRows ? kActions : kColumns;
        if (way & kPadLeft) col_ = (col_ + n - 1) % n;
        if (way & kPadRight) col_ = (col_ + 1) % n;
    }

    int row_ = 1;
    int col_ = 0;
    bool shift_ = false;
    std::uint32_t held_ = 0;
    float held_sec_ = 0.0f;
};

} // namespace psycoop
