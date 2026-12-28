#pragma once

// Controller input for the multiplayer panels, shared by the Windows, Linux and macOS hooks.
//
// The panels take the same buttons as the game's own menus: D-pad or left stick to move, A to pick
// and B to go back. While a panel is open, new presses are kept from the game, so A doesn't also
// jump and Start doesn't open the pause menu behind the panel.

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace psycoop {

enum PadButton : std::uint32_t {
    kPadUp = 1u << 0,
    kPadDown = 1u << 1,
    kPadLeft = 1u << 2,
    kPadRight = 1u << 3,
    kPadA = 1u << 4,
    kPadB = 1u << 5,
    kPadX = 1u << 6,
    kPadY = 1u << 7,
    kPadSticks = 1u << 8, // both sticks pressed in at once, which opens the quick menu
};

// How far a stick must go to count as a direction, out of 32767
constexpr int kPadStickPush = 18000;

// Stick directions. Up is negative, as in SDL; XInput has it the other way round.
inline std::uint32_t pad_stick(int x, int y) {
    std::uint32_t out = 0;
    if (y <= -kPadStickPush) out |= kPadUp;
    if (y >= kPadStickPush) out |= kPadDown;
    if (x <= -kPadStickPush) out |= kPadLeft;
    if (x >= kPadStickPush) out |= kPadRight;
    return out;
}

// What the controllers hold now. The hooks write it, the frame reads it.
class PadInput {
public:
    static constexpr std::size_t kPads = 4;
    void set(std::size_t pad, std::uint32_t buttons) {
        if (pad < kPads) held_[pad].store(buttons, std::memory_order_relaxed);
    }
    // The right stick and right trigger, for first person. Up is negative, and the trigger rests at 0.
    struct Look {
        std::int16_t x = 0, y = 0;
        bool trigger = false;
    };
    void set_look(std::size_t pad, int x, int y, bool trigger) {
        if (pad >= kPads) return;
        const auto part = [](int v) { return static_cast<std::uint32_t>((v < -32767 ? -32767 : v > 32767 ? 32767 : v) + 32768); };
        look_[pad].store(part(x) << 16 | (part(y) & 0xFFFEu) | (trigger ? 1u : 0u), std::memory_order_relaxed);
    }
    // The controller whose stick is pushed furthest. Any controller's trigger counts.
    Look look() const {
        Look best;
        long most = -1;
        bool trigger = false;
        for (const auto& l : look_) {
            const std::uint32_t v = l.load(std::memory_order_relaxed);
            const long x = static_cast<long>(v >> 16) - 32768;
            const long y = static_cast<long>(v & 0xFFFEu) - 32768;
            trigger = trigger || (v & 1u) != 0;
            const long push = (x < 0 ? -x : x) + (y < 0 ? -y : y);
            if (push <= most) continue;
            most = push;
            best.x = static_cast<std::int16_t>(x);
            best.y = static_cast<std::int16_t>(y);
        }
        best.trigger = trigger;
        return best;
    }

    std::uint32_t held() const {
        std::uint32_t all = 0;
        for (const auto& h : held_) all |= h.load(std::memory_order_relaxed);
        return all;
    }
    // Off in single player, where pressing both sticks in is the game's own business
    void set_listening(bool on) { listening_.store(on, std::memory_order_relaxed); }
    bool listening() const { return listening_.load(std::memory_order_relaxed); }

private:
    std::array<std::atomic<std::uint32_t>, kPads> held_{};
    static constexpr std::uint32_t kCentered = 0x80008000u;
    std::array<std::atomic<std::uint32_t>, kPads> look_{kCentered, kCentered, kCentered, kCentered};
    std::atomic<bool> listening_{true};
};

inline PadInput& pad_input() {
    static PadInput pad;
    return pad;
}

// Buttons pressed while a panel is open stay hidden until they're released. Buttons that were
// already down keep working, so the game never misses a release.
class PadButtonFilter {
public:
    std::uint32_t apply(bool hide, std::uint32_t buttons, std::uint32_t always_hide = 0) {
        const std::uint32_t pressed = buttons & ~down_;
        hidden_ &= buttons;
        hidden_ |= hide ? pressed : pressed & always_hide;
        down_ = buttons;
        return buttons & ~hidden_;
    }
    // The same for a game that asks for one button at a time
    bool apply_one(bool hide, unsigned button, bool down) {
        const std::uint32_t bit = 1u << (button & 31u);
        return (apply(hide, down ? (down_ | bit) : (down_ & ~bit)) & bit) != 0;
    }

    // A D-pad that reports all its directions at once
    std::uint8_t apply_hat(bool hide, std::uint8_t directions) {
        return static_cast<std::uint8_t>(apply(hide, directions));
    }

private:
    std::uint32_t down_ = 0;
    std::uint32_t hidden_ = 0;
};

// Windows: one XINPUT_STATE, as a packet number then XINPUT_GAMEPAD. The game may skip a state
// whose packet number it has seen, so the number also moves on when hiding starts or stops.
class XInputFilter {
public:
    struct Gamepad {
        std::uint16_t buttons;
        std::uint8_t left_trigger;
        std::uint8_t right_trigger;
        std::int16_t lx, ly, rx, ry;
    };
    static std::uint32_t read(const Gamepad& pad) {
        std::uint32_t out = pad_stick(pad.lx, -static_cast<int>(pad.ly));
        if (pad.buttons & 0x0001) out |= kPadUp;
        if (pad.buttons & 0x0002) out |= kPadDown;
        if (pad.buttons & 0x0004) out |= kPadLeft;
        if (pad.buttons & 0x0008) out |= kPadRight;
        if (pad.buttons & 0x1000) out |= kPadA;
        if (pad.buttons & 0x2000) out |= kPadB;
        if (pad.buttons & 0x4000) out |= kPadX;
        if (pad.buttons & 0x8000) out |= kPadY;
        if ((pad.buttons & 0x00C0) == 0x00C0) out |= kPadSticks;
        return out;
    }
    // How far a trigger must be pulled to count, out of 255
    static constexpr int kTriggerPull = 60;
    static void read_look(PadInput& out, std::size_t index, const Gamepad& pad) {
        out.set_look(index, pad.rx, -static_cast<int>(pad.ry), pad.right_trigger >= kTriggerPull);
    }
    // look is first person, which has the right stick and trigger to itself
    void apply(bool hide, std::uint32_t& packet, Gamepad& pad, bool look = false) {
        const std::uint16_t before = pad.buttons;
        pad.buttons = static_cast<std::uint16_t>(
            buttons_.apply(hide, pad.buttons, pad_input().listening() && (pad.buttons & 0x00C0) == 0x00C0 ? 0x00C0u : 0u));   // the quick menu's shortcut
        if (hide) {
            pad.left_trigger = pad.right_trigger = 0;
            pad.lx = pad.ly = pad.rx = pad.ry = 0;
        }
        if (look) {
            pad.right_trigger = 0;
            pad.rx = pad.ry = 0;
        }
        const bool changing = hide || look || before != pad.buttons;
        if (changing != changing_) ++shift_;
        changing_ = changing;
        packet += shift_;
    }

private:
    PadButtonFilter buttons_;
    bool changing_ = false;
    std::uint32_t shift_ = 0;
};

// Linux: an Xbox controller's axes in SDL 1.2, which the game expects. First person has these to itself.
constexpr int kLinuxLookX = 3, kLinuxLookY = 4, kLinuxLookTrigger = 5;
inline bool linux_look_axis(int axis) { return axis >= kLinuxLookX && axis <= kLinuxLookTrigger; }
inline std::int16_t linux_axis_at_rest(int axis) {
    return axis == kLinuxLookTrigger ? static_cast<std::int16_t>(-32768) : static_cast<std::int16_t>(0);
}

// Linux: SDL 1.2 joystick axes the game asks for. While a panel is open it keeps getting the value
// from before, except that letting go of a stick or trigger always gets through. Triggers rest at
// -32768 on many controllers, so 0 would read as half pressed.
class PadAxisFilter {
public:
    static bool at_rest(std::size_t axis, int value) {
        return (value > -8000 && value < 8000) || (axis >= 2 && value <= -32767);
    }
    std::int16_t apply(bool hide, std::size_t axis, std::int16_t value) {
        if (axis >= last_.size()) return hide ? std::int16_t{0} : value;
        if (!hide || at_rest(axis, value)) last_[axis] = value;
        return last_[axis];
    }

private:
    std::array<std::int16_t, 16> last_{};
};

// Linux: one SDL 1.2 joystick event. Returns whether to hide it. Letting go always gets through.
inline bool filter_sdl12_pad_event(bool hide, const std::uint8_t* event, bool look = false) {
    if (look && event[0] == 7 && linux_look_axis(event[2])) {
        std::int16_t value = 0;
        std::memcpy(&value, event + 4, sizeof(value));
        return !PadAxisFilter::at_rest(event[2], value);
    }
    if (!hide) return false;
    switch (event[0]) {
    case 7: { // SDL_JOYAXISMOTION: type, which, axis, pad, value
        std::int16_t value = 0;
        for (int i = 0; i < 2; ++i) reinterpret_cast<std::uint8_t*>(&value)[i] = event[4 + i];
        return !PadAxisFilter::at_rest(event[2], value);
    }
    case 9: return event[3] != 0; // SDL_JOYHATMOTION: type, which, hat, value
    case 10: return true;         // SDL_JOYBUTTONDOWN
    default: return false;
    }
}

// SDL's hat bits, the same in 1.2 and 2
inline std::uint32_t pad_hat(std::uint8_t hat) {
    return ((hat & 1) ? kPadUp : 0u) | ((hat & 2) ? kPadRight : 0u) | ((hat & 4) ? kPadDown : 0u) |
           ((hat & 8) ? kPadLeft : 0u);
}

} // namespace psycoop
