#include "adapter/lua_bridge_script.h"
#include "ui/overlay_mouse.h"

extern "C" {
#include "lauxlib.h"
#include "lualib.h"
}

#include <cstdlib>
#include <iostream>
#include <thread>
#include <vector>

#define PSY_CHECK(cond)                                                                          \
    do {                                                                                         \
        if (!(cond)) {                                                                           \
            std::cerr << "CHECK FAILED (" << __FILE__ << ":" << __LINE__ << "): " #cond "\n";     \
            std::abort();                                                                        \
        }                                                                                        \
    } while (false)

using namespace psycoop;

namespace {

void test_pointer() {
    // Moving toward each slice from the center picks it, clockwise from the top
    constexpr float kTurn = 6.2831853f;
    for (int slot = 0; slot < 8; ++slot) {
        WheelPointer pointer;
        const float angle = kTurn * static_cast<float>(slot) / 8.0f;
        PSY_CHECK(pointer.move(std::sin(angle) * 40.0f, -std::cos(angle) * 40.0f, 8, (slot + 4) % 8) == slot);
    }
    WheelPointer pointer;
    PSY_CHECK(pointer.move(5.0f, 0.0f, 8, 6) == 6);     // a small nudge changes nothing
    PSY_CHECK(pointer.move(5000.0f, 0.0f, 8, 6) == 2);  // a fast flick
    PSY_CHECK(pointer.move(-120.0f, 0.0f, 8, 2) == 6);  // turns back at once
    PSY_CHECK(pointer.move(0.0f, 0.0f, 8, 3) == 3);     // still mouse keeps the keyboard's choice
}

struct DiEvent { // DIDEVICEOBJECTDATA on 32-bit Windows
    std::uint32_t offset, data, time, sequence, app_data;
};

void test_windows() {
    OverlayMouse mouse;
    const std::vector<DiEvent> all{{0, 7, 0, 1, 0}, {4, static_cast<std::uint32_t>(-3), 0, 1, 0},
                                   {12, 0x80, 0, 2, 0}, {12, 0, 0, 3, 0}, {8, 120, 0, 4, 0}};
    auto events = all;
    const auto run = [&] {
        return filter_dinput_mouse_events(mouse, reinterpret_cast<std::uint8_t*>(events.data()), sizeof(DiEvent),
                                          static_cast<std::uint32_t>(events.size()));
    };
    PSY_CHECK(run() == 5); // closed: the game gets everything
    MouseInput in = mouse.take();
    PSY_CHECK(in.dx == 0.0f && !in.clicked);

    mouse.set_capturing(true);
    events = all;
    PSY_CHECK(run() == 1 && events[0].offset == 12 && events[0].data == 0); // only the release is left
    in = mouse.take();
    PSY_CHECK(in.dx == 7.0f && in.dy == -3.0f && in.clicked && !in.held);
    PSY_CHECK(!mouse.take().clicked);

    std::uint8_t keys[256] = {};
    KeyboardStateFilter filter;
    keys[17] = 0x80; // held before the wheel opened
    filter.apply(false, keys);
    keys[28] = 0x80; // pressed while it's open
    filter.apply(true, keys);
    PSY_CHECK(keys[17] == 0x80 && keys[28] == 0);
    keys[28] = 0x80; // still held after it closed
    filter.apply(false, keys);
    PSY_CHECK(keys[28] == 0);
    filter.apply(false, keys); // released
    keys[28] = 0x80;
    filter.apply(false, keys);
    PSY_CHECK(keys[28] == 0x80);
}

void test_linux() {
    OverlayMouse mouse;
    std::uint8_t motion[12] = {4};
    const std::int16_t rel[2] = {9, -4};
    std::memcpy(motion + 8, rel, sizeof(rel));
    const std::uint8_t down[8] = {5, 0, 1}, up[8] = {6, 0, 1}, quit[8] = {12};
    const std::uint8_t key_down[12] = {2, 0, 1, 0, 0, 0, 0, 0, 101}, key_up[12] = {3, 0, 0, 0, 0, 0, 0, 0, 101};
    const std::uint8_t other_key[12] = {2, 0, 1, 0, 0, 0, 0, 0, 102};
    for (const std::uint8_t* e : std::initializer_list<const std::uint8_t*>{motion, down, up, key_down, key_up, quit}) {
        PSY_CHECK(!filter_sdl12_event(mouse, e));
    }
    mouse.set_capturing(true);
    PSY_CHECK(filter_sdl12_event(mouse, motion) && filter_sdl12_event(mouse, down));
    PSY_CHECK(filter_sdl12_event(mouse, key_down));
    PSY_CHECK(mouse.take().held);
    PSY_CHECK(!filter_sdl12_event(mouse, up) && !filter_sdl12_event(mouse, key_up) && !filter_sdl12_event(mouse, quit));
    filter_sdl12_event(mouse, motion);
    const MouseInput in = mouse.take();
    PSY_CHECK(in.dx == 9.0f && in.dy == -4.0f && !in.held);

    // A hidden key that repeats after the wheel closes stays hidden until it's released
    PSY_CHECK(filter_sdl12_event(mouse, key_down));
    mouse.set_capturing(false);
    PSY_CHECK(filter_sdl12_event(mouse, key_down) && !filter_sdl12_event(mouse, other_key));
    PSY_CHECK(!filter_sdl12_event(mouse, key_up) && !filter_sdl12_event(mouse, key_down));

    // Switching to another window closes the wheel. The mouse only leaving the window doesn't.
    const std::uint8_t blur[4] = {1, 0, 2}, mouse_left[4] = {1, 0, 1}, focus[4] = {1, 1, 2};
    mouse.set_capturing(true);
    (void)filter_sdl12_event(mouse, down);
    (void)filter_sdl12_event(mouse, key_down);
    (void)mouse.take();
    PSY_CHECK(!filter_sdl12_event(mouse, mouse_left) && !filter_sdl12_event(mouse, focus));
    PSY_CHECK(!mouse.take().cancelled && mouse.app_focused());
    PSY_CHECK(!filter_sdl12_event(mouse, blur)); // the game still hears about it
    PSY_CHECK(!mouse.app_focused()); // the brain menu stops hiding keys
    const MouseInput lost = mouse.take();
    PSY_CHECK(lost.cancelled && !lost.held);
    mouse.set_capturing(false);
    PSY_CHECK(!filter_sdl12_event(mouse, blur) && !mouse.take().cancelled); // the wheel isn't open
    PSY_CHECK(!filter_sdl12_event(mouse, key_down));
    PSY_CHECK(!filter_sdl12_event(mouse, mouse_left) && !mouse.app_focused());
    PSY_CHECK(!filter_sdl12_event(mouse, focus) && mouse.app_focused());
}

void test_macos() {
    OverlayMouse mouse;
    PSY_CHECK(!filter_ns_event(mouse, 1, 0, 0, false, false) && !filter_ns_event(mouse, 10, 0, 0, false, false));
    mouse.set_capturing(true);
    PSY_CHECK(filter_ns_event(mouse, 5, 6.0, 2.0, false, false) && filter_ns_event(mouse, 1, 0, 0, false, false));
    PSY_CHECK(!filter_ns_event(mouse, 2, 0, 0, false, false));  // release
    PSY_CHECK(!filter_ns_event(mouse, 10, 0, 0, true, false));  // Command-Q
    PSY_CHECK(!filter_ns_event(mouse, 13, 0, 0, false, false)); // app events
    const MouseInput in = mouse.take();
    PSY_CHECK(in.dx == 6.0f && in.dy == 2.0f && in.clicked);
    PSY_CHECK(filter_ns_event(mouse, 10, 0, 0, false, false));
    mouse.set_capturing(false);
    PSY_CHECK(filter_ns_event(mouse, 10, 0, 0, false, true));   // the same key repeating
    PSY_CHECK(!filter_ns_event(mouse, 10, 0, 0, false, false)); // a new press

    // Another key, or a Command shortcut, doesn't bring a hidden key back
    mouse.set_capturing(true);
    PSY_CHECK(filter_ns_event(mouse, 10, 0, 0, false, false, 14));
    PSY_CHECK(!filter_ns_event(mouse, 10, 0, 0, true, false, 12));
    PSY_CHECK(filter_ns_event(mouse, 10, 0, 0, false, true, 14));
    mouse.set_capturing(false);
    PSY_CHECK(filter_ns_event(mouse, 10, 0, 0, false, true, 14));
    PSY_CHECK(!filter_ns_event(mouse, 11, 0, 0, false, false, 14)); // released
    PSY_CHECK(!filter_ns_event(mouse, 10, 0, 0, false, true, 14));
}

void test_never_stuck() {
    OverlayMouse mouse;
    mouse.set_capturing(true);
    PSY_CHECK(mouse.capturing());
    std::this_thread::sleep_for(std::chrono::milliseconds(650)); // the game stopped drawing frames
    PSY_CHECK(!mouse.capturing());
    mouse.focus_lost(); // the wheel still closes once frames resume
    mouse.set_capturing(true);
    PSY_CHECK(mouse.take().cancelled);
}

// The wheel pauses the player with the game's own on/off flag. It must put back what it found.
void test_control_lock() {
    const std::string chunk = kSharedLuaHelperChunk0b;
    const auto begin = chunk.find("function __psycoop_set_controls_paused");
    PSY_CHECK(begin != std::string::npos);
    const std::string script = R"(
        local flag = 0
        function PausePlayerControls(v) flag = v end
        function ControlsArePaused() return flag end
    )" + chunk.substr(begin) + R"(
        local lock = __psycoop_set_controls_paused
        lock(1) assert(flag == 1) lock(0) assert(flag == 0)          -- normal use
        lock(1) lock(1) lock(0) assert(flag == 0)                    -- asked twice
        lock(0) assert(flag == 0)                                    -- nothing to release
        flag = 1 lock(1) lock(0) assert(flag == 1)                   -- the game had paused already
        flag = 0 lock(1) flag = 0 lock(1) lock(0) assert(flag == 0)  -- the game unpaused meanwhile
        __psycoop_local_downed = 1
        lock(1) lock(0) assert(flag == 1)                            -- downed in co-op
    )";
    lua_State* L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1); // only the base library is needed
    lua_pop(L, 1);
    const bool ok = luaL_dostring(L, script.c_str()) == LUA_OK;
    if (!ok) std::cerr << lua_tostring(L, -1) << "\n";
    PSY_CHECK(ok);
    lua_close(L);
}

} // namespace

int main() {
    test_control_lock();
    test_pointer();
    test_windows();
    test_linux();
    test_macos();
    test_never_stuck();
    std::cout << "test_overlay_mouse: ok\n";
}
