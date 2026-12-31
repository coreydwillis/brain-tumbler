#include "adapter/recomp_options.h"

#include "../../brain-tumbler/native/shared/psyframerate.h"
#include "../../brain-tumbler/native/shared/psyframe_limit.h"
#include "../../brain-tumbler/native/shared/psyhud.h"
#include "../../brain-tumbler/native/shared/psyscene.h"
#include "../../brain-tumbler/native/shared/psytweaks.h"
#include "adapter/win32_scanner.h"
#include "adapter/win32_smart_camera.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace psycoop::recomp_options {
namespace {

// Places in the one Windows program that Recomp accepts, as in recomp_plugin.h
constexpr std::uint32_t kGameApp = 0x0078BC20;           // gGameApp
constexpr std::uint32_t kSceneManager = 0x1CC, kFreezeManager = 0x1DC;
constexpr std::uint32_t kGetCameraChannel = 0x004FA580, kGetCurrentCamera = 0x004FA5A0;
constexpr std::uint32_t kGetFieldOfView = 0x004CDF20, kSetFieldOfView = 0x004CDE80;
constexpr std::uint32_t kShadowDistance = 0x0070BC90;    // 100.0f, only used by renderProjectedShadowsToTexture

const RecompHost* g_host = nullptr;
Win32LuaOffsets g_at{};
PsyLua g_lua{};
int g_frames = 0;
int g_width = 0, g_height = 0;
bool g_tweaks_failed = false;
bool g_no_bloom = false, g_no_distortion = false, g_keep_pitch = false, g_hud_aspect = false;
bool g_show_framerate = false;
float g_hud_scale = 1.0f, g_shadow_distance = 1.0f;

std::uint32_t word(std::uint32_t address) {
    std::uint32_t value = 0;
    std::memcpy(&value, g_host->memory + address, sizeof(value));
    return value;
}
float real(std::uint32_t address) {
    float value = 0;
    std::memcpy(&value, g_host->memory + address, sizeof(value));
    return value;
}
std::uint32_t bits(float value) {
    std::uint32_t result = 0;
    std::memcpy(&result, &value, sizeof(result));
    return result;
}

// Lua's state is an object of the game's, so what goes around as a pointer here is its address there
std::uint32_t address(const void* state) { return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(state)); }
template <typename... Arguments>
std::uint32_t call(std::uintptr_t function, Arguments... arguments) {
    const std::uint32_t list[] = {static_cast<std::uint32_t>(arguments)...};
    return g_host->call(static_cast<std::uint32_t>(function), sizeof...(arguments), list);
}
std::uint32_t copy(const char* text) {
    const std::size_t size = std::strlen(text) + 1;
    const std::uint32_t at = g_host->allocate(static_cast<std::uint32_t>(size));
    if (at) std::memcpy(g_host->memory + at, text, size);
    return at;
}
void use_lua() {
    constexpr std::uint32_t kBase = 0x400000;
    const std::uint8_t* image = g_host->memory + kBase;
    g_at = detect_win32_offsets_in_image(image, kBase, word(kBase + word(kBase + 0x3C) + 0x50));   // SizeOfImage
    if (!g_at.is_complete()) {
        g_host->log("[options] the game's script functions weren't found, so gameplay options and fixes are off");
        return;
    }
    g_lua.gettop = [](void* state) { return static_cast<int>(call(g_at.lua_gettop, address(state))); };
    g_lua.settop = [](void* state, int top) { call(g_at.lua_settop, address(state), top); };
    g_lua.type = [](void* state, int index) { return static_cast<int>(call(g_at.lua_type, address(state), index)); };
    g_lua.getglobal = [](void* state, const char* name) {
        const std::uint32_t text = copy(name);
        call(g_at.lua_getglobal, address(state), text);
        g_host->release(text);
    };
    g_lua.dostring = [](void* state, const char* code) {
        const std::uint32_t text = copy(code);
        if (!text) return -1;
        const int error = static_cast<int>(call(g_at.lua_dostring, address(state), text));
        g_host->release(text);
        return error;
    };
}

std::array<std::atomic<bool>, 4> g_both_sticks{};   // set by the game's input callback

// Backspace, or both sticks pressed in, while the game's window is in front
bool way_out_down() {
    if (!g_host->focused()) return false;
    std::uint8_t keys[256] = {};
    g_host->keys(keys);
    return (keys[0x0E] & 0x80) != 0 || g_both_sticks[0] || g_both_sticks[1] || g_both_sticks[2] || g_both_sticks[3];
}

// About once a second
void run_tweaks() {
    static std::chrono::steady_clock::time_point last{};
    const auto now = std::chrono::steady_clock::now();
    if (!psytweaks_enabled() || g_tweaks_failed || !g_lua.dostring) return;
    const bool leave = g_psy_saves_blocked &&
                       psytweaks_held(way_out_down(), std::chrono::duration<double>(now.time_since_epoch()).count());
    if (!leave && now - last < std::chrono::seconds(1)) return;
    last = now;
    const std::uint32_t app = word(static_cast<std::uint32_t>(g_at.script_vm_singleton));
    const std::uint32_t state = app ? word(app + static_cast<std::uint32_t>(g_at.lua_state_member_offset)) : 0;
    if (!state || psytweaks_run(&g_lua, reinterpret_cast<void*>(static_cast<std::uintptr_t>(state))) >= 0) return;
    g_tweaks_failed = true;
    g_host->log("[options] gameplay options and fixes turned off: their script didn't run");
}

void apply_scene() {
    PsyGame game{};
    game.memory = reinterpret_cast<std::uintptr_t>(g_host->memory);
    game.app = word(kGameApp);
    if (!psyscene_is_address(game.app)) return;
    game.scene_manager = kSceneManager;
    game.freeze_manager = kFreezeManager;
    game.camera_channel = [](std::uint32_t app) {
        const std::uint32_t first = 0;
        return g_host->call_method(kGetCameraChannel, app, 1, &first);
    };
    game.camera = [](std::uint32_t app) { return g_host->call_method(kGetCurrentCamera, app, 0, nullptr); };
    game.fov = [](std::uint32_t camera) { return static_cast<float>(g_host->call_method_number(kGetFieldOfView, camera, 0, nullptr)); };
    game.set_fov = [](std::uint32_t camera, float degrees) {
        const std::uint32_t arguments[] = {bits(degrees), 0, 0, 0};
        g_host->call_method(kSetFieldOfView, camera, 4, arguments);
    };
    static bool logged = false;
    if (psyscene_apply(&game) && !logged) {
        logged = true;
        g_host->log("[options] the first scene is there");
    }
}

// ESpriteManager's list: +0x10 how many, +0x14 the last one used, +0x18 the sprites, of 72 bytes each. A sprite starts
// with its id, or 0 when it isn't used, and has its corners at +0x24.
void scale_sprites(std::uint32_t manager) {
    const float sy = g_hud_scale, sx = g_hud_scale * (g_hud_aspect ? psyhud_aspect(g_width, g_height) : 1.0f);
    if (std::fabs(sx - 1.0f) < 0.005f && std::fabs(sy - 1.0f) < 0.005f) return;
    const std::uint32_t list = psyscene_is_address(manager) ? word(manager) : 0;
    if (!psyscene_is_address(list) || !word(list + 0x10)) return;
    const std::uint32_t last = word(list + 0x14), sprites = word(list + 0x18);
    if (!psyscene_is_address(sprites) || last >= 4096) return;

    // The game can prepare the same sprites twice in a frame. What was moved already is left as it is.
    struct Moved {
        std::uint32_t id;
        std::array<float, 8> to;
    };
    static std::vector<Moved> moved;
    if (moved.size() <= last) moved.resize(last + 1);
    for (std::uint32_t i = 0; i <= last; ++i) {
        const std::uint32_t sprite = sprites + 72 * i, id = word(sprite);
        if (!id) continue;
        std::array<float, 8> corners;
        std::memcpy(corners.data(), g_host->memory + sprite + 0x24, sizeof(corners));
        if (moved[i].id == id && moved[i].to == corners) continue;
        if (!psyhud_scale_sprite(corners.data(), sx, sy)) continue;
        std::memcpy(g_host->memory + sprite + 0x24, corners.data(), sizeof(corners));
        moved[i] = {id, corners};
    }
}

// Single player's Show Framerate, over the picture that's about to be shown
void show_framerate() {
    static PsyFramerate rate;
    static PsyRect rects[PSYFPS_MAX_RECTS];
    static std::vector<RecompCorner> corners;
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const int count = psyfps_rects(rects, psyfps_frame(&rate, now), g_width, g_height);
    corners.clear();
    for (int i = 0; i < count; ++i) {
        const PsyRect& r = rects[i];
        const auto corner = [i](float x, float y) {
            return i == 0 ? RecompCorner{x, y, 10, 13, 28, 184} : RecompCorner{x, y, 255, 255, 255, 255};
        };
        const RecompCorner a = corner(r.left, r.top), b = corner(r.right, r.top);
        const RecompCorner c = corner(r.right, r.bottom), d = corner(r.left, r.bottom);
        corners.insert(corners.end(), {a, b, c, a, c, d});
    }
    if (count) g_host->draw(corners.data(), static_cast<std::uint32_t>(corners.size()));
}

} // namespace

void load(const RecompHost* host) {
    g_host = host;
    std::string on;
    const auto take = [&on](const char* name) -> const char* {
        const char* value = std::getenv(name);
        if (!value || !*value) return nullptr;
        on += std::string(" ") + (std::strncmp(name, "PSY_GFX_", 8) == 0 ? name + 8 : name + 4) + "=" + value;
        return value;
    };
    const auto is_on = [&take](const char* name) {
        const char* value = take(name);
        return value && std::atoi(value) != 0;
    };
    const auto between = [&take](const char* name, float low, float high) {
        const char* value = take(name);
        const float number = value ? static_cast<float>(std::atof(value)) : 1.0f;
        return number >= low && number <= high ? number : 1.0f;
    };
    for (const char* name : {"PSY_GFX_LOD", "PSY_GFX_DRAW_DIST", "PSY_GFX_FOG", "PSY_GFX_FOV", "PSY_GFX_NO_MOTION_BLUR"}) {
        if (const char* value = take(name)) psyscene_set(name, value);
    }
    g_no_bloom = is_on("PSY_GFX_NO_BLOOM");
    g_no_distortion = is_on("PSY_GFX_NO_DISTORTION");
    g_keep_pitch = is_on("PSY_CAM_NO_AUTO_LEVEL");
    g_hud_aspect = is_on("PSY_GFX_HUD_ASPECT");
    g_hud_scale = between("PSY_GFX_HUD_SCALE", 0.5f, 1.0f);
    g_shadow_distance = between("PSY_GFX_SHADOW_DIST", 1.0f, 10.0f);
    g_show_framerate = is_on("PSY_GFX_SHOW_FPS");
    // How far away other characters still have a shadow
    if (g_shadow_distance > 1.01f && real(kShadowDistance) == 100.0f) {
        const float distance = 100.0f * g_shadow_distance;
        std::memcpy(host->memory + kShadowDistance, &distance, sizeof(distance));
    }
    psytweaks_configure(take("PSY_TWEAKS"));
    // The rest waits while multiplayer is on (psytweaks_run). A leftover level is only for a game that starts in single player.
    if (psytweaks_in_multiplayer()) psytweaks_leave_level();
    // Recomp asks keeps_saves() each time, so there's nothing to switch. This lets the start menu have a museum door.
    g_psy_saves_switch = [](int) {};
    if (psytweaks_enabled()) use_lua();
    // Without the script, the level doesn't start and nothing would turn saving on again
    if (psytweaks_cut_level() && g_lua.dostring) {
        g_psy_saves_blocked = 1;
        g_psy_level_changed = [](const char* what, int) { g_host->log((std::string("[options] ") + what).c_str()); };
    }
    g_host->log(("[options] from the launcher:" + (on.empty() ? " none" : on)).c_str());
}

void pace() {
    static const int limit = psyframe_limit_value(std::getenv("PSY_FRAME_LIMIT"));
    psyframe_limit_at(limit);
}

void frame() {
    g_host->picture_size(&g_width, &g_height);
    if (g_show_framerate && !psytweaks_in_multiplayer()) show_framerate();   // a room's own overlay shows it
    if (++g_frames < 5) return;
    apply_scene();
    run_tweaks();
}

void apply_smart_camera(bool enabled) {
    if (!g_host) return;
    static const auto location = [] {
        constexpr std::uint32_t base = 0x400000;
        const auto pe = word(base + 0x3c);
        return find_win32_smart_camera(g_host->memory + base, base, word(base + pe + 0x50));
    }();
    if (!location) return;
    const auto app = word(location->app_slot);
    if (psyscene_is_address(app)) g_host->memory[app + location->field_offset] = enabled ? 1 : 0;
}

std::uint32_t choices() { return g_keep_pitch ? RECOMP_KEEP_CAMERA_PITCH : 0u; }

int before(std::uint32_t function, std::uint32_t object) {
    switch (function) {
    case RECOMP_PREPARE_SPRITES: scale_sprites(object); return 0;
    case RECOMP_DRAW_GLOW: return g_no_bloom;
    case RECOMP_DRAW_PSYCHEDELIC:
    case RECOMP_DRAW_DISTORTION: return g_no_distortion;
    default: return 0;
    }
}

void pad(std::uint32_t index, bool connected, std::uint16_t buttons) {
    constexpr std::uint16_t kSticks = 0x0040 | 0x0080;   // XInput's left and right stick buttons
    if (index < g_both_sticks.size()) g_both_sticks[index] = connected && (buttons & kSticks) == kSticks;
}

bool keeps_saves() { return g_psy_saves_blocked != 0; }

bool is_save(const char* path) {
    if (!path) return false;
    std::string name(path);
    for (char& c : name) c = c == '\\' ? '/' : c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    return name.find("savedgame") != std::string::npos || name.find("profiles/") != std::string::npos;
}

} // namespace psycoop::recomp_options
