#include "adapter/win32_smart_camera.h"
#include "adapter/win32_camera_hints.h"
#include "adapter/win32_video_blit.h"
#include "adapter/win32_camera_auto_rotate.h"
#include "adapter/lua_adapter.h"
#include "adapter/lua_bridge_script.h"
#include "adapter/first_person_script.h"
#include "adapter/game_menu_probe.h"
#include "adapter/recomp_input.h"
#include "adapter/sdl2_pads.h"
#include "ui/first_person_view.h"
#include "ui/ingame_overlay_controller.h"
#include "ui/hud_layout.h"
#include "ui/mode_hud_types.h"
#include "ui/overlay_mouse.h"
#include "ui/pad_input.h"
#include "ui/ui_scale.h"

extern "C" {
#include "lauxlib.h"
#include "lualib.h"
}

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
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
    PSY_CHECK(lost.lost_focus && !lost.cancelled && !lost.held);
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

    // In-process NSEvent key & modifier tracking (works without Input Monitoring TCC permission)
    OverlayMouse ns_keys_mouse;
    ns_keys_mouse.set_capturing(true);
    // Fast tap (keyDown + keyUp between frames) is still caught by take_ns_keys() once
    PSY_CHECK(filter_ns_event(ns_keys_mouse, 10, 0, 0, false, false, 0x24, true, false)); // Return + Shift
    PSY_CHECK(!filter_ns_event(ns_keys_mouse, 11, 0, 0, false, false, 0x24, true, false));
    auto snap1 = ns_keys_mouse.take_ns_keys();
    PSY_CHECK(snap1.down[0x24] && snap1.shift && !snap1.option && snap1.recent_input);
    auto snap2 = ns_keys_mouse.take_ns_keys();
    PSY_CHECK(!snap2.down[0x24] && snap2.shift);
    // Held key stays down across frames until keyUp or clear_ns_keys()
    PSY_CHECK(filter_ns_event(ns_keys_mouse, 10, 0, 0, false, false, 0x7D, false, true)); // Down + Option
    PSY_CHECK(ns_keys_mouse.take_ns_keys().down[0x7D]);
    PSY_CHECK(ns_keys_mouse.take_ns_keys().down[0x7D]);
    // NSFlagsChanged (type 12) updates modifier flags without swallowing
    PSY_CHECK(!filter_ns_event(ns_keys_mouse, 12, 0, 0, false, false, 0, false, false));
    auto snap3 = ns_keys_mouse.take_ns_keys();
    PSY_CHECK(snap3.down[0x7D] && !snap3.shift && !snap3.option);
    // Fast chord tap (Option+2 pressed and released, then Option released before flush) keeps Option latched
    PSY_CHECK(filter_ns_event(ns_keys_mouse, 10, 0, 0, false, false, 0x13, false, true)); // 2 + Option
    PSY_CHECK(!filter_ns_event(ns_keys_mouse, 11, 0, 0, false, false, 0x13, false, true));
    PSY_CHECK(!filter_ns_event(ns_keys_mouse, 12, 0, 0, false, false, 0, false, false)); // Option released
    auto snap_chord = ns_keys_mouse.take_ns_keys();
    PSY_CHECK(snap_chord.down[0x13] && snap_chord.option);
    auto snap_after_chord = ns_keys_mouse.take_ns_keys();
    PSY_CHECK(!snap_after_chord.down[0x13] && !snap_after_chord.option);
    // clear_ns_keys() immediately drops recent_input too so deactivation does not linger
    ns_keys_mouse.clear_ns_keys();
    auto snap4 = ns_keys_mouse.take_ns_keys();
    PSY_CHECK(!snap4.down[0x7D] && !snap4.recent_input);
}

void test_never_stuck() {
    OverlayMouse mouse;
    mouse.set_capturing(true);
    PSY_CHECK(mouse.capturing());
    std::this_thread::sleep_for(std::chrono::milliseconds(650)); // the game stopped drawing frames
    PSY_CHECK(!mouse.capturing());
    mouse.focus_lost(); // the wheel still closes once frames resume
    mouse.set_capturing(true);
    const MouseInput in = mouse.take();
    PSY_CHECK(in.lost_focus && !in.cancelled); // a panel stays open, since it wasn't a right click
}

void test_scroll() {
    OverlayMouse mouse;
    mouse.set_capturing(true);
    const std::uint8_t up[12] = {5, 0, 4}, down[12] = {5, 0, 5};
    PSY_CHECK(filter_sdl12_event(mouse, down) && filter_sdl12_event(mouse, down) && filter_sdl12_event(mouse, up));
    PSY_CHECK(mouse.take().scroll == 1);
    PSY_CHECK(filter_ns_event(mouse, 22, 0, 3.0, false, false) && mouse.take().scroll == -1);
    std::uint8_t wheel[20] = {8}; // DIMOFS_Z, then -120
    const std::int32_t back = -120;
    std::memcpy(wheel + 4, &back, 4);
    PSY_CHECK(filter_dinput_mouse_events(mouse, wheel, 20, 1) == 0 && mouse.take().scroll == 1);
}

void test_pads() {
    PSY_CHECK(pad_stick(0, -30000) == kPadUp && pad_stick(30000, 9000) == kPadRight && pad_stick(9000, 9000) == 0);
    PSY_CHECK(pad_hat(1) == kPadUp && pad_hat(6) == (kPadRight | kPadDown));

    // XInput: held when the panel opens keeps working, new presses stay hidden until let go
    XInputFilter xinput;
    std::uint32_t packet = 10;
    XInputFilter::Gamepad pad{0x1000, 200, 0, 0, 32000, 0, 0};
    PSY_CHECK(XInputFilter::read(pad) == (kPadA | kPadUp));
    xinput.apply(false, packet, pad);
    PSY_CHECK(packet == 10 && pad.buttons == 0x1000 && pad.ly == 32000);
    pad.buttons = 0x1010; // A still held, and Start
    xinput.apply(true, packet, pad);
    PSY_CHECK(packet != 10 && pad.buttons == 0x1000 && pad.ly == 0 && pad.left_trigger == 0);
    packet = 11;
    pad = {0x0010, 0, 0, 0, 0, 0, 0};
    xinput.apply(false, packet, pad); // the panel closed with Start still down
    PSY_CHECK(pad.buttons == 0);
    const std::uint32_t before = packet;
    packet = 11;
    pad = {0, 0, 0, 0, 0, 0, 0};
    xinput.apply(false, packet, pad);
    PSY_CHECK(packet != before);
    pad.buttons = 0x0010;
    xinput.apply(false, packet, pad);
    PSY_CHECK(pad.buttons == 0x0010);

    // The second stick of the quick menu's shortcut never reaches the game, before the menu has opened
    pad.buttons = 0x0040;
    xinput.apply(false, packet, pad);
    PSY_CHECK(pad.buttons == 0x0040);
    pad.buttons = 0x00C0;
    PSY_CHECK((XInputFilter::read(pad) & kPadSticks) != 0);
    xinput.apply(false, packet, pad);
    PSY_CHECK(pad.buttons == 0x0040);
    pad.buttons = 0x00C0;
    xinput.apply(true, packet, pad);
    PSY_CHECK(pad.buttons == 0x0040);
    pad.buttons = 0;
    xinput.apply(true, packet, pad);
    pad.buttons = 0x0080;
    xinput.apply(false, packet, pad);
    PSY_CHECK(pad.buttons == 0x0080);

    // SDL 1.2: one button at a time, and axes that rest at -32768
    PadButtonFilter buttons;
    PSY_CHECK(buttons.apply_one(false, 7, true) && buttons.apply_one(true, 7, true) && !buttons.apply_one(true, 0, true));
    PSY_CHECK(!buttons.apply_one(false, 0, true) && !buttons.apply_one(false, 0, false) && buttons.apply_one(false, 0, true));
    PadAxisFilter axes;
    PSY_CHECK(axes.apply(false, 2, -32768) == -32768 && axes.apply(true, 2, 20000) == -32768);
    PSY_CHECK(axes.apply(false, 0, 30000) == 30000 && axes.apply(true, 0, 100) == 100 && axes.apply(true, 0, -30000) == 100);
    std::uint8_t press[8] = {10, 0, 1, 1}, release[8] = {11, 0, 1, 0}, push[8] = {7, 0, 0, 0, 0x30, 0x75}, rest[8] = {7, 0, 0};
    PSY_CHECK(filter_sdl12_pad_event(true, press) && !filter_sdl12_pad_event(true, release) && !filter_sdl12_pad_event(false, press));
    PSY_CHECK(filter_sdl12_pad_event(true, push) && !filter_sdl12_pad_event(true, rest));
}

// Made-up code in the same shape as the game's
void test_game_menu_probe() {
    std::vector<std::uint8_t> exe(0x1000, 0xCC);
    const auto put = [&](std::vector<std::uint8_t>& to, std::size_t at, std::initializer_list<int> bytes) {
        for (const int b : bytes) to[at++] = static_cast<std::uint8_t>(b);
    };
    PSY_CHECK(!find_win32_game_menu(exe.data(), 0x400000, exe.size()));
    std::memcpy(&exe[0x800], "DebugToggleInGameMenu", 22);
    put(exe, 0x100, {0x68, 0x00, 0x08, 0x40, 0x00, 0x68, 0x00, 0x02, 0x40, 0x00, 0xB9}); // push name, push function
    put(exe, 0x200, {0x55, 0x8B, 0xEC, 0xA1, 0x20, 0x0C, 0x40, 0x00, 0x8B, 0x88, 0x64, 0x8C, 0x00, 0x00, 0xE8});
    const auto found = find_win32_game_menu(exe.data(), 0x400000, exe.size());
    PSY_CHECK(found && found->game_app_slot == 0x400C20 && found->menu_offset == 0x8C64);

    // A wrapper that calls the real function, which sits before it
    std::memmove(&exe[0x180], &exe[0x200], 15);
    std::fill(exe.begin() + 0x200, exe.begin() + 0x20F, static_cast<std::uint8_t>(0x90));
    put(exe, 0x204, {0xE8, 0x77, 0xFF, 0xFF, 0xFF}); // 0x209 - 0x89 = 0x180
    const auto before = find_win32_game_menu(exe.data(), 0x400000, exe.size());
    PSY_CHECK(before && before->game_app_slot == 0x400C20 && before->menu_offset == 0x8C64);

    std::vector<std::uint8_t> text(0x200, 0x90);
    const auto call = [&](std::size_t at, int offset) {
        put(text, at, {0x48, 0x8B, 0xB8, offset & 255, offset >> 8, 0, 0, 0xE8});
        const std::int32_t rel = 0x1F0 - static_cast<std::int32_t>(at + 12);
        std::memcpy(&text[at + 8], &rel, 4);
    };
    call(0x20, 0x9100);
    PSY_CHECK(find_macos_game_menu_offset(text.data(), 0x5000, text.size(), 0x51F0) == 0); // one call isn't enough
    call(0x60, 0x9100);
    call(0xA0, 0x9200);
    PSY_CHECK(find_macos_game_menu_offset(text.data(), 0x5000, text.size(), 0x51F0) == 0x9100);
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

// During a round, the game's own exits lead back to the same map, near where the player was
void test_locked_map() {
    const std::string script = R"(
        strfind, strupper, loaded = string.find, string.upper, nil
        saved, Global, __psycoop_level, __psycoop_level_age = {}, {player = {}}, "CAMA", 100
        function LoadNewLevel(name) loaded = name end
        function __psycoop_call_exact(f, a) return f(a[1]) end
        function __psycoop_hud_msg(m) msg = m end
        function __psycoop_teleport_local(x, y, z) px, py, pz = x, y, z end
        px, py, pz = 0, 0, 0
        function GetPosition() return px, py, pz end
        function stand(x) px, py = x, x / 100 for i = 1, 6 do __psycoop_tick_exits() end end
    )" + [] {   // Lua 5.4 has no arg table in functions that take "..."
        std::string s = kSharedLuaHelperChunkExits;
        const std::string from = "LoadNewLevel = function(...)";
        const auto at = s.find(from);
        PSY_CHECK(at != std::string::npos);
        return s.insert(at + from.size(), " local arg = {...}");
    }() + R"(
        LoadNewLevel("CAGP") assert(loaded == "CAGP" and __psycoop_next_level == "CAGP")   -- no round, no lock
        stand(5000) __psycoop_locked_map = "CAMA"
        for x = 0, 2000, 100 do stand(x) end
        LoadNewLevel("cagp") assert(loaded == "CAMA" and __psycoop_next_level == "CAMA")
        assert(saved.Global.psycoopBackX >= 900 and saved.Global.psycoopBackX <= 1500)
        px, __psycoop_level_age, __psycoop_trail = -9000, 10, {}
        __psycoop_tick_exits() assert(px == -9000)                   -- still loading
        __psycoop_level_age = 100
        __psycoop_tick_exits() assert(px >= 900 and msg and not saved.Global.psycoopBackMap)
        LoadNewLevel("STMU") assert(loaded == "STMU")                -- quitting still works
        __psycoop_own_warp = 1 LoadNewLevel("MMI1") assert(loaded == "MMI1")   -- the host's own warps too
        __psycoop_own_warp = 0 __psycoop_trail = {}
        LoadNewLevel("CASA") assert(loaded == "CAMA" and not saved.Global.psycoopBackMap)
    )";
    lua_State* L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, "string", luaopen_string, 1);
    lua_settop(L, 0);
    const bool ok = luaL_dostring(L, script.c_str()) == LUA_OK;
    if (!ok) std::cerr << lua_tostring(L, -1) << "\n";
    PSY_CHECK(ok);
    lua_close(L);
}

// In Floor Is Lava a hit pushes without hurting, and players who are out can't do it
void test_lava_push() {
    const std::string chunk = kSharedLuaHelperChunk3;
    const auto begin = chunk.find("function __psycoop_check_friendly_fire");
    PSY_CHECK(begin != std::string::npos);
    const std::string script = R"(
        strfind, strlower, sqrt = string.find, string.lower, math.sqrt
        __psycoop_friendly_fire, __psycoop_hit_count, hurt, vx = 1, 0, 0, 0
        __psycoop_ff_last_seq, __psycoop_puppet_names, Global = {}, {}, {player = {}}
        function __psycoop_is_combat_or_psi_anim() return 1 end
        function __psycoop_anim_seq_tag() return "" end
        function __psycoop_hurt_local_player(d) hurt = hurt + d end
        function __psycoop_play_sfx() end
        function __psycoop_hud_msg(m) msg = m end
        function GetPosition() return 100, 0, 0 end
        function SetVelocity(p, x) vx = x end
        function hit(id) __psycoop_ff_iframes, vx = 0, 0 __psycoop_check_friendly_fire(id, 0, 0, 0, 0, "punch") end
    )" + chunk.substr(begin) + R"(
        hit(1) assert(hurt == 1 and vx > 0)
        local usual = vx
        __psycoop_lava_y, __psycoop_lava_out = 200, ",3,"
        hit(1) assert(hurt == 1 and vx > usual and __psycoop_hit_by == "1:2")
        hit(3) assert(vx == 0 and __psycoop_hit_count == 2)
        hit(13) assert(vx > 0)
    )";
    lua_State* L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, "string", luaopen_string, 1);
    luaL_requiref(L, "math", luaopen_math, 1);
    lua_settop(L, 0);
    const bool ok = luaL_dostring(L, script.c_str()) == LUA_OK;
    if (!ok) std::cerr << lua_tostring(L, -1) << "\n";
    PSY_CHECK(ok);
    lua_close(L);
}

// The ring around the King of the Mind spot is as big as the area that scores, lies on the floor, and shows who holds it
void test_king_ring() {
    const std::string script = R"(
        spawned, now, casts, Global, __psycoop_level_age = 0, 0, 0, {player = {}}, 100
        floor = math.floor
        sin, cos = function(d) return math.sin(math.rad(d)) end, function(d) return math.cos(math.rad(d)) end
        function height(x, z) return x * 0.4 end
        function CheckForCollision(x, y, z, x2, y2, z2)
            casts = casts + 1
            local h = height(x, z)
            if not h or h > y or h < y2 then return 0 end
            return 1, x, h, z, 0, 1, 0
        end
        function __psycoop_fx_now() return now end
        function __psycoop_countdown(t) return math.max(0, t - 1) end
        function __psycoop_spawn_fx_prop() spawned = spawned + 1 return {} end
        function __psycoop_set_ent_visible(e, v) e.visible = v end
        function IsDead(e) return e.dead or 0 end
        function GetBoundingBox() return 0, 0, 0, 50, 40, 50 end
        function SetScale(e, x, y, z) e.sx, e.sy, e.sz = x, y, z end
        function SetPosition(e, x, y, z) e.x, e.y, e.z = x, y, z end
        function SetEntityColor(e, r, g, b) e.r, e.g, e.b = r, g, b end
        function SetEntityAlpha(e, a) e.a = a end
        function ticks(n) for i = 1, n do now = now + 1 / 60 __psycoop_tick_ring() end end
    )" + std::string(kSharedLuaHelperChunkRing) + R"(
        local pieces = __psycoop_ring_ents
        ticks(5) assert(spawned == 0)
        __psycoop_show_ring(0, 0, 0, 0, 0) ticks(5) assert(spawned == 0)
        __psycoop_show_ring(0, 0, 0, 6000, 0) assert(not __psycoop_ring)
        __psycoop_show_ring(0, 0, 0, 6000, 5) assert(__psycoop_ring and __psycoop_ring.r == 6000)
        __psycoop_hide_ring()      -- the size hasn't arrived yet
        __psycoop_show_ring(1000, 400, 50, 280, 0) ticks(20)
        assert(spawned == 32 and #pieces == 32)
        for i, e in ipairs(pieces) do
            local far = math.sqrt((e.x - 1000) ^ 2 + (e.z - 50) ^ 2) + e.sz * 50
            assert(math.abs(far - 280) < 0.5 and math.abs(e.y - height(e.x)) < 5 and e.visible == 1)
            local after = pieces[i % 32 + 1]
            assert(math.sqrt((e.x - after.x) ^ 2 + (e.z - after.z) ^ 2) < 60)  -- no gaps
        end
        assert(pieces[1].r > pieces[1].b and pieces[1].g > pieces[1].b)        -- gold
        casts = 0 __psycoop_show_ring(1000, 400, 50, 280, 3) ticks(20) assert(casts == 0 and pieces[9].r > pieces[9].g + 0.5)
        __psycoop_show_ring(1000, 400, 50, 280, 4) ticks(1) assert(pieces[9].b > 0.9)
        __psycoop_show_ring(1000, 400, 50, 280, 2)
        local gold, white = 0, 0
        for i = 1, 60 do ticks(1) if pieces[1].b == 1 then white = white + 1 else gold = gold + 1 end end
        assert(gold > 20 and white > 20)
        -- It moves with the spot. Under a roof it stays on the floor, and over a hole there's none of it.
        height = function(x, z) if x > 5200 then return nil end return x < 4900 and 60 or 0 end
        __psycoop_show_ring(5000, 0, 0, 280, 1) ticks(1)
        local hidden = 0
        for i, e in ipairs(pieces) do
            assert(math.abs(e.x - 5000) < 281 and (e.visible == 0) == (e.x > 5200))
            if e.visible == 0 then hidden = hidden + 1 else assert(e.y == height(e.x) + 4) end
        end
        assert(hidden > 5 and spawned == 32)
        pieces[3].dead = 1 __psycoop_show_ring(5000, 0, 0, 280, 1) ticks(1) assert(spawned == 33)
        height = function(x, z) return 0 end
        __psycoop_show_ring(0, 0, 0, 6000, 5) ticks(8)
        local halfChord = (6000 - 8) * math.sin(math.pi / 32)
        local centerRadius = (6000 - 8) * math.cos(math.pi / 32)
        for i, e in ipairs(pieces) do
            local radius = math.sqrt(e.x ^ 2 + e.z ^ 2)
            assert(math.abs(radius - centerRadius) < 0.5 and e.sx * 50 >= halfChord and e.visible == 1)
        end
        casts = 0
        for frame = 1, 8 do
            local before = casts
            __psycoop_show_ring(10, 0, 20, 6000 - frame * 10, 5)
            ticks(1)
            assert(casts - before <= 8)  -- at most four pieces, with a fallback trace each
        end
        ticks(8)
        for i, e in ipairs(pieces) do
            local radius = math.sqrt((e.x - 10) ^ 2 + (e.z - 20) ^ 2)
            assert(math.abs(radius - (5920 - 8) * math.cos(math.pi / 32)) < 0.5 and e.visible == 1)
        end
        __psycoop_show_ring(0, 0, 0, 280, 0) ticks(1)
        assert(math.abs(pieces[1].sx * 50 - 24) < 0.5)
        __psycoop_hide_ring() for i, e in ipairs(pieces) do assert(e.visible == 0) end
        __psycoop_show_ring(1000, 400, 50, 280, 0) ticks(300) for i, e in ipairs(pieces) do assert(e.visible == 0) end   -- the round is gone
    )";
    lua_State* L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, "math", luaopen_math, 1);
    lua_settop(L, 0);
    const bool ok = luaL_dostring(L, script.c_str()) == LUA_OK;
    if (!ok) std::cerr << lua_tostring(L, -1) << "\n";
    PSY_CHECK(ok);
    lua_close(L);
}

// The lava rises into place, sits exactly at the host's height while it can hurt, and goes away
void test_lava_sheet() {
    const std::string script = R"(
        __psycoop_level_age = 100
        spawned, killed, broken = 0, 0, 0
        function __psycoop_spawn_fx_prop()
            spawned = spawned + 1
            if broken == 1 then return nil end
            return {}
        end
        function __psycoop_safe_kill(e) if e then killed = killed + 1 end end
        function __psycoop_set_ent_visible(e, v) e.visible = v end
        function IsDead(e) return e.dead or 0 end
        function GetBoundingBox() return 0, 0, 0, 50, 40, 50 end
        function GetCameraPosition() return 7, 900, 9 end
        function SetScale(e, x, y, z) e.sx, e.sy, e.sz = x, y, z end
        function SetPosition(e, x, y, z) e.x, e.y, e.z = x, y, z end
        function SetEntityColor(e, r, g, b) e.r, e.g, e.b = r, g, b end
        function SetEntityAlpha(e, a) e.a = a end
        function __psycoop_countdown(t) return t - 1 end
        function __psycoop_show_ring(x, y, z, r, state)
            __psycoop_ring = {x = x, y = y, z = z, r = r, state = state}
        end
        function __psycoop_hide_ring() __psycoop_ring = nil end
        function near(a, b) return a - b < 0.6 and b - a < 0.6 end
        function ticks(n) for i = 1, n do __psycoop_tick_lava() end end
    )" + std::string(kSharedLuaHelperChunkLava) + R"(
        __psycoop_tick_br_zone() assert(spawned == 0)
        __psycoop_set_br_zone(10, 20, 30, 6000)
        __psycoop_tick_br_zone()
        assert(__psycoop_ring and __psycoop_ring.r == 6000 and __psycoop_ring.state == 5)
        __psycoop_set_br_zone(10, 20, 30, 2800)
        __psycoop_tick_br_zone()
        local orb = __psycoop_br_zone_ent
        assert(orb and orb.x == 10 and orb.y == 20 and orb.z == 30)
        assert(near(orb.sx * 50, 2800) and near(orb.sy * 40, 2800) and orb.a == 0.16)
        assert(__psycoop_ring and __psycoop_ring.r == 2800 and __psycoop_ring.state == 5)
        __psycoop_set_br_zone(10, 20, 30, 260)
        __psycoop_tick_br_zone()
        assert(__psycoop_br_zone_ent == orb and near(orb.sx * 50, 260))
        assert(__psycoop_ring.r == 260)
        __psycoop_set_br_zone(0, 0, 0, 0)
        assert(not __psycoop_br_zone_ent and not __psycoop_ring and killed == 1)
        __psycoop_set_br_zone(1, 2, 3, 10)
        for i = 1, 241 do __psycoop_tick_br_zone() end
        assert(not __psycoop_br_zone and killed == 2)
        broken = 1
        __psycoop_set_br_zone(10, 20, 30, 2800) __psycoop_tick_br_zone()
        assert(not __psycoop_br_zone_ent and __psycoop_ring and __psycoop_ring.r == 2800)
        __psycoop_clear_br_zone()
        assert(not __psycoop_ring)
        broken = 0
        spawned, killed = 0, 0
        __psycoop_set_br_zone(10, 20, 30, 2800, 260) __psycoop_tick_br_zone()
        local preview = __psycoop_br_final_ent
        assert(preview and preview ~= __psycoop_br_zone_ent and spawned == 2)
        assert(near(preview.sx * 50, 260) and preview.a == 0.24 and preview.b == 1.0)
        assert(preview.x == 10 and preview.y == 20 and preview.z == 30 and preview.visible == 1)
        __psycoop_set_br_zone(11, 21, 31, 1000, 300) __psycoop_tick_br_zone()
        assert(__psycoop_br_final_ent == preview and near(preview.sx * 50, 300) and preview.x == 11)
        __psycoop_set_br_zone(11, 21, 31, 300, 300) __psycoop_tick_br_zone()
        assert(not __psycoop_br_final_ent and killed == 1)
        __psycoop_set_br_zone(11, 21, 31, 1000, 300) __psycoop_tick_br_zone()
        __psycoop_clear_br_zone()
        assert(not __psycoop_br_final_ent and not __psycoop_br_zone_ent and killed == 3)
        Global = {player = {x = 1010, y = 50, z = 30}}
        function GetPosition(e) return e.x, e.y, e.z end
        __psycoop_set_br_zone(10, 20, 30, 1000) __psycoop_tick_br_zone()
        assert(not __psycoop_br_storm_ent) -- on the boundary
        Global.player.x = 1011 __psycoop_tick_br_zone()
        local warning = __psycoop_br_storm_ent
        assert(warning and warning.visible == 1 and warning.x == 1011 and warning.y == 125 and warning.r == 1)
        Global.player.x = 500 __psycoop_tick_br_zone() assert(warning.visible == 0)
        __psycoop_set_br_zone(10, 20, 30, 400) __psycoop_tick_br_zone()
        assert(__psycoop_br_storm_ent == warning and warning.visible == 1) -- zone shrank
        __psycoop_photo_mode = 1 __psycoop_tick_br_zone() assert(warning.visible == 0)
        __psycoop_photo_mode = 0 __psycoop_clear_br_zone() assert(not __psycoop_br_storm_ent)
        Global, GetPosition = nil, nil
        spawned, killed = 0, 0
        function top() return __psycoop_lava_ents[1] end
        ticks(3) assert(spawned == 0)                      -- no lava in other modes
        __psycoop_set_lava(200, 0) ticks(1)
        local ent = top()
        assert(spawned == 3 and ent.visible == 1 and ent.y < 100)
        assert(__psycoop_lava_ents[2].visible == 0 and __psycoop_lava_ents[3].visible == 0)
        assert(ent.sx * 50 == 15000 and near(ent.sy * 40, 6))
        local low = ent.y
        ticks(20) assert(ent.y > low and ent.y < 194)      -- rising
        ticks(300) assert(near(ent.y + 6, 200) and ent.x == 7 and ent.z == 9)
        local calm = ent.a
        __psycoop_set_lava(265, 1) ticks(1)
        assert(ent.y + 6 == 265 and ent.a > calm and ent.r > ent.g)
        assert(__psycoop_lava_ents[3].visible == 1 and __psycoop_lava_ents[3].y < ent.y)
        ent.dead = 1 ticks(1) assert(spawned == 4 and top() ~= ent and top().y + 6 == 265)
        broken = 1 __psycoop_lava_ents[2].dead = 1 __psycoop_set_lava(300, 1) ticks(30)
        assert(top().y + 6 == 300 and __psycoop_lava_ents[3].y < 300)   -- one is lost, the others still move
        spawned, broken = 4, 0
        __psycoop_clear_lava() assert(killed == 2)
        ticks(5) assert(spawned == 4)
        -- the highest collectible near the player, and nothing else
        strfind, strlower = string.find, string.lower
        local things = {{Type = "Global.Collectibles.Figment", at = 300}, {Name = "PsiCard2", at = 700},
                        {Name = "Bird", Type = "Global.Characters.Bird", at = 2000}, {Name = "PsyCoopLava_1", at = 3000}}
        Global = {player = {}}
        function GetPosition(e) return 5, e.at or 0, 5 end
        function ForEachEntityInRadius(x, y, z, r, cb) for _, t in ipairs(things) do cb(t) end end
        __psycoop_scan_heights() assert(__psycoop_highest_item == "700;5,300,5")
        -- and the lowest five, each a few metres from the others
        things = {}
        for i, y in ipairs({900, 200, 700, 210, 400, 800, 300, 600}) do things[i] = {Name = "Figment", at = y, x = i * 400} end
        things[9] = {Name = "Figment", at = 150, x = 830}        -- beside the one at 200, and lower
        function GetPosition(e) return e.x or 5, e.at or 0, 5 end
        __psycoop_scan_heights()
        assert(__psycoop_highest_item == "900;830,150,5;1600,210,5;2800,300,5;2000,400,5;3200,600,5", __psycoop_highest_item)
        things = {} __psycoop_scan_heights() assert(__psycoop_highest_item == "")
        broken = 1 __psycoop_set_lava(50, 0) ticks(50)
        assert(spawned == 13)                              -- stops trying if the model won't load
        __psycoop_clear_lava() assert(killed == 2)
    )";
    lua_State* L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, "string", luaopen_string, 1);
    lua_settop(L, 0);
    const bool ok = luaL_dostring(L, script.c_str()) == LUA_OK;
    if (!ok) std::cerr << lua_tostring(L, -1) << "\n";
    PSY_CHECK(ok);
    lua_close(L);
}

// Someone who is out runs out of health, flies as a figment, and comes back where they last stood
void test_ghost() {
    const std::string script = R"(
        sqrt, sin = math.sqrt, function() return 0 end
        PHYSICS_APPLYGRAVITY, PHYSICS_COLLIDER = 1, 2
        raz = {x = 0, y = 0, z = 0, flags = {}, stats = {psiHealth = 10, maxHealth = 12}}
        Global, fx, paused, stick, view = {player = raz}, {}, 0, {0, 0}, {0, -0.25, 1}
        __psycoop_level, __psycoop_level_age, __psycoop_local_slot = "CAMA", 100, 1
        __psycoop_trail = {{x = 5, y = 1, z = 6}}
        function GetPosition(e) return e.x, e.y, e.z end
        function SetPosition(e, x, y, z) e.x, e.y, e.z = x, y, z end
        __psycoop_teleport_local = function(x, y, z) SetPosition(raz, x, y, z) end
        function SetVelocity() end
        function SetOrientation() end
        function SetPhysicsFlag(e, f, v) e.flags[f] = v end
        function SetEntitySolidColorIntensity(e, v) e.tint = v end
        function SetSkeletonScale(e, x, y, z) e.sz = z end
        function SetScale(e, x, y, z) e.sz = z end
        function LoadAnim(e, a) e.anim = a end
        function GetPlayerControlCameraRelativeVector() return stick[1], 0, stick[2] end
        function GetCameraViewVector() return view[1], view[2], view[3] end
        function __psycoop_burst_fx(n) fx[n] = (fx[n] or 0) + 1 end
        function __psycoop_set_controls_paused(v) paused = v end
        function __psycoop_set_ent_visible(e, v) e.visible = v end
        function ticks(n) for i = 1, n do __psycoop_tick_ghost() end end
    )" + std::string(kSharedLuaHelperChunkGhost) + R"(
        ticks(5) assert(raz.stats.psiHealth == 10 and not raz.anim)
        __psycoop_set_ghost(1, 0) ticks(1)
        assert(__psycoop_ghost_state == 1 and paused == 1 and raz.anim == "anims/dartnew/death.jan")
        -- Never 0, which would cost a life. And it changes once: the game's health bar makes a halo for
        -- every frame it sees a change, and crashes after 25
        assert(raz.stats.psiHealth == 0.01)
        local changes, was = 0, raz.stats.psiHealth
        for i = 1, 45 do ticks(1) if raz.stats.psiHealth ~= was then changes, was = changes + 1, raz.stats.psiHealth end end
        assert(changes == 0)
        ticks(20) assert(__psycoop_ghost_state == 2 and raz.sz < 0.2 and raz.tint > 0)
        assert(raz.flags[1] == 0 and raz.flags[2] == 0 and fx["Global.Effects.FigmentFX"] == 1)
        local y = raz.y
        stick = {0, 1} ticks(20) assert(raz.z > 300 and raz.z < 460 and raz.y == y)     -- looking level
        view = {0, 0.6, 0.8} ticks(20) assert(raz.y > y + 100)          -- looking up
        view = {0, -0.8, 0.6} ticks(900) assert(raz.y == -1000 and raz.z <= 8001)
        __psycoop_lava_y = 300 ticks(1) assert(raz.y == 360)            -- above the lava
        __psycoop_controls_held = 1 ticks(40) local z = raz.z stick = {0, -1} ticks(5) assert(raz.z == z)   -- chat is open
        __psycoop_set_ghost(1, 1) assert(__psycoop_ghost_state == 2)    -- being told again changes nothing
        __psycoop_set_ghost(0)
        assert(raz.x == 5 and raz.z == 6 and raz.stats.psiHealth == 12 and raz.sz == 1 and raz.tint == 0)
        assert(raz.flags[1] == 1 and fx["Global.Effects.RazRespawnFX"] == 1)
        ticks(5) assert(__psycoop_ghost_state == 0)
        -- Late, or after a level change: no death
        fx = {} __psycoop_set_ghost(1, 1) ticks(1)
        assert(__psycoop_ghost_state == 2 and not fx["Global.Effects.RazPreDeathFX"])
        __psycoop_set_ghost(0)
        -- A fatal hit the host never confirms doesn't leave the player stuck
        raz.stats.psiHealth = 3 __psycoop_start_dying() ticks(149) assert(__psycoop_ghost_state == 1)
        ticks(1) assert(__psycoop_ghost_state == 0 and raz.stats.psiHealth == 3 and paused == 0)
        -- The game's own death finishes first
        raz.stats.psiHealth = 0 __psycoop_set_ghost(1, 0) ticks(100)
        assert(__psycoop_ghost_state == 1 and raz.stats.psiHealth == 0)
        raz.stats.psiHealth = 12 ticks(1) assert(__psycoop_ghost_state == 2)
        __psycoop_set_ghost(0)
        -- In modes that don't eliminate, running out of health only costs a few seconds, and nobody flies
        __psycoop_elim_rule, __psycoop_controls_held, raz.x, raz.y, raz.z = 3, nil, 100, 0, 200
        raz.stats.psiHealth = 3 paused = 0 stick = {0, 1} __psycoop_start_dying() assert(paused == 1)
        ticks(61) assert(__psycoop_ghost_state == 2 and paused == 0 and raz.x == 100 and raz.z == 200)
        ticks(88) assert(__psycoop_ghost_state == 2 and raz.z == 200)
        ticks(3) assert(__psycoop_ghost_state == 0 and raz.x == 5 and raz.z == 6 and raz.stats.psiHealth == 12 and raz.sz == 1)
        __psycoop_start_dying() ticks(10) __psycoop_elim_rule = 2 ticks(1)     -- the round ends first
        assert(__psycoop_ghost_state == 0 and paused == 0 and raz.stats.psiHealth == 12)
        -- The same speed on every computer, however often this runs
        local function flown(calls)
            local clock = 0
            function GetGameTimeSecs() return clock end
            __psycoop_set_ghost(1, 1) ticks(1)
            for i = 1, calls * 2 do clock = clock + 1 / calls ticks(1) end
            local z = raz.z __psycoop_set_ghost(0) GetGameTimeSecs = nil
            return z - 6
        end
        __psycoop_lava_y, view = nil, {0, -0.25, 1}
        local slow, fast = flown(30), flown(400)
        assert(slow > 1100 and slow < 1400 and fast > 1100 and fast < 1400, slow .. " " .. fast)
        -- Other players
        local pup = {} __psycoop_puppets = {[3] = pup}
        __psycoop_puppet_last_x, __psycoop_puppet_last_y, __psycoop_puppet_last_z = {[3] = 1}, {[3] = 1}, {[3] = 1}
        __psycoop_set_puppet_ghost(3, 0) assert(not pup.sz)
        __psycoop_set_puppet_ghost(3, 1) assert(pup.sz < 0.2 and pup.visible == nil)
        __psycoop_set_puppet_ghost(3, 2) assert(pup.visible == 0)
        __psycoop_set_puppet_ghost(3, 0) assert(pup.sz == 1 and pup.visible == 1 and pup.tint == 0)
    )";
    lua_State* L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, "math", luaopen_math, 1);
    lua_settop(L, 0);
    const bool ok = luaL_dostring(L, script.c_str()) == LUA_OK;
    if (!ok) std::cerr << lua_tostring(L, -1) << "\n";
    PSY_CHECK(ok);
    lua_close(L);
}

} // namespace

// The state goes in the pill, so the row's own text doesn't repeat it
static void test_menu_rows() {
    const auto row = [](const char* label) {
        const QuickMenuRow r = quick_menu_row(label);
        return r.text + "|" + r.tag;
    };
    PSY_CHECK(row("Psychic Compass Radar: ON") == "Psychic Compass Radar|ON");
    PSY_CHECK(row("Player Collision: OFF (Pass-Through)") == "Player Collision (Pass-Through)|OFF");
    PSY_CHECK(row("Lili Zanotto  (ACTIVE)") == "Lili Zanotto|ACTIVE");
    PSY_CHECK(row("Co-op Areas: Free-Roam ON (Restore Gates)") == "Co-op Areas: Free-Roam (Restore Gates)|ON");
    PSY_CHECK(row("Play: ONLINE") == "Play: ONLINE|");
    PSY_CHECK(row("Server Gravity: 100%") == "Server Gravity: 100%|");
    PSY_CHECK(quick_menu_row("Friendly Fire (PvP): ON").tone == QuickMenuRow::Tone::OnRisky);
}

// The radar keeps out of the way of menus at the left edge, and of the game's own display
static void test_radar_place() {
    ModeHudPanel panel;
    QuickMenuOverlayState menu;
    panel.visible = panel.show_radar = true;
    PSY_CHECK(!radar_shown(panel, menu)); // nobody on it
    panel.radar_blips.push_back(RadarBlip{});
    PSY_CHECK(radar_shown(panel, menu));
    menu.open = true;
    PSY_CHECK(radar_shown(panel, menu));
    menu.dock_left = true;
    PSY_CHECK(!radar_shown(panel, menu));
    PSY_CHECK(radar_top(600, 150) + 150 < 600);
    PSY_CHECK(ability_icons_width(1280) == 256);

    PSY_CHECK(card_reaches_radar(100, 250, 146, 200)); // a wide, tall card on a small screen
    PSY_CHECK(!card_reaches_radar(300, 250, 146, 200)); // beside it
    PSY_CHECK(!card_reaches_radar(100, 150, 146, 200)); // above it

    // At every screen and UI Scale, it ends above the portrait beside the game's dialogue (y = 320 of 480),
    // and there's still room above it for the status line (50) and a message
    const int screens[][2] = {{640, 480}, {800, 600}, {1024, 768}, {1280, 720}, {1280, 800}, {1920, 1080}, {2560, 1080}, {3440, 1440}, {3840, 2160}, {400, 300}};
    for (const auto& s : screens) {
        for (const int percent : kUiScaleChoices) {
            const float scale = ui_scale_factor(s[0], s[1], percent);
            const float w = static_cast<float>(s[0]) / scale, h = static_cast<float>(s[1]) / scale;
            const float card = std::max(124.0f, std::min(212.0f, h * 0.165f)) + 26.0f; // the tallest of the two overlays
            const float top = radar_top(speech_box_top(h), card);
            PSY_CHECK((top + card) * scale <= static_cast<float>(s[1]) * 320.0f / 480.0f);
            PSY_CHECK(top >= 50.0f + kMessageRoom);
            // The chat box ends left of the ammo count (x = 457 of 640)
            PSY_CHECK((w - ability_ammo_width(w)) * scale <= static_cast<float>(s[0]) * 458.0f / 640.0f);
        }
    }
}

// Keys that don't fit are left out whole, and so is a divider with nothing after it
static void test_hotkey_fit() {
    auto up_to = [](std::size_t n) { return [n](const std::string& s) { return s.size() <= n; }; };
    const std::string keys = "[RMB] LEVITATE  [E] BLAST  |  [F2] MENU  [F3] CHAT";
    PSY_CHECK(fit_hotkeys(keys, up_to(200)) == keys);
    PSY_CHECK(fit_hotkeys(keys, up_to(keys.size() - 1)) == "[RMB] LEVITATE  [E] BLAST  |  [F2] MENU");
    PSY_CHECK(fit_hotkeys(keys, up_to(35)) == "[RMB] LEVITATE  [E] BLAST");
    PSY_CHECK(fit_hotkeys(keys, up_to(3)) == "[RMB] LEVITATE");
    PSY_CHECK(fit_hotkeys("", up_to(3)).empty());
}

// A D-pad held while a panel closes stays hidden until it's let go
static void test_hat_filter() {
    PadButtonFilter hat;
    PSY_CHECK(hat.apply_hat(false, 1) == 1 && hat.apply_hat(true, 1) == 1); // held from before keeps working
    PSY_CHECK(hat.apply_hat(true, 4) == 0 && hat.apply_hat(false, 4) == 0);
    PSY_CHECK(hat.apply_hat(false, 0) == 0 && hat.apply_hat(false, 4) == 4);
}

// The hints name what the player used last
static void test_hint_device() {
    HintDevice hints;
    const std::string line = "UP/DOWN SELECT | LEFT/RIGHT PAGE | ENTER PICK | ESC BACK";
    const auto after = [&](const OverlayKeySnapshot& keys) {
        hints.update(keys);
        return hints.text(line);
    };
    OverlayKeySnapshot pad;
    pad.pad = kPadA;
    PSY_CHECK(after({}) == line);
    PSY_CHECK(after(pad) == "D-PAD SELECT | D-PAD L/R PAGE | A PICK | B BACK");
    PSY_CHECK(after({}) != line); // letting go isn't using something else
    OverlayKeySnapshot wheel;
    wheel.mouse.scroll = 1;
    PSY_CHECK(after(wheel) == line);
    after(pad);
    OverlayKeySnapshot right_click;
    right_click.mouse.cancelled = true;
    PSY_CHECK(after(right_click) == line);
}

// macOS: SDL 2 inside the game. The bytes are how SDL's own Mac builds jump through its table.
struct FakeSdl2 {
    std::array<void*, 6> table{};
    std::uint8_t code[6][16] = {};
    std::vector<std::array<std::uint8_t, 56>> events;
    std::array<bool, 32> buttons{};
    std::int16_t axis = 0;
    std::uint8_t hat = 0;
    bool panel = false;

    void write_jump(std::size_t i, bool load) {
        static constexpr std::uint8_t kJump[] = {0x55, 0x48, 0x89, 0xE5, 0x5D, 0xFF, 0x25, 0, 0, 0, 0};
        static constexpr std::uint8_t kLoad[] = {0x55, 0x48, 0x89, 0xE5, 0x48, 0x8B, 0x05, 0, 0, 0, 0, 0x5D, 0xFF, 0xE0};
        if (load) std::memcpy(code[i], kLoad, sizeof(kLoad));
        else std::memcpy(code[i], kJump, sizeof(kJump));
        const auto offset = static_cast<std::int32_t>(reinterpret_cast<std::intptr_t>(&table[i]) -
                                                      reinterpret_cast<std::intptr_t>(code[i] + 11));
        std::memcpy(code[i] + 7, &offset, sizeof(offset));
    }
};
FakeSdl2 g_sdl;

int fake_poll(void* event) {
    if (g_sdl.events.empty()) return 0;
    std::memcpy(event, g_sdl.events.front().data(), 56);
    g_sdl.events.erase(g_sdl.events.begin());
    return 1;
}
std::uint8_t fake_button(void*, int button) { return g_sdl.buttons[static_cast<std::size_t>(button)] ? 1 : 0; }
std::int16_t fake_axis(void*, int) { return g_sdl.axis; }
std::uint8_t fake_hat(void*, int) { return g_sdl.hat; }

void test_sdl2_pads() {
    static const char* const kNames[] = {"SDL_PollEvent", "SDL_GameControllerGetButton", "SDL_GameControllerGetAxis",
                                         "SDL_JoystickGetButton", "SDL_JoystickGetAxis", "SDL_JoystickGetHat"};
    void* const fakes[] = {reinterpret_cast<void*>(&fake_poll), reinterpret_cast<void*>(&fake_button),
                           reinterpret_cast<void*>(&fake_axis), reinterpret_cast<void*>(&fake_button),
                           reinterpret_cast<void*>(&fake_axis), reinterpret_cast<void*>(&fake_hat)};
    for (std::size_t i = 0; i < 6; ++i) {
        g_sdl.write_jump(i, i != 0);
        g_sdl.table[i] = fakes[i];
        PSY_CHECK(sdl2_table_entry(g_sdl.code[i]) == &g_sdl.table[i]);
    }
    const auto find = [](const char* name) -> void* {
        for (std::size_t i = 0; i < 6; ++i) {
            if (std::string(name) == kNames[i]) return g_sdl.code[i];
        }
        return nullptr;
    };
    const auto hiding = [] { return g_sdl.panel; };
    const auto any = [](void**) { return true; };

    // Code of any other shape, and entries that don't check out, are left alone
    const std::uint8_t other[16] = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56};
    PSY_CHECK(!sdl2_table_entry(other) && !sdl2_table_entry(nullptr));
    auto& hider = Sdl2PadHider::get();
    PSY_CHECK(hider.install([&](const char*) { return static_cast<const void*>(other); }, any, hiding) == 0);
    PSY_CHECK(hider.install(find, [](void**) { return false; }, hiding) == 0);
    PSY_CHECK(g_sdl.table[0] == fakes[0] && !hider.real().poll_event);

    PSY_CHECK(hider.install(find, any, hiding) == 6 && hider.real().controller_button == &fake_button);
    const auto poll = reinterpret_cast<int (*)(void*)>(g_sdl.table[0]);
    const auto controller_button = reinterpret_cast<std::uint8_t (*)(void*, int)>(g_sdl.table[1]);
    const auto controller_axis = reinterpret_cast<std::int16_t (*)(void*, int)>(g_sdl.table[2]);
    const auto joystick_button = reinterpret_cast<std::uint8_t (*)(void*, int)>(g_sdl.table[3]);
    const auto joystick_axis = reinterpret_cast<std::int16_t (*)(void*, int)>(g_sdl.table[4]);
    const auto joystick_hat = reinterpret_cast<std::uint8_t (*)(void*, int)>(g_sdl.table[5]);
    int controller = 0, joystick = 0;

    // Without a panel the game gets everything
    g_sdl.buttons[0] = true;
    g_sdl.axis = 30000;
    g_sdl.hat = 1;
    PSY_CHECK(controller_button(&controller, 0) == 1 && controller_axis(&controller, 0) == 30000);
    PSY_CHECK(joystick_button(&joystick, 0) == 1 && joystick_axis(&joystick, 0) == 30000 && joystick_hat(&joystick, 0) == 1);

    // With one, a button from before keeps working, and a new one stays hidden until it's let go
    g_sdl.panel = true;
    g_sdl.buttons[1] = true;
    g_sdl.hat = 4;
    PSY_CHECK(controller_button(&controller, 0) == 1 && controller_button(&controller, 1) == 0);
    PSY_CHECK(joystick_button(&joystick, 1) == 0 && joystick_hat(&joystick, 0) == 0);
    PSY_CHECK(controller_axis(&controller, 0) == 0);
    PSY_CHECK(hider.real().controller_button(&controller, 1) == 1); // the panel still sees it
    g_sdl.panel = false;
    PSY_CHECK(controller_button(&controller, 1) == 0 && joystick_button(&joystick, 1) == 0);
    g_sdl.buttons[1] = false;
    PSY_CHECK(controller_button(&controller, 1) == 0);
    g_sdl.buttons[1] = true;
    PSY_CHECK(controller_button(&controller, 1) == 1);

    // Both sticks open the quick menu, so the second one is hidden before the menu is there
    g_sdl.buttons[7] = true;
    PSY_CHECK(controller_button(&controller, 7) == 1);
    g_sdl.buttons[8] = true;
    PSY_CHECK(controller_button(&controller, 8) == 0 && controller_button(&controller, 7) == 1);

    // Events: type, then the button at 12, or the axis at 12 and its value at 16
    const auto add = [](std::uint32_t type, std::uint8_t which, std::uint8_t state, std::int16_t value = 0) {
        std::array<std::uint8_t, 56> e{};
        std::memcpy(e.data(), &type, sizeof(type));
        e[12] = which;
        e[13] = state;
        std::memcpy(e.data() + 16, &value, sizeof(value));
        g_sdl.events.push_back(e);
    };
    const auto next_type = [&] {
        std::uint32_t event[14] = {};
        return poll(event) ? event[0] : 0u;
    };
    g_sdl.panel = true;
    add(0x651, 0, 1);         // A pressed
    add(0x603, 0, 1);         // the same press as a joystick button
    add(0x602, 0, 4);         // D-pad down
    add(0x650, 0, 0, 30000);  // stick pushed
    add(0x650, 2, 0, -32768); // right stick all the way left, not a resting trigger
    add(0x600, 0, 0, 30000);
    add(0x650, 0, 0, 0);      // stick let go
    add(0x600, 4, 0, -32768); // a trigger at rest
    add(0x602, 0, 0);
    add(0x652, 0, 0);         // A let go
    add(0x300, 0, 1);         // a key, which isn't ours to hide
    for (const std::uint32_t type : {0x650u, 0x600u, 0x602u, 0x652u, 0x300u, 0u}) PSY_CHECK(next_type() == type);
    g_sdl.panel = false;
    add(0x651, 0, 1);
    PSY_CHECK(next_type() == 0x651u);
    // The second stick's press is hidden the moment it comes, and works again after either is let go
    const auto next_button = [&] {
        std::uint8_t event[56] = {};
        return poll(event) ? static_cast<int>(event[12]) : -1;
    };
    add(0x651, 7, 1);
    add(0x651, 8, 1);
    add(0x651, 1, 1);
    for (const int button : {7, 1, -1}) PSY_CHECK(next_button() == button);
    add(0x652, 7, 0);
    add(0x652, 8, 0);
    add(0x651, 8, 1);
    for (const int button : {7, 8, 8, -1}) PSY_CHECK(next_button() == button);
    add(0x651, 7, 1);
    g_sdl.events.back()[8] = 1; // on another controller
    PSY_CHECK(next_button() == 7);
}

// First person: the mouse and stick turn the view, and the game gets neither
void test_first_person() {
    const FirstPersonOptions normal;
    const auto close = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
    FirstPersonView view;
    view.face(90.0f);
    PSY_CHECK(close(view.body_yaw(), 90.0f) && view.pitch() == 0.0f && close(view.forward().x, 1.0f));   // facing +x
    view.mouse(1000.0f, 0.0f, normal);
    PSY_CHECK(close(view.body_yaw(), 24.0f));   // to the right, as far as it moved
    FirstPersonView pieces;
    pieces.face(90.0f);
    for (int i = 0; i < 100; ++i) pieces.mouse(10.0f, 0.0f, normal);   // the same however it's cut up
    PSY_CHECK(close(pieces.yaw(), view.yaw()));
    view.mouse(0.0f, -100.0f, normal);
    PSY_CHECK(view.pitch() > 6.0f && view.forward().y > 0.1f);   // up is up
    view.mouse(0.0f, -100000.0f, normal);
    PSY_CHECK(view.pitch() == FirstPersonView::kMaxPitch);
    FirstPersonOptions other;
    other.invert = true;
    other.mouse_speed = 200;
    view.face(0.0f);
    view.mouse(0.0f, -100.0f, other);
    PSY_CHECK(close(view.pitch(), -13.2f));

    // A second of the stick turns as far at 30 pictures a second as at 144, and a resting one doesn't move it
    float turned[2] = {};
    const int rates[2] = {30, 144};
    for (int r = 0; r < 2; ++r) {
        view.face(0.0f);
        for (int i = 0; i < rates[r]; ++i) view.stick(0.5f, 0.0f, 1.0f / static_cast<float>(rates[r]), normal);
        turned[r] = view.yaw();
        view.stick(0.12f, 0.1f, 1.0f, normal);
        PSY_CHECK(view.yaw() == turned[r]);
    }
    PSY_CHECK(std::fabs(turned[0] - turned[1]) < 0.1f);

    // The game's angles for a set of directions, put back together the way the game does: pitch, yaw, then roll
    const auto spun = [](const Vec3& deg, Vec3 v) {
        const float p = deg.x * 0.0174532925f, y = deg.y * 0.0174532925f, r = deg.z * 0.0174532925f;
        v = {v.x, v.y * std::cos(p) - v.z * std::sin(p), v.y * std::sin(p) + v.z * std::cos(p)};
        v = {v.x * std::cos(y) + v.z * std::sin(y), v.y, v.z * std::cos(y) - v.x * std::sin(y)};
        return Vec3{v.x * std::cos(r) - v.y * std::sin(r), v.x * std::sin(r) + v.y * std::cos(r), v.z};
    };
    const auto same = [](const Vec3& a, const Vec3& b) {
        return std::fabs(a.x - b.x) + std::fabs(a.y - b.y) + std::fabs(a.z - b.z) < 0.01f;
    };
    // On walls and ceilings the view stands on them, and turning and looking up work the same there
    for (const Vec3 up : {Vec3{0, 0, 1}, Vec3{0, 0, -1}, Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, -1, 0}, Vec3{0.6f, 0.0f, 0.8f}, Vec3{0, 1, 0}}) {
        for (const float facing : {0.0f, 40.0f, 90.0f, 200.0f, 270.0f}) {
            FirstPersonView v;
            v.face(facing);
            v.set_up(up, 10.0f);
            PSY_CHECK(same(v.up(), up));
            PSY_CHECK(same(spun(v.camera_angles(), {0, 0, -1}), v.forward()) && same(spun(v.camera_angles(), {1, 0, 0}), v.right()));
            const Vec3 before = v.ahead(), side = v.right();
            v.mouse(90.0f / 0.066f, -30.0f / 0.066f, normal);
            PSY_CHECK(same(v.ahead(), side) && same(v.right(), Vec3{-before.x, -before.y, -before.z}));
            const Vec3 f = v.forward();
            PSY_CHECK(std::fabs(f.x * up.x + f.y * up.y + f.z * up.z - 0.5f) < 0.01f);
            PSY_CHECK(same(spun(v.camera_angles(), {0, 0, -1}), f) && same(spun(v.camera_angles(), {0, 1, 0}), v.above()));
        }
    }
    // It rolls over in a moment, not at once, and coming back leaves nothing crooked
    view.face(30.0f);
    const Vec3 was = view.ahead();
    view.set_up({0, 0, 1}, 0.1f);
    PSY_CHECK(view.up().y > 0.5f && view.up().z > 0.5f);
    view.set_up({0, 0, 1}, 1.0f);
    view.set_up({0, 0, 0}, 1.0f);   // nothing to go by, so it stays
    PSY_CHECK(same(view.up(), {0, 0, 1}));
    view.set_up({0, 1, 0}, 1.0f);
    PSY_CHECK(same(view.ahead(), was) && view.camera_angles().z == 0.0f && close(view.body_yaw(), 30.0f));
    view.face_along({1.0f, 0.3f, 0.0f});
    PSY_CHECK(close(view.body_yaw(), 90.0f));

    OverlayMouse mouse;
    std::uint8_t motion[12] = {4};
    const std::int16_t rel[2] = {9, -4};
    std::memcpy(motion + 8, rel, sizeof(rel));
    const std::uint8_t down[8] = {5, 0, 1}, up[8] = {6, 0, 1}, right[8] = {5, 0, 3}, key[12] = {2, 0, 1, 0, 0, 0, 0, 0, 101};
    mouse.set_looking(true);
    PSY_CHECK(filter_sdl12_event(mouse, motion) && filter_sdl12_event(mouse, down));
    LookInput in = mouse.take_look();
    PSY_CHECK(in.dx == 9.0f && in.dy == -4.0f && in.held && mouse.take_look().dx == 0.0f);
    PSY_CHECK(!filter_sdl12_event(mouse, up) && !mouse.take_look().held);
    PSY_CHECK(!filter_sdl12_event(mouse, right) && !filter_sdl12_event(mouse, key));   // powers and keys still work
    mouse.set_capturing(true);   // a menu takes the mouse, and the view stays put
    PSY_CHECK(!mouse.looking() && filter_sdl12_event(mouse, motion) && mouse.take_look().dx == 0.0f);
    mouse.set_capturing(false);
    mouse.set_looking(false);
    PSY_CHECK(!filter_sdl12_event(mouse, motion) && !filter_sdl12_event(mouse, down));
}

void test_recomp_option_hotkeys() {
    // Every F2..F12 hotkey must have a macOS Option alias (2..9, 0, -, Delete) and work with Left or Right Option.
    for (int f_num = 2; f_num <= 12; ++f_num) {
        const std::uint8_t alias = RecompKeys::option_alias_scan(f_num);
        PSY_CHECK(alias != 0);
        for (const std::uint8_t opt_scan : {std::uint8_t{0x38}, std::uint8_t{0xB8}}) {
            RecompKeys k{};
            k.down[opt_scan] = 0x80;
            k.down[alias] = 0x80;
            PSY_CHECK(k.f(f_num, true));
            PSY_CHECK(!k.f(f_num, false)); // Linux Alt+number must not trigger F-keys
            for (int other = 2; other <= 12; ++other) {
                if (other != f_num) PSY_CHECK(!k.f(other, true));
            }
        }
        // Without Option, the alias key alone must not trigger the F-key.
        RecompKeys alone{};
        alone.down[alias] = 0x80;
        PSY_CHECK(!alone.f(f_num, true));
    }

    // Menu (Option+2) and Chat (Option+3) set f2/f3 on macOS while suppressing digits, minus, and backspace.
    {
        RecompKeys k{};
        k.down[0x38] = 0x80; // Left Option
        k.down[0x03] = 0x80; // '2'
        k.down[0x04] = 0x80; // '3'
        k.down[0x0C] = 0x80; // '-'
        k.down[0x0E] = 0x80; // Delete / Backspace
        const OverlayKeySnapshot mac = read_recomp_input(k, true);
        PSY_CHECK(mac.f2 && mac.f3 && mac.alt);
        PSY_CHECK(!mac.digits[2] && !mac.digits[3] && !mac.minus && !mac.backspace);

        const OverlayKeySnapshot lin = read_recomp_input(k, false);
        PSY_CHECK(!lin.f2 && !lin.f3 && lin.alt);
        PSY_CHECK(lin.digits[2] && lin.digits[3] && lin.minus && lin.backspace);
    }

    // Game keyboard filter hides Option+2..0 / - / Delete from the game on macOS, even if Option is lifted first.
    {
        std::array<bool, 256> suppressed{};
        std::uint8_t down[256] = {};
        down[0x38] = 0x80; // Option
        down[0x05] = 0x80; // '4' (Rally)
        filter_recomp_option_keys(down, suppressed, true);
        PSY_CHECK(down[0x05] == 0);

        // Lifting Option before '4' keeps '4' suppressed until released.
        down[0x38] = 0;
        down[0x05] = 0x80;
        filter_recomp_option_keys(down, suppressed, true);
        PSY_CHECK(down[0x05] == 0);

        // Once '4' is released and pressed again without Option, the game receives it normally.
        down[0x05] = 0;
        filter_recomp_option_keys(down, suppressed, true);
        down[0x05] = 0x80;
        filter_recomp_option_keys(down, suppressed, true);
        PSY_CHECK(down[0x05] == 0x80);

        // On Linux, Alt+4 is not filtered.
        std::array<bool, 256> lin_suppressed{};
        std::uint8_t lin_down[256] = {};
        lin_down[0x38] = 0x80;
        lin_down[0x05] = 0x80;
        filter_recomp_option_keys(lin_down, lin_suppressed, false);
        PSY_CHECK(lin_down[0x05] == 0x80);
    }

    // Leave prompt mentions OPT+DELETE on macOS and F12 on Linux.
    PSY_CHECK(std::string(recomp_leave_confirm_alert(true)).find("OPT+DELETE") != std::string::npos);
    PSY_CHECK(std::string(recomp_leave_confirm_alert(false)).find("F12") != std::string::npos);
    PSY_CHECK(std::string(recomp_leave_confirm_alert(false)).find("OPT+DELETE") == std::string::npos);
}

void test_frame_poll_and_puppet_cache() {
    // 1. LuaAdapter caches __psycoop_poll_local() so repeated get_current_level_code() calls in one frame poll only once.
    struct TestLuaAdapter : LuaAdapter {
        int poll_calls = 0;
        std::string level = "CAMA";
        bool initialize() override { return true; }
        void shutdown() override {}
        bool find_lua() const override { return true; }
        int run(const char* code) const override {
            if (std::string(code) == "__psycoop_poll_local()") ++const_cast<TestLuaAdapter*>(this)->poll_calls;
            return 0;
        }
        float number(const char* name) const override {
            return std::string(name) == "__psycoop_helpers_loaded" ? 1.0f : 0.0f;
        }
        std::string text(const char* name) const override {
            return std::string(name) == "__psycoop_level" ? level : std::string{};
        }
        void log(const std::string&) const override {}
        void show(const std::string&) const override {}
    };
    TestLuaAdapter adapter;
    adapter.begin_frame();
    PSY_CHECK(adapter.get_current_level_code() == "CAMA");
    PSY_CHECK(adapter.get_current_level_code() == "CAMA");
    PSY_CHECK(adapter.get_current_level_code() == "CAMA");
    PSY_CHECK(adapter.poll_calls == 1);
    adapter.level = "MMI1";
    PSY_CHECK(adapter.get_current_level_code() == "CAMA"); // still cached within the same frame
    adapter.begin_frame();
    PSY_CHECK(adapter.get_current_level_code() == "MMI1");
    PSY_CHECK(adapter.poll_calls == 2);

    // 2. __psycoop_update_puppet caches animation classification and nameplate strings on steady frames.
    lua_State* L = luaL_newstate();
    PSY_CHECK(L != nullptr);
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, "string", luaopen_string, 1);
    luaL_requiref(L, "math", luaopen_math, 1);
    lua_settop(L, 0);
    // Lua 4 compatibility shims for the helper chunks
    const char* compat = R"lua(
        strlower = string.lower
        strfind = string.find
        strsub = string.sub
        strlen = string.len
        strupper = string.upper
        floor = math.floor
        sqrt = math.sqrt
        abs = math.abs
        sin = math.sin
        cos = math.cos
        Global = { player = {} }
        GetCurrentLevelName = function() return "CAMA" end
        SetPosition = function() end
        SetOrientation = function() end
        SetVelocity = function() end
        LoadAnim = function() return 1 end
        __draw_calls = {}
        function __psycoop_countdown(t) return t > 1 and t - 1 or 0 end
        DisplayText = function() end
        DrawText = function(x, y, z, s) __draw_calls[#__draw_calls + 1] = s end
    )lua";
    PSY_CHECK(luaL_dostring(L, compat) == 0);
    for (const char* chunk : {kSharedLuaHelperChunk1, kSharedLuaHelperChunk1a, kSharedLuaHelperChunk3}) {
        const bool ok = luaL_dostring(L, chunk) == LUA_OK;
        if (!ok) std::cerr << lua_tostring(L, -1) << "\n";
        PSY_CHECK(ok);
    }
    const char* setup = R"lua(
        __psycoop_level = "CAMA"
        __psycoop_px, __psycoop_py, __psycoop_pz = 0, 0, 0
        __psycoop_pos_valid = 1
        __psycoop_puppets = { [1] = {} }
        __psycoop_puppet_raz_rig = { [1] = 1 }
        __psycoop_puppet_names = { [1] = "Raz" }
        __psycoop_puppet_anims = {}
        __psycoop_puppet_seeker = {}
        __psycoop_puppet_low_hp = {}
        __psycoop_puppet_ghost = {}
        __psycoop_puppet_callout_ticks = {}
        __psycoop_puppet_visual_scale = {}
        __psycoop_puppet_sfx_cd = {}
        __psycoop_puppet_was_jumping = {}
        __psycoop_puppet_djump_seq = {}
        __psycoop_puppet_last_act_seq = {}
        __psycoop_puppet_emote_ticks = {}
        __psycoop_puppet_last_x = {}
        __psycoop_puppet_last_y = {}
        __psycoop_puppet_last_z = {}
        local real_role_prefix = __psycoop_role_prefix
        __psycoop_role_prefix = function(role)
            if role == 2 then return "[BOMB] " end
            if role == 1 then return "[!] " end
            return ""
        end
        __psycoop_sync_actor_fx = function() end
        __psycoop_load_raz_anim_smart = function() end
        __psycoop_anim_seq_tag = function() return "" end
        __psycoop_play_sfx = function() end
        __psycoop_play_random_sfx = function() end
        __psycoop_play_action_sfx = function() end
        __psycoop_check_friendly_fire = nil
        __psycoop_aside = nil
        __psycoop_ground_lift = function() return 0 end
        __psycoop_draw_text = function(x, y, z, s) __draw_calls[#__draw_calls + 1] = s end

        local orig_is_jump = __psycoop_is_jump_anim
        __jump_checks = 0
        __psycoop_is_jump_anim = function(a)
            __jump_checks = __jump_checks + 1
            return orig_is_jump(a)
        end

        __psycoop_update_puppet(1, 1000, 0, 0, 0, 0, 0, "anims/dartnew/run.jan", 0)
        __psycoop_update_puppet(1, 1010, 0, 0, 0, 0, 0, "anims/dartnew/run.jan", 0)
        __psycoop_update_puppet(1, 1020, 0, 0, 0, 0, 0, "anims/dartnew/run.jan", 0)
        __checks_after_steady = __jump_checks
        __label_steady = __draw_calls[#__draw_calls]

        -- Changing anim re-runs classification once; changing flags updates cached nameplate.
        __psycoop_puppet_seeker[1] = 1
        __psycoop_update_puppet(1, 2000, 0, 0, 0, 0, 0, "anims/dartnew/doublejump.jan", 0)
        __checks_after_change = __jump_checks
        __label_changed = __draw_calls[#__draw_calls]
        __psycoop_fx_now = function() return 0.25 end
        __aura_calls = {}
        SetEntityAuraColor = function(p, r, g, b, a) __aura_calls[#__aura_calls + 1] = {r, g, b, a} end
        __psycoop_puppet_seeker[1] = 0
        __psycoop_set_frozen({[1] = 1})
        __psycoop_update_puppet(1, 2000, 0, 0, 0, 0, 0, "anims/dartnew/doublejump.jan", 0)
        __label_frozen = __draw_calls[#__draw_calls]
        __psycoop_remote_emote_fx(1, "", 10)
        local frozen_calls = #__aura_calls
        assert(frozen_calls >= 1) -- emotes must preserve the frozen aura
        __psycoop_update_puppet(1, 2000, 0, 0, 0, 0, "anims/dartnew/doublejump.jan", 0)
        assert(#__aura_calls == frozen_calls and __aura_calls[frozen_calls][2] == 0.75 and __aura_calls[frozen_calls][4] == 1)
        __psycoop_set_frozen({}) -- thaw or round end
        assert(#__aura_calls == frozen_calls + 1 and __aura_calls[frozen_calls + 1][4] == 0)
        __psycoop_update_puppet(1, 2000, 0, 0, 0, 0, 0, "anims/dartnew/doublejump.jan", 0)
        __label_thawed = __draw_calls[#__draw_calls]
        __psycoop_set_frozen({[1] = 1})
        __psycoop_apply_frozen_aura(1, __psycoop_puppets[1])
        local before_replace = #__aura_calls
        __psycoop_puppets[1] = {}
        __psycoop_apply_frozen_aura(1, __psycoop_puppets[1])
        assert(#__aura_calls == before_replace + 1)
        IsDead = function() return 1 end
        local n = #__aura_calls
        __psycoop_set_frozen({}) -- disconnect after the puppet was destroyed
        __psycoop_apply_frozen_aura(1, __psycoop_puppets[1])
        assert(#__aura_calls == n)
        IsDead = nil
        assert(real_role_prefix(4) == "[CROWN] " and real_role_prefix(5) == "[BRAIN] ")
        local before_roles = #__aura_calls
        __psycoop_set_puppet_seeker(1, 4)
        assert(#__aura_calls == before_roles + 1 and __aura_calls[#__aura_calls][1] == 1.0)
        __psycoop_set_puppet_seeker(1, 5)
        assert(#__aura_calls == before_roles + 2 and __aura_calls[#__aura_calls][3] == 1.0)
        __psycoop_set_puppet_seeker(1, 0)
        assert(#__aura_calls == before_roles + 3 and __aura_calls[#__aura_calls][4] == 0)

        local killed = 0
        __psycoop_spawn_fx_prop = function() return {} end
        __psycoop_safe_kill = function() killed = killed + 1 end
        __psycoop_set_ent_visible = function(e, v) e.visible = v end
        SetPosition = function(e, x, y, z) e.x, e.y, e.z = x, y, z end
        GetPosition = function() return 10, 20, 30 end
        __psycoop_set_frozen({[-1] = 1})
        __psycoop_tick_local_frozen_marker()
        local marker = __psycoop_role_markers[-1].ent
        assert(marker.visible == 1 and marker.x == 10 and marker.y == 255 and marker.z == 30)
        __psycoop_photo_mode = 1
        __psycoop_tick_local_frozen_marker()
        assert(marker.visible == 0)
        __psycoop_photo_mode = 0
        __psycoop_tick_local_frozen_marker()
        assert(marker.visible == 1)
        __psycoop_set_frozen({})
        assert(not __psycoop_role_markers[-1] and killed == 1)
        __psycoop_tick_local_frozen_marker()
        assert(killed == 1)
        __psycoop_set_local_bomb(1)
        __psycoop_tick_local_bomb_marker()
        local bomb = __psycoop_role_markers[-2].ent
        assert(bomb.visible == 1 and bomb.x == 10 and bomb.y == 255)
        local time = 0
        __psycoop_fx_now = function() return time end
        local alpha
        SetEntityAuraColor = function(e, r, g, b, a) if e == bomb then alpha = a end end
        __psycoop_tick_local_bomb_marker()
        local low = alpha
        time = 0.25
        __psycoop_tick_local_bomb_marker()
        assert(low and alpha > low)
        __psycoop_photo_mode = 1
        __psycoop_tick_local_bomb_marker()
        assert(bomb.visible == 0)
        __psycoop_photo_mode = 0
        __psycoop_tick_local_bomb_marker()
        assert(bomb.visible == 1)
        __psycoop_set_local_bomb(0)
        assert(not __psycoop_role_markers[-2] and killed == 2)
        local colors = {}
        SetEntityAuraColor = function(e, r, g, b, a) colors[e] = {r, g, b, a} end
        __psycoop_set_local_carrier(4)
        __psycoop_tick_local_carrier_marker()
        local carrier = __psycoop_role_markers[-4].ent
        assert(carrier.visible == 1 and carrier.y == 255 and colors[carrier][2] == 0.82)
        __psycoop_set_local_carrier(5)
        __psycoop_tick_local_carrier_marker()
        assert(__psycoop_role_markers[-4].ent == carrier and colors[carrier][3] == 1)
        __psycoop_photo_mode = 1
        __psycoop_tick_local_carrier_marker()
        assert(carrier.visible == 0)
        __psycoop_photo_mode = 0
        IsDead = function() return 1 end
        __psycoop_tick_local_carrier_marker()
        assert(not __psycoop_role_markers[-4])
        IsDead = nil
        __psycoop_tick_local_carrier_marker()
        __psycoop_set_local_carrier(0)
        assert(not __psycoop_role_markers[-4])
        __psycoop_puppet_seeker[1] = 4
        __psycoop_tick_role_marker(1, 10, 20, 30)
        local remote = __psycoop_role_markers[1].ent
        assert(remote.visible == 1 and colors[remote][2] == 0.82)
        __psycoop_puppet_seeker[1] = 5
        __psycoop_tick_role_marker(1, 10, 20, 30)
        assert(colors[remote][3] == 1)
        __psycoop_puppet_seeker[1] = 0
        __psycoop_tick_role_marker(1, 10, 20, 30)
        assert(remote.visible == 0)
    )lua";
    const bool setup_ok = luaL_dostring(L, setup) == LUA_OK;
    if (!setup_ok) std::cerr << lua_tostring(L, -1) << "\n";
    PSY_CHECK(setup_ok);
    lua_getglobal(L, "__checks_after_steady");
    PSY_CHECK(lua_tointeger(L, -1) == 1);
    lua_getglobal(L, "__checks_after_change");
    PSY_CHECK(lua_tointeger(L, -1) == 2);
    lua_getglobal(L, "__label_steady");
    PSY_CHECK(std::string(lua_tostring(L, -1)) == "Raz (10m)");
    lua_getglobal(L, "__label_changed");
    PSY_CHECK(std::string(lua_tostring(L, -1)) == "[!] Raz (20m)");
    lua_getglobal(L, "__label_frozen");
    PSY_CHECK(std::string(lua_tostring(L, -1)).find("[FROZEN]") != std::string::npos);
    lua_getglobal(L, "__label_thawed");
    PSY_CHECK(std::string(lua_tostring(L, -1)).find("[FROZEN]") == std::string::npos);
    lua_close(L);
}

// A level can restore the old slots after the recommended kit was first applied.
void test_loadout_restoration() {
    const char* start = std::strstr(kSharedLuaHelperChunk4a, "    function __psycoop_tick_power_loadout()");
    PSY_CHECK(start != nullptr);
    const char* end = std::strstr(start, "    -- Battle Royale Slow Sky-Drop");
    PSY_CHECK(end != nullptr);
    lua_State* L = luaL_newstate();
    PSY_CHECK(L != nullptr);
    luaL_requiref(L, "_G", luaopen_base, 1);
    lua_settop(L, 0);
    const char* setup = R"lua(
        Global = {player = {}}
        __psycoop_level = "CAMA"
        __psycoop_level_age = 0
        kQUICKPICK_TRIGR, kQUICKPICK_WHITE, kQUICKPICK_BLACK = 2, 1, 0
        buttons = {[0] = 7, [1] = 6, [2] = 7}
        function GetMappedPower(slot) return buttons[slot] end
        function MapPowerToButton(power, slot) buttons[slot] = power end
        function IsPowerEnabled(power) return 1 end
        clock = 0
        function GetGameTimeSecs() return clock end
    )lua";
    PSY_CHECK(luaL_dostring(L, setup) == LUA_OK);
    PSY_CHECK(luaL_dostring(L, std::string(start, end).c_str()) == LUA_OK);
    const char* check = R"lua(
        __psycoop_set_power_loadout(0, 6, 2, 1)
        assert(buttons[2] == 7)
        __psycoop_level_age = 18
        __psycoop_tick_power_loadout()
        assert(buttons[2] == 0 and buttons[1] == 6 and buttons[0] == 2)
        -- Simulate the game's late restore of the previous mode's primary.
        buttons[2] = 7
        for i = 1, 200 do __psycoop_tick_power_loadout() end
        assert(__psycoop_pending_loadout ~= nil and buttons[2] == 7)
        clock = 0.5
        __psycoop_tick_power_loadout()
        assert(buttons[2] == 0)
        clock = 4
        __psycoop_tick_power_loadout()
        assert(__psycoop_pending_loadout == nil)
        buttons[2] = 7
        __psycoop_tick_power_loadout()
        assert(buttons[2] == 7) -- later manual changes are preserved
        __psycoop_set_power_loadout(0, 6, 2, 1)
        __psycoop_cancel_power_loadout() -- changing to gated Story Co-op
        buttons[2] = 7
        clock = 5
        __psycoop_tick_power_loadout()
        assert(buttons[2] == 7)
    )lua";
    const bool ok = luaL_dostring(L, check) == LUA_OK;
    if (!ok) std::cerr << lua_tostring(L, -1) << "\n";
    PSY_CHECK(ok);
    lua_close(L);
}

// Exercise the generated multiplayer copy of the shared Meat Circus tweaks.
// Lua 4's captured-local and table-iteration syntax is adapted for the Lua 5 test VM.
void test_meat_circus_tweaks() {
    const std::string source = kSharedTweaksLua;
    const auto first = source.find("function PsyCoopTweakOn(");
    const auto first_end = source.find("PsyCoopTweakAnimals =");
    const auto second = source.find("function PsyCoopTweakOlyHealth(");
    const auto second_end = source.find("function PsyCoopTweakMeatCircusLevel(");
    PSY_CHECK(first < first_end && second < second_end);
    std::string script = source.substr(first, first_end - first) + source.substr(second, second_end - second);
    const auto replace = [&](const std::string& from, const std::string& to) {
        std::size_t pos = 0;
        while ((pos = script.find(from, pos)) != std::string::npos) {
            script.replace(pos, from.size(), to);
            pos += to.size();
        }
    };
    replace("for key, old in e.PsyCoopTweakOld do", "for key, old in next, e.PsyCoopTweakOld do");
    for (const char* name : {"original", "moving", "drop", "origCross", "origEnter"}) replace(std::string("%") + name, name);
    lua_State* L = luaL_newstate();
    PSY_CHECK(L != nullptr);
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);
    lua_pop(L, 3);
    const auto run = [&](const char* code) {
        const bool ok = luaL_dostring(L, code) == LUA_OK;
        if (!ok) std::cerr << lua_tostring(L, -1) << "\n";
        PSY_CHECK(ok);
    };
    run("strfind, strupper, floor, max = string.find, string.upper, math.floor, math.max");
    run(script.c_str());
    run(R"lua(
        PsyCoopTweakTweaks = ",original_meat_circus,"
        local moving = function(self) self.moves = (self.moves or 0) + 1 end
        local drop = function(self) self.dropped_at = self.iGrabbedY end
        local water = {stateMoving = moving, listenerWaterCurseDropAtBeach = drop,
                       increment = 20, y = 35048, iGrabbedY = 5}
        function water:getPosition() return 1, self.y, 2 end
        function water:setPosition(x, y, z) self.x, self.y, self.z = x, y, z end
        PsyCoopTweakMeatCircus(water, "mc.props.risingwater")
        local hooked = water.stateMoving
        PsyCoopTweakMeatCircus(water, "mc.props.risingwater")
        assert(water.stateMoving == hooked)
        water:stateMoving()
        assert(water.moves == 1 and water.y == 35068 and water.x == 1 and water.z == 2)
        water:listenerWaterCurseDropAtBeach()
        assert(water.dropped_at == 1000000000 and water.iGrabbedY == 5)
        PsyCoopTweakTweaks = ""
        PsyCoopTweakMeatCircus(water, "mc.props.risingwater")
        assert(water.stateMoving == moving and water.listenerWaterCurseDropAtBeach == drop and not water.PsyCoopTweakWaterHooked)
        PsyCoopTweakTweaks = ",original_meat_circus,"
        PsyCoopTweakMeatCircus(water, "mc.props.risingwater")
        assert(water.stateMoving ~= moving and water.PsyCoopTweakWaterHooked)
        PsyCoopTweakTweaks = ""
        PsyCoopTweakMeatCircus(water, "mc.props.risingwater")
        PsyCoopTweakTweaks = ",original_meat_circus,"
        local oly = {DEFAULT_MAX_HP = 60, MAX_HP = 60, hp = 30}
        PsyCoopTweakMeatCircus(oly, "mc.characters.kidcoach")
        assert(oly.DEFAULT_MAX_HP == 20 and oly.MAX_HP == 20 and oly.hp == 10)
        PsyCoopTweakTweaks = ""
        PsyCoopTweakMeatCircus(oly, "mc.characters.kidcoach")
        assert(oly.DEFAULT_MAX_HP == 60 and oly.MAX_HP == 60 and oly.hp == 30)
        PsyCoopTweakTweaks = ",original_meat_circus,"
        local camera = function(self, on) self.on = on end
        Global = {levelScript = {setUDRLCam = camera}}
        function GetCurrentLevelName() return "MCBB" end
        PsyCoopTweakMeatCamera()
        Global.levelScript:setUDRLCam(1)
        assert(Global.levelScript.on == 0)
        PsyCoopTweakTweaks = ""
        PsyCoopTweakMeatCamera()
        assert(Global.levelScript.setUDRLCam == camera)
        Global.levelScript:setUDRLCam(1)
        assert(Global.levelScript.on == 1)
    )lua");
    lua_close(L);
}

void test_royale_drop_camera() {
    const char* start = std::strstr(kSharedLuaHelperChunk4a, "    function __psycoop_restore_drop_camera()");
    PSY_CHECK(start);
    if (!start) return;
    const char* end = std::strstr(start, "    -- Battle Royale Slow Sky-Drop:");
    PSY_CHECK(end);
    if (!end) return;
    const std::string script = R"(
        local current, mode, pos, angles, collision = 1, 0, nil, nil, 0
        function GetCurrentCamera() return current end
        function SetCurrentCamera(slot) current = slot end
        function SetCamera(a, b) mode = a end
        local dead = false
        function IsDead(p) return dead and 1 or 0 end
        function GetPosition(p) assert(not dead) return 10, 20, 30 end
        function SetCameraPosition(x, y, z) pos = {x, y, z} end
        function SetCameraOrientation(x, y, z) angles = {x, y, z} end
        function CheckForCollision(...)
            if collision == 1 then return 1, 10, 120, 80 end
            if collision == 2 then return 1, 10, 520, 430 end
            return 0
        end
    )" + std::string(start, end) + R"(
        __psycoop_update_drop_camera({})
        assert(current == 2 and mode == 1 and pos[2] == 815 and pos[3] == 630 and angles[1] == -49)
        collision = 2
        __psycoop_update_drop_camera({})
        assert(current == 2 and pos[3] < 630 and pos[3] > 30)
        collision = 1
        __psycoop_update_drop_camera({})
        assert(current == 1 and not __psycoop_drop_cam)
        collision = 0
        __psycoop_update_drop_camera({})
        current = 3
        __psycoop_restore_drop_camera()
        assert(current == 3 and not __psycoop_drop_cam)
        __psycoop_menu_cam = {}
        __psycoop_update_drop_camera({})
        assert(current == 3 and not __psycoop_drop_cam)
        __psycoop_menu_cam = nil
        __psycoop_in_cutscene = 1
        __psycoop_update_drop_camera({})
        assert(current == 3 and not __psycoop_drop_cam)
        __psycoop_in_cutscene = 0
        __psycoop_update_drop_camera({})
        assert(current == 2)
        dead = true
        __psycoop_update_drop_camera({})
        assert(current == 3 and not __psycoop_drop_cam)
        dead = false
        __psycoop_update_drop_camera({})
        __psycoop_restore_drop_camera()
        assert(current == 3)
    )";
    lua_State* L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);
    lua_settop(L, 0);
    const bool ok = luaL_dostring(L, script.c_str()) == LUA_OK;
    if (!ok) std::cerr << lua_tostring(L, -1) << "\n";
    PSY_CHECK(ok);
    lua_close(L);
}

void test_small_web_room() {
    const std::string script = R"(
        function getn(t) return #t end
        function tinsert(t, v) t[#t + 1] = v end
        function sort(t, cmp) end
        function setglobal(k, v) _G[k] = v end
        function strlower(s) return s end
        function strfind(s, sub) return nil end
        sqrt = math.sqrt
        sin = function(d) return math.sin(math.rad(d)) end
        cos = function(d) return math.cos(math.rad(d)) end
        local player = {x = 0, y = 10, z = 0}
        local web = {Type = "global.collectibles.cobweb", Name = "web", x = 250, y = 80, z = 0}
        Global = {player = player}
        __psycoop_level_age = 100
        function GetPosition(e) return e.x, e.y, e.z end
        function GetOrientation(e) return 0, 0, 0 end
        function foreach_entity(cb) cb(web) end
        function CheckForCollision(x, y, z, x2, y2, z2)
            if x == x2 and z == z2 and y > 0 and y2 < 0 then
                if math.abs(x) > 550 or math.abs(z) > 550 then return 0 end
                return 1, x, 0, z, 0, 1, 0
            end
            if x < -300 or x > 400 then return 1, x, y, z end
            return 0
        end
    )" + std::string(kWebBustersLua) + R"(
        __psycoop_web_scan()
        assert(__psycoop_web_count > 2 and __psycoop_web_count <= 12)
        assert(__psycoop_web_v0_0 == 250)
        for i = 1, __psycoop_web_count - 1 do
            local x = _G["__psycoop_web_v" .. i .. "_0"]
            local z = _G["__psycoop_web_v" .. i .. "_2"]
            assert(x >= -300 and x <= 400 and math.abs(z) <= 550)
        end
        -- Trial maps use checked floors even when authored webs are present.
        function foreach_entity() error("trial scan used authored objects") end
        __psycoop_web_scan(1)
        assert(__psycoop_web_count >= 4 and __psycoop_web_count <= 12)
        for i = 0, __psycoop_web_count - 1 do
            assert(_G["__psycoop_web_v" .. i .. "_1"] == 80)
            assert(_G["__psycoop_web_v" .. i .. "_3"] == -999)
        end
        function foreach_entity(cb) cb(web) end
        -- Wall hits on a vertical cast must not be accepted as floor.
        function CheckForCollision(x, y, z, x2, y2, z2)
            if x == x2 and z == z2 and y > 0 and y2 < 0 then return 1, x, 0, z, 1, 0, 0 end
            return 0
        end
        __psycoop_web_scan()
        assert(__psycoop_web_count == 1)
        __psycoop_web_scan(1)
        assert(__psycoop_web_count == 0)
        -- Downward-facing ceilings must never be treated as trial floors.
        function CheckForCollision(x, y, z, x2, y2, z2)
            if x == x2 and z == z2 and y > 0 and y2 < 0 then return 1, x, 0, z, 0, -1, 0 end
            return 0
        end
        __psycoop_web_scan(1)
        assert(__psycoop_web_count == 0)
        __psycoop_fp_up_x, __psycoop_fp_up_y, __psycoop_fp_up_z = 1000, 0, 0
        function foreach_entity(cb) end
        function CheckForCollision() error("world-Y sampler ran on a wall") end
        __psycoop_web_scan()
        assert(__psycoop_web_count == 1)
        assert(__psycoop_web_v0_0 == 80 and __psycoop_web_v0_1 == 10)
        function foreach_entity(cb) cb(web) end
        function CheckForCollision() return 0 end
        __psycoop_fp_up_x, __psycoop_fp_up_y, __psycoop_fp_up_z = 0, 1000, 0
        __psycoop_web_scan()
        assert(__psycoop_web_count == 1)
    )";
    lua_State* L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, "math", luaopen_math, 1);
    lua_settop(L, 0);
    const bool ok = luaL_dostring(L, script.c_str()) == LUA_OK;
    if (!ok) std::cerr << lua_tostring(L, -1) << "\n";
    PSY_CHECK(ok);
    lua_close(L);
}


static void test_camera_hint_reads() {
    // The x87 loads compare a pending hint against the game's no-hint sentinel.
    const std::uint8_t prefix[] = {
        0xd9, 0x82, 0x14, 0x09, 0, 0, 0xd9, 0x05, 0x12, 0x34, 0x56, 0x78,
        0xda, 0xe9, 0xdf, 0xe0, 0xf6, 0xc4, 0x44, 0x7b, 0x29
    };
    std::array<std::uint8_t, 100> code{};
    std::memcpy(code.data() + 4, prefix, sizeof(prefix));
    PSY_CHECK(!psycoop::find_camera_hint_reads(code.data(), code.size()));
    std::memcpy(code.data() + 40, prefix, sizeof(prefix));
    code[41] = 0x80;
    code[59] = 0x0f;
    code[60] = 0x8b;
    const auto hits = psycoop::find_camera_hint_reads(code.data(), code.size());
    PSY_CHECK(hits && (*hits)[0] == 4 && (*hits)[1] == 40);
    std::memcpy(code.data() + 70, prefix, sizeof(prefix));
    bool ambiguous = false;
    PSY_CHECK(!psycoop::find_camera_hint_reads(code.data(), code.size(), &ambiguous) && ambiguous);
}

static void test_video_blit_call() {
    constexpr std::uint8_t args[] = {
        0x8d, 0x45, 0xac, 0x50, 0x8d, 0x4d, 0x9c, 0x51, 0x6a, 0x02, 0x6a, 0xff,
        0x8b, 0x55, 0xe8, 0x52, 0x8b, 0x8d, 0x68, 0xff, 0xff, 0xff
    };
    std::array<std::uint8_t, 128> code{};
    constexpr std::uint32_t rva = 0x1000;
    auto put_call = [&](std::size_t start) {
        std::memcpy(code.data() + start, args, sizeof(args));
        const auto call = start + sizeof(args);
        code[call] = 0xe8;
        const std::uint32_t rel = 0x1163b0u - (rva + static_cast<std::uint32_t>(call) + 5u);
        std::memcpy(code.data() + call + 1, &rel, sizeof(rel));
        return call;
    };
    PSY_CHECK(!psycoop::find_video_blit_call(nullptr, 0, rva));
    const auto call = put_call(4);
    const auto hit = psycoop::find_video_blit_call(code.data(), code.size(), rva);
    PSY_CHECK(hit && *hit == call);
    PSY_CHECK(!psycoop::find_video_blit_call(code.data(), call + 4, rva));
    code[call + 1] ^= 1;
    PSY_CHECK(!psycoop::find_video_blit_call(code.data(), code.size(), rva));
    put_call(64);
    put_call(4);
    PSY_CHECK(!psycoop::find_video_blit_call(code.data(), code.size(), rva));
}

static void test_camera_auto_rotate() {
    constexpr std::uint8_t signature[] = {
        0x55,0x8b,0xec,0x83,0xec,0x08,0x89,0x4d,0xfc,0x8b,0x45,0xfc,
        0x83,0xb8,0x80,0x04,0,0,0,0x74,0x17,0x8b,0x4d,0xfc,0x8b,0x91,
        0x0c,0x09,0,0,0x83,0xe2,0x01,0x74,0x09,0xc7,0x45,0xf8,0x01,
        0,0,0,0xeb,0x07,0xc7,0x45,0xf8,0,0,0,0,0x8a,0x45,0xf8,0x8b,
        0xe5,0x5d,0xc3
    };
    std::array<std::uint8_t, 160> code{};
    PSY_CHECK(!find_camera_auto_rotate(code.data(), code.size()));
    std::memcpy(code.data() + 8, signature, sizeof(signature));
    const auto hit = find_camera_auto_rotate(code.data(), code.size());
    PSY_CHECK(hit && *hit == 8);
    std::memcpy(code.data() + 80, signature, sizeof(signature));
    bool ambiguous = false;
    PSY_CHECK(!find_camera_auto_rotate(code.data(), code.size(), &ambiguous) && ambiguous);
    code[80] = 0;
    code[8 + 26] ^= 1;
    PSY_CHECK(!find_camera_auto_rotate(code.data(), code.size()));
}

int main() {

    {
        // A mapped image with the SmartCamera setting reader and its neighboring data.
        constexpr std::uint32_t base = 0x400000;
        std::uint8_t image[256] = {};
        auto put = [&](std::size_t at, std::uint32_t value) { std::memcpy(image + at, &value, 4); };
        const std::uint8_t code[] = {0x8b, 0x0d, 0, 0, 0, 0, 0x81, 0xc1, 0, 0, 0, 0,
                                     0x51, 0x8b, 0x15, 0, 0, 0, 0, 0x52};
        std::memcpy(image, code, sizeof(code));
        put(2, base + 100); put(8, 0xee); put(15, base + 104); put(104, base + 120);
        std::memcpy(image + 120, "SmartCamera", sizeof("SmartCamera"));
        const auto location = psycoop::find_win32_smart_camera(image, base, sizeof(image));
        PSY_CHECK(location && location->app_slot == base + 100 && location->field_offset == 0xee);
        std::memcpy(image + 32, image, sizeof(code));
        PSY_CHECK(!psycoop::find_win32_smart_camera(image, base, sizeof(image)));
        image[32] = 0;
        put(15, base + 255);
        PSY_CHECK(!psycoop::find_win32_smart_camera(image, base, sizeof(image)));
    }
    test_camera_hint_reads();
    test_video_blit_call();
    test_camera_auto_rotate();
    test_meat_circus_tweaks();
    test_loadout_restoration();
    test_control_lock();
    test_lava_sheet();
    test_king_ring();
    test_royale_drop_camera();
    test_small_web_room();
    test_lava_push();
    test_ghost();
    test_locked_map();
    test_pointer();
    test_windows();
    test_linux();
    test_macos();
    test_never_stuck();
    test_scroll();
    test_pads();
    test_game_menu_probe();
    test_menu_rows();
    test_radar_place();
    test_hotkey_fit();
    test_hint_device();
    test_hat_filter();
    test_sdl2_pads();
    test_first_person();
    test_recomp_option_hotkeys();
    test_frame_poll_and_puppet_cache();
    std::cout << "test_overlay_mouse: ok\n";
}
