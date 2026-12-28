#pragma once

// macOS: hides controller presses from the game while a panel is open.
//
// The game has SDL 2 built in, so no library call can be replaced. But every public SDL 2 function
// jumps through a table of pointers (SDL's "dynamic API"), and SDL's own code doesn't use that
// table. Pointing an entry at a function here changes what the game gets and nothing else.
//
// The table isn't named, so an entry is found by reading the jump. SDL's Mac builds from 2.0.9 to
// 2.28.5 all use one of the two shapes below. Anything else is left alone, and the game then keeps
// getting the presses, as before.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "ui/pad_input.h"

namespace psycoop {

// The table entry that an SDL 2 function jumps through, or null when it isn't a plain jump
inline void** sdl2_table_entry(const void* function) {
    if (!function) return nullptr;
    const auto* code = static_cast<const std::uint8_t*>(function);
    // push rbp; mov rbp, rsp; pop rbp; jmp [rip + offset]
    static constexpr std::uint8_t kJump[] = {0x55, 0x48, 0x89, 0xE5, 0x5D, 0xFF, 0x25};
    // push rbp; mov rbp, rsp; mov rax, [rip + offset]; pop rbp; jmp rax
    static constexpr std::uint8_t kLoad[] = {0x55, 0x48, 0x89, 0xE5, 0x48, 0x8B, 0x05};
    static constexpr std::uint8_t kLoadEnd[] = {0x5D, 0xFF, 0xE0};
    constexpr std::size_t kOffsetAt = 7;           // bytes, where the offset is in both
    constexpr std::size_t kNext = kOffsetAt + 4;   // and it counts from after itself
    static_assert(sizeof(kJump) == kOffsetAt && sizeof(kLoad) == kOffsetAt);
    if (std::memcmp(code, kJump, kOffsetAt) != 0 &&
        (std::memcmp(code, kLoad, kOffsetAt) != 0 || std::memcmp(code + kNext, kLoadEnd, sizeof(kLoadEnd)) != 0)) {
        return nullptr;
    }
    std::int32_t offset = 0;
    std::memcpy(&offset, code + kOffsetAt, sizeof(offset));
    return reinterpret_cast<void**>(reinterpret_cast<std::uintptr_t>(code) + kNext + static_cast<std::intptr_t>(offset));
}

// Follows the stick buttons in the events, to find the press that completes the quick menu's
// shortcut. The game gets that event before the menu can open.
struct StickPresses {
    std::array<std::uint8_t, 4> controller{};
    unsigned held = 0;

    // Returns whether both are in after a press
    bool completes(std::uint32_t type, const std::uint8_t* event) {
        if ((type != 0x651 && type != 0x652) || (event[12] != 7 && event[12] != 8)) return false;
        if (std::memcmp(controller.data(), event + 8, controller.size()) != 0) held = 0;
        std::memcpy(controller.data(), event + 8, controller.size());
        const unsigned bit = event[12] == 7 ? 1u : 2u;
        held = type == 0x651 ? held | bit : held & ~bit;
        return type == 0x651 && held == 3u;
    }
};

// One SDL 2 event. Returns whether to hide it. Letting go always gets through.
inline bool sdl2_look_axis(int axis) { return axis == 2 || axis == 3 || axis == 5; }   // the right stick and trigger

inline bool filter_sdl2_pad_event(bool hide, const std::uint8_t* event, StickPresses& sticks, bool look = false) {
    std::uint32_t type = 0;
    std::memcpy(&type, event, sizeof(type));
    // After the type come a time and the controller, 4 bytes each, then the axis, hat or button
    if (sticks.completes(type, event) && pad_input().listening()) return true;
    std::int16_t value = 0;
    std::memcpy(&value, event + 16, sizeof(value));
    if (look && type == 0x650 && sdl2_look_axis(event[12])) return !PadAxisFilter::at_rest(0, value);
    if (!hide) return false;
    switch (type) {
    case 0x600: return !PadAxisFilter::at_rest(event[12], value); // SDL_JOYAXISMOTION
    case 0x602: return event[13] != 0;                            // SDL_JOYHATMOTION
    case 0x603: return true;                                      // SDL_JOYBUTTONDOWN
    case 0x650: return !PadAxisFilter::at_rest(0, value);         // SDL_CONTROLLERAXISMOTION, whose triggers rest at 0
    case 0x651: return true;                                      // SDL_CONTROLLERBUTTONDOWN
    default: return false;
    }
}

// The SDL 2 functions a game can read a controller with
struct Sdl2PadFunctions {
    int (*poll_event)(void*) = nullptr;
    std::uint8_t (*controller_button)(void*, int) = nullptr;
    std::int16_t (*controller_axis)(void*, int) = nullptr;
    std::uint8_t (*joystick_button)(void*, int) = nullptr;
    std::int16_t (*joystick_axis)(void*, int) = nullptr;
    std::uint8_t (*joystick_hat)(void*, int) = nullptr;
};

// Stands in for those functions. There's one game, so there's one of these.
class Sdl2PadHider {
public:
    // `find` gives a function by its SDL name, and `usable` checks an entry before it's changed. Call
    // it once SDL has started, when the table is filled in. Returns how many functions it stands in for.
    template <typename Find, typename Usable, typename Hiding>
    int install(Find find, Usable usable, Hiding hiding) {
        hiding_ = hiding;
        int count = 0;
        const auto take = [&](auto& real, const char* name, auto ours) {
            void** entry = sdl2_table_entry(find(name));
            if (!entry || !usable(entry)) return;
            real = reinterpret_cast<std::remove_reference_t<decltype(real)>>(*entry);
            *entry = reinterpret_cast<void*>(ours);
            ++count;
        };
        take(real_.poll_event, "SDL_PollEvent", &poll_event);
        take(real_.controller_button, "SDL_GameControllerGetButton", &controller_button);
        take(real_.controller_axis, "SDL_GameControllerGetAxis", &controller_axis);
        take(real_.joystick_button, "SDL_JoystickGetButton", &joystick_button);
        take(real_.joystick_axis, "SDL_JoystickGetAxis", &joystick_axis);
        take(real_.joystick_hat, "SDL_JoystickGetHat", &joystick_hat);
        return count;
    }

    // Says whether first person has the right stick and trigger to itself
    void set_looking(bool (*looking)()) { looking_ = looking; }

    // What the controller really holds, for the panels. Null for a function that wasn't replaced.
    const Sdl2PadFunctions& real() const { return real_; }

    static Sdl2PadHider& get() {
        static Sdl2PadHider hider;
        return hider;
    }

private:
    struct Pad {
        const void* device = nullptr;
        PadButtonFilter buttons;
        PadAxisFilter axes;
        std::array<PadButtonFilter, 4> hats;
    };

    // The game's controllers, oldest replaced first when more than fit have been plugged in
    Pad& pad(const void* device) {
        for (auto& p : pads_) {
            if (p.device == device) return p;
        }
        Pad& p = pads_[next_];
        next_ = (next_ + 1) % pads_.size();
        p = Pad{};
        p.device = device;
        return p;
    }
    static bool hiding() { return get().hiding_ && get().hiding_(); }
    static bool looking() { return get().looking_ && get().looking_(); }

    static int poll_event(void* event) {
        auto& self = get();
        int found = self.real_.poll_event(event);
        while (found && event &&
               filter_sdl2_pad_event(hiding(), static_cast<const std::uint8_t*>(event), self.sticks_, looking())) {
            found = self.real_.poll_event(event);
        }
        return found;
    }
    static std::uint8_t controller_button(void* device, int button) {
        auto& self = get();
        const std::uint8_t down = self.real_.controller_button(device, button);
        if (!device || button < 0 || button >= 32) return down;
        const bool shortcut = pad_input().listening() && (button == 7 || button == 8) && self.real_.controller_button(device, 7) &&
                              self.real_.controller_button(device, 8);
        return self.pad(device).buttons.apply_one(shortcut || hiding(), static_cast<unsigned>(button), down != 0) ? 1 : 0;
    }
    static std::int16_t controller_axis(void* device, int axis) {
        const std::int16_t value = get().real_.controller_axis(device, axis);
        return hiding() || (looking() && sdl2_look_axis(axis)) ? std::int16_t{0} : value; // sticks and triggers all rest at 0
    }
    static std::uint8_t joystick_button(void* device, int button) {
        auto& self = get();
        const std::uint8_t down = self.real_.joystick_button(device, button);
        if (!device || button < 0 || button >= 32) return down;
        return self.pad(device).buttons.apply_one(hiding(), static_cast<unsigned>(button), down != 0) ? 1 : 0;
    }
    static std::int16_t joystick_axis(void* device, int axis) {
        auto& self = get();
        const std::int16_t value = self.real_.joystick_axis(device, axis);
        if (!device || axis < 0) return value;
        return self.pad(device).axes.apply(hiding(), static_cast<std::size_t>(axis), value);
    }
    static std::uint8_t joystick_hat(void* device, int hat) {
        auto& self = get();
        const std::uint8_t value = self.real_.joystick_hat(device, hat);
        if (!device || hat < 0 || hat >= 4) return value;
        return self.pad(device).hats[static_cast<std::size_t>(hat)].apply_hat(hiding(), value);
    }

    Sdl2PadFunctions real_;
    bool (*hiding_)() = nullptr;
    bool (*looking_)() = nullptr;
    StickPresses sticks_;
    std::array<Pad, 8> pads_{};
    std::size_t next_ = 0;
};

} // namespace psycoop
