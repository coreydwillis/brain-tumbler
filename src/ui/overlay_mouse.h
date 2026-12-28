#pragma once

// Mouse input for the emote wheel and the panels, shared by the Windows, Linux and macOS hooks. It
// also decides when to hide input, so keys like Esc reach only the panel and not the game behind it.
//
// The game takes over the mouse (the cursor never moves), so the wheel can't use a cursor
// position. Each platform hook passes the game's own mouse events through here instead. While
// the wheel or a panel is open, the hook also hides new presses and movement from the game. Releases always
// reach the game, so it never thinks a button or key is still held.
//
// First person is the other use. While it's on, movement turns the view and the left button is the mode's,
// so those two are hidden and everything else still reaches the game. An open panel comes first.

#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace psycoop {

struct MouseInput {
    float dx = 0.0f;
    float dy = 0.0f; // down is positive
    bool clicked = false;   // left button went down
    bool cancelled = false; // right button went down
    bool lost_focus = false; // another window came in front
    int scroll = 0;         // wheel steps, down is positive
    bool held = false;      // left button is down now
};

// What first person takes from the mouse
struct LookInput {
    float dx = 0.0f;
    float dy = 0.0f;   // down is positive
    bool held = false; // left button
};

class OverlayMouse {
public:
    // Called every frame with whether the wheel is open.
    void set_capturing(bool capturing) {
        if (capturing) last_frame_ms_.store(now_ms(), std::memory_order_relaxed);
        if (capturing_.exchange(capturing, std::memory_order_acq_rel) != capturing) (void)take();
    }

    // Whether to hide input from the game. Turns itself off if frames stop, so input can't stay blocked.
    bool capturing() const {
        return capturing_.load(std::memory_order_acquire) &&
               now_ms() - last_frame_ms_.load(std::memory_order_relaxed) < 500;
    }

    // Called every frame with whether first person is on.
    void set_looking(bool looking) {
        if (looking) last_look_ms_.store(now_ms(), std::memory_order_relaxed);
        if (looking_.exchange(looking, std::memory_order_acq_rel) != looking) (void)take_look();
    }

    // Turns itself off like capturing()
    bool looking() const {
        return looking_.load(std::memory_order_acquire) && !capturing() &&
               now_ms() - last_look_ms_.load(std::memory_order_relaxed) < 500;
    }

    // Movement since the last call
    LookInput take_look() {
        LookInput in;
        in.dx = static_cast<float>(look_dx_.exchange(0, std::memory_order_relaxed));
        in.dy = static_cast<float>(look_dy_.exchange(0, std::memory_order_relaxed));
        in.held = held_.load(std::memory_order_relaxed);
        return in;
    }

    // Linux can give the same movement twice, as an event and when the game asks for the total. The view
    // takes the total when the game asks for it.
    void note_relative() { last_relative_ms_.store(now_ms(), std::memory_order_relaxed); }
    bool relative_in_use() const { return now_ms() - last_relative_ms_.load(std::memory_order_relaxed) < 500; }

    void move(int dx, int dy) {
        if (looking()) {
            look_dx_.fetch_add(dx, std::memory_order_relaxed);
            look_dy_.fetch_add(dy, std::memory_order_relaxed);
            return;
        }
        if (!capturing()) return;
        dx_.fetch_add(dx, std::memory_order_relaxed);
        dy_.fetch_add(dy, std::memory_order_relaxed);
    }
    void left_button(bool down) {
        held_.store(down, std::memory_order_relaxed);
        if (down && capturing()) clicked_.store(true, std::memory_order_relaxed);
    }
    void right_button(bool down) {
        if (down && capturing()) cancelled_.store(true, std::memory_order_relaxed);
    }

    void scroll(int steps) {
        if (capturing()) scroll_.fetch_add(steps, std::memory_order_relaxed);
    }

    // Closes the wheel. Button and key releases may never arrive once another window is in front.
    void focus_lost() {
        focused_.store(false, std::memory_order_relaxed);
        held_.store(false, std::memory_order_relaxed);
        hidden_keys_.fill(false);
        clear_ns_keys();
        // Not capturing(): the wheel is still open if the game has only stopped drawing.
        if (capturing_.load(std::memory_order_acquire)) lost_focus_.store(true, std::memory_order_relaxed);
    }

    struct MacKeySnapshot {
        std::array<bool, 256> down{};
        bool shift = false;
        bool option = false;
        bool recent_input = false;
    };

    void note_ns_input() {
        last_ns_input_ms_.store(now_ms(), std::memory_order_relaxed);
    }

    void record_ns_key(std::size_t key, bool down) {
        note_ns_input();
        if (key < ns_down_keys_.size()) {
            ns_down_keys_[key].store(down, std::memory_order_relaxed);
            if (down) ns_pressed_keys_[key].store(true, std::memory_order_relaxed);
        }
    }

    void record_ns_modifiers(bool shift, bool option, bool latch = false) {
        note_ns_input();
        ns_shift_.store(shift, std::memory_order_relaxed);
        ns_option_.store(option, std::memory_order_relaxed);
        if (latch) {
            if (shift) ns_shift_latched_.store(true, std::memory_order_relaxed);
            if (option) ns_option_latched_.store(true, std::memory_order_relaxed);
        }
    }

    void clear_ns_keys() {
        for (auto& k : ns_down_keys_) k.store(false, std::memory_order_relaxed);
        for (auto& k : ns_pressed_keys_) k.store(false, std::memory_order_relaxed);
        ns_shift_.store(false, std::memory_order_relaxed);
        ns_option_.store(false, std::memory_order_relaxed);
        ns_shift_latched_.store(false, std::memory_order_relaxed);
        ns_option_latched_.store(false, std::memory_order_relaxed);
        last_ns_input_ms_.store(0, std::memory_order_relaxed);
    }

    MacKeySnapshot take_ns_keys() {
        MacKeySnapshot snap{};
        bool any_down = false;
        for (std::size_t i = 0; i < snap.down.size(); ++i) {
            const bool held = ns_down_keys_[i].load(std::memory_order_relaxed);
            const bool tapped = ns_pressed_keys_[i].exchange(false, std::memory_order_relaxed);
            snap.down[i] = held || tapped;
            if (snap.down[i]) any_down = true;
        }
        const bool shift_latched = ns_shift_latched_.exchange(false, std::memory_order_relaxed);
        const bool opt_latched = ns_option_latched_.exchange(false, std::memory_order_relaxed);
        snap.shift = ns_shift_.load(std::memory_order_relaxed) || shift_latched;
        snap.option = ns_option_.load(std::memory_order_relaxed) || opt_latched;
        const std::int64_t last_ms = last_ns_input_ms_.load(std::memory_order_relaxed);
        snap.recent_input = any_down || (last_ms > 0 && (now_ms() - last_ms) < 5000);
        return snap;
    }

    void focus_gained() { focused_.store(true, std::memory_order_relaxed); }
    // Whether the game window has the keyboard, as far as its focus events have said. Linux only.
    bool app_focused() const { return focused_.load(std::memory_order_relaxed); }

    // For key events on Linux and macOS, from the thread that reads them. Returns whether to hide a
    // key press. A key hidden once stays hidden while it repeats, even after the wheel closes.
    bool key_down(std::size_t key, bool hide, bool repeat) {
        if (key >= hidden_keys_.size()) return hide;
        if (!repeat) hidden_keys_[key] = hide;
        return hidden_keys_[key];
    }
    bool key_hidden(std::size_t key) const { return key < hidden_keys_.size() && hidden_keys_[key]; }
    void key_up(std::size_t key) {
        if (key < hidden_keys_.size()) hidden_keys_[key] = false;
    }

    // Returns what happened since the last call.
    MouseInput take() {
        MouseInput in;
        in.dx = static_cast<float>(dx_.exchange(0, std::memory_order_relaxed));
        in.dy = static_cast<float>(dy_.exchange(0, std::memory_order_relaxed));
        in.clicked = clicked_.exchange(false, std::memory_order_relaxed);
        in.cancelled = cancelled_.exchange(false, std::memory_order_relaxed);
        in.lost_focus = lost_focus_.exchange(false, std::memory_order_relaxed);
        in.scroll = scroll_.exchange(0, std::memory_order_relaxed);
        in.held = held_.load(std::memory_order_relaxed);
        return in;
    }

private:
    static std::int64_t now_ms() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    std::atomic<bool> capturing_{false};
    std::atomic<bool> looking_{false};
    std::atomic<std::int64_t> last_look_ms_{0};
    std::atomic<std::int64_t> last_relative_ms_{-1000};
    std::atomic<int> look_dx_{0};
    std::atomic<int> look_dy_{0};
    std::atomic<bool> focused_{true};
    std::atomic<std::int64_t> last_frame_ms_{0};
    std::atomic<int> dx_{0};
    std::atomic<int> dy_{0};
    std::atomic<bool> clicked_{false};
    std::atomic<bool> cancelled_{false};
    std::atomic<bool> lost_focus_{false};
    std::atomic<int> scroll_{0};
    std::atomic<bool> held_{false};
    std::array<bool, 512> hidden_keys_{}; // more than SDL 1.2 or macOS has
    std::array<std::atomic<bool>, 256> ns_down_keys_{};
    std::array<std::atomic<bool>, 256> ns_pressed_keys_{};
    std::atomic<bool> ns_shift_{false};
    std::atomic<bool> ns_option_{false};
    std::atomic<bool> ns_shift_latched_{false};
    std::atomic<bool> ns_option_latched_{false};
    std::atomic<std::int64_t> last_ns_input_ms_{0};
};

inline OverlayMouse& overlay_mouse() {
    static OverlayMouse mouse;
    return mouse;
}

// Turns mouse movement into a wheel slot. Slot 0 is at the top and slots run clockwise.
class WheelPointer {
public:
    void reset() { x_ = y_ = 0.0f; }

    int move(float dx, float dy, int slots, int current) {
        if (slots <= 0 || (dx == 0.0f && dy == 0.0f)) return current;
        x_ += dx;
        y_ += dy;
        float len = std::sqrt(x_ * x_ + y_ * y_);
        if (len > kMaxReach) { // keep the pointer close, so turning back is immediate
            x_ *= kMaxReach / len;
            y_ *= kMaxReach / len;
            len = kMaxReach;
        }
        if (len < kDeadZone) return current;
        constexpr float kTurn = 6.28318530717958647692f;
        const float slice = kTurn / static_cast<float>(slots);
        float angle = std::atan2(x_, -y_); // 0 = up, clockwise
        if (angle < 0.0f) angle += kTurn;
        float off = std::fabs(angle - static_cast<float>(current) * slice);
        if (off > kTurn * 0.5f) off = kTurn - off;
        if (off < slice * 0.58f) return current; // a little past the edge, so it doesn't flicker
        return static_cast<int>(std::lround(angle / slice)) % slots;
    }

private:
    static constexpr float kDeadZone = 18.0f;
    static constexpr float kMaxReach = 60.0f;
    float x_ = 0.0f;
    float y_ = 0.0f;
};

// Windows: Psychonauts reads the mouse as 20-byte DIDEVICEOBJECTDATA events and the keyboard as a
// 256-byte state. Drops hidden events in place and returns the number left.
inline std::uint32_t filter_dinput_mouse_events(OverlayMouse& mouse, std::uint8_t* events, std::size_t size,
                                                std::uint32_t count) {
    const bool hide = mouse.capturing();
    const bool look = mouse.looking();
    std::uint32_t kept = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint32_t offset = 0;
        std::uint32_t data = 0;
        std::memcpy(&offset, events + i * size, 4);
        std::memcpy(&data, events + i * size + 4, 4);
        const bool button = offset >= 12;
        const bool down = (data & 0x80u) != 0;
        if (offset == 0) mouse.move(static_cast<std::int32_t>(data), 0);
        else if (offset == 4) mouse.move(0, static_cast<std::int32_t>(data));
        else if (offset == 8) mouse.scroll(static_cast<std::int32_t>(data) > 0 ? -1 : 1);
        else if (offset == 12) mouse.left_button(down);
        else if (offset == 13) mouse.right_button(down);
        if (hide && (!button || down)) continue;
        if (look && (offset == 0 || offset == 4 || (offset == 12 && down))) continue;
        if (kept != i) std::memmove(events + kept * size, events + i * size, size);
        ++kept;
    }
    return kept;
}

// A key pressed while the wheel is open stays hidden until it's released. Keys already held keep working.
class KeyboardStateFilter {
public:
    void apply(bool hide, std::uint8_t* keys) {
        for (std::size_t i = 0; i < 256; ++i) {
            const bool down = (keys[i] & 0x80u) != 0;
            if (!down) hidden_[i] = false;
            else if (hide && !down_[i]) hidden_[i] = true;
            down_[i] = down;
            if (hidden_[i]) keys[i] = 0;
        }
    }

private:
    std::array<bool, 256> down_{};
    std::array<bool, 256> hidden_{};
};

// Linux: reads one SDL 1.2 event. Returns whether to hide it from the game.
inline bool filter_sdl12_event(OverlayMouse& mouse, const std::uint8_t* event) {
    const bool hide = mouse.capturing();
    switch (event[0]) {
    case 1: // SDL_ACTIVEEVENT: type, gain, state. 2 is SDL_APPINPUTFOCUS.
        if ((event[2] & 2) != 0) {
            if (event[1] == 0) mouse.focus_lost();
            else mouse.focus_gained();
        }
        return false;
    case 2:   // SDL_KEYDOWN: type, which, state, pad, scancode, pad, key at 8
    case 3: { // SDL_KEYUP
        std::uint32_t key = 0;
        std::memcpy(&key, event + 8, sizeof(key));
        if (event[0] == 3) {
            mouse.key_up(key);
            return false;
        }
        // SDL doesn't mark repeats, but a hidden key can only come down again after its release.
        return mouse.key_down(key, hide, mouse.key_hidden(key));
    }
    case 4: { // SDL_MOUSEMOTION: type, which, state, pad, x, y, xrel, yrel
        std::int16_t rel[2];
        std::memcpy(rel, event + 8, sizeof(rel));
        const bool look = mouse.looking();
        if (!look || !mouse.relative_in_use()) mouse.move(rel[0], rel[1]);
        return hide || look;
    }
    case 5: // SDL_MOUSEBUTTONDOWN: type, which, button
    case 6: // SDL_MOUSEBUTTONUP
        if (event[2] == 1) mouse.left_button(event[0] == 5);
        if (event[2] == 3) mouse.right_button(event[0] == 5);
        if (event[0] == 5 && (event[2] == 4 || event[2] == 5)) mouse.scroll(event[2] == 4 ? -1 : 1); // the wheel
        return event[0] == 5 && (hide || (event[2] == 1 && mouse.looking()));
    default:
        return false;
    }
}

// macOS: the same for one NSEvent, by its type. Command shortcuts always go through.
inline bool filter_ns_event(OverlayMouse& mouse, std::uint64_t type, double dx, double dy, bool command_held,
                            bool repeat, std::size_t key = 0, bool shift_held = false, bool option_held = false) {
    const bool hide = mouse.capturing();
    switch (type) {
    case 1: mouse.note_ns_input(); mouse.left_button(true); return hide || mouse.looking();   // left down
    case 2: mouse.note_ns_input(); mouse.left_button(false); return false; // left up
    case 3: mouse.note_ns_input(); mouse.right_button(true); return hide;  // right down
    case 5: case 6: case 7: case 27:                // moved, or dragged with any button
        mouse.note_ns_input();
        mouse.move(static_cast<int>(std::lround(dx)), static_cast<int>(std::lround(dy)));
        return hide || mouse.looking();
    case 22: // scroll wheel, with the distance in dy. Trackpads send many small ones.
        mouse.note_ns_input();
        if (dy >= 0.5 || dy <= -0.5) mouse.scroll(dy > 0 ? -1 : 1);
        return hide;
    case 10:
        mouse.record_ns_key(key, true);
        mouse.record_ns_modifiers(shift_held, option_held, true);
        return mouse.key_down(key, hide && !command_held, repeat);
    case 11:
        mouse.record_ns_key(key, false);
        mouse.record_ns_modifiers(shift_held, option_held);
        mouse.key_up(key);
        return false;
    case 12: // NSEventTypeFlagsChanged
        mouse.record_ns_modifiers(shift_held, option_held);
        return false;
    default: return false;
    }
}

} // namespace psycoop
