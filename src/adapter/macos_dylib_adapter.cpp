#ifdef __APPLE__

#include "adapter/engine_adapter.h"
#include "core/config.h"
#include "mods/character_registry.h"
#include "net/network_manager.h"
#include "ui/gl_hud_overlay.h"

#include <CoreFoundation/CoreFoundation.h>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <fstream>
#include <mach-o/dyld.h>
#include <mutex>
#include <objc/message.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <sstream>
#include <string>

namespace psycoop {

namespace {

struct EScriptVM;
struct lua_State;

// Verified unstripped Mach-O x86_64 addresses from GOG macOS psychonauts_enUS_gog_3_46977.pkg
namespace gog_macos_addr {
constexpr std::uintptr_t kGameAppSingleton  = 0x1006bf068ULL; // GameApp* global singleton (used by Lua_GetCurrentLevelName)
constexpr std::uintptr_t kGetScriptVM       = 0x1001964a0ULL; // __ZN7GameApp11GetScriptVMEv
constexpr std::uintptr_t kScriptVMSingleton = 0x1006c0210ULL; // __ZN9EScriptVM12m_spScriptVME
constexpr std::uintptr_t kGetGlobalState    = 0x1001964c0ULL; // __ZN9EScriptVM14GetGlobalStateEv
constexpr std::uintptr_t kInCutscene        = 0x10049d470ULL; // __ZN9EScriptVM10InCutsceneEv

// Double Fine modified Lua 4.0 C API (lua_Number = float)
constexpr std::uintptr_t kLuaDoString       = 0x100088890ULL;
constexpr std::uintptr_t kLuaGetGlobal      = 0x100083250ULL;
constexpr std::uintptr_t kLuaGetTop         = 0x100082500ULL;
constexpr std::uintptr_t kLuaSetTop         = 0x100082530ULL;
constexpr std::uintptr_t kLuaToNumber       = 0x100082af0ULL;
constexpr std::uintptr_t kLuaToString       = 0x100082c00ULL;
constexpr std::uintptr_t kLuaType           = 0x100082700ULL;
} // namespace gog_macos_addr

struct GameApp;
using GetScriptVMFn    = EScriptVM* (*)(GameApp*);
using GetGlobalStateFn = lua_State* (*)(EScriptVM*);
using InCutsceneFn     = bool (*)(EScriptVM*);
using LuaDoStringFn    = int (*)(lua_State*, const char*);
using LuaGetGlobalFn   = void (*)(lua_State*, const char*);
using LuaGetTopFn      = int (*)(lua_State*);
using LuaSetTopFn      = void (*)(lua_State*, int);
using LuaToNumberFn    = float (*)(lua_State*, int);
using LuaToStringFn    = const char* (*)(lua_State*, int);
using LuaTypeFn        = int (*)(lua_State*, int);

// Lua 4.0 type constants: LUA_TNIL=0, LUA_TUSERDATA=1, LUA_TNUMBER=2, LUA_TSTRING=3, LUA_TTABLE=4, LUA_TFUNCTION=5
constexpr int kLuaTNumber = 2;
constexpr int kLuaTString = 3;

static GlHudOverlay g_hud;

void write_log_line(const std::string& msg) {
    std::fprintf(stderr, "%s\n", msg.c_str());
    if (const char* home = std::getenv("HOME")) {
        std::string path = std::string(home) + "/Library/Logs/psycoopdx.log";
        std::ofstream out(path, std::ios::app);
        if (out.is_open()) {
            out << msg << "\n";
        }
    }
}

std::string escape_lua_single_quoted(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '\\' || c == '\'') out.push_back('\\');
        if (c == '\n' || c == '\r') out.push_back(' ');
        else out.push_back(c);
    }
    return out;
}

template <typename T>
T resolve_main_symbol(const char* sym_name, std::uintptr_t unslid_addr) {
    if (void* p = dlsym(RTLD_MAIN_ONLY, sym_name)) {
        write_log_line(std::string("[psycoopdx] Resolved ") + sym_name + " via dlsym");
        return reinterpret_cast<T>(p);
    }
    const std::intptr_t slide = _dyld_get_image_vmaddr_slide(0);
    const auto addr = static_cast<std::uintptr_t>(static_cast<std::intptr_t>(unslid_addr) + slide);
    char buf[160];
    std::snprintf(buf, sizeof(buf), "[psycoopdx] Resolved %s via slide (slide=0x%llx addr=0x%llx)",
                  sym_name, static_cast<unsigned long long>(slide), static_cast<unsigned long long>(addr));
    write_log_line(buf);
    return reinterpret_cast<T>(addr);
}

struct MacSymbols {
    GameApp** game_app_slot = nullptr;
    GetScriptVMFn get_script_vm = nullptr;
    EScriptVM** script_vm_slot = nullptr;
    GetGlobalStateFn get_global_state = nullptr;
    InCutsceneFn in_cutscene = nullptr;
    LuaDoStringFn lua_dostring = nullptr;
    LuaGetGlobalFn lua_getglobal = nullptr;
    LuaGetTopFn lua_gettop = nullptr;
    LuaSetTopFn lua_settop = nullptr;
    LuaToNumberFn lua_tonumber = nullptr;
    LuaToStringFn lua_tostring = nullptr;
    LuaTypeFn lua_type = nullptr;

    void resolve() {
        // Mach-O symtab stores C++ symbols with two leading underscores (__ZN9...),
        // and dlsym() prepends one underscore, so pass a single leading underscore here.
        const std::intptr_t slide = _dyld_get_image_vmaddr_slide(0);
        game_app_slot    = reinterpret_cast<GameApp**>(static_cast<std::uintptr_t>(static_cast<std::intptr_t>(gog_macos_addr::kGameAppSingleton) + slide));
        get_script_vm    = resolve_main_symbol<GetScriptVMFn>("_ZN7GameApp11GetScriptVMEv", gog_macos_addr::kGetScriptVM);
        script_vm_slot   = resolve_main_symbol<EScriptVM**>("_ZN9EScriptVM12m_spScriptVME", gog_macos_addr::kScriptVMSingleton);
        get_global_state = resolve_main_symbol<GetGlobalStateFn>("_ZN9EScriptVM14GetGlobalStateEv", gog_macos_addr::kGetGlobalState);
        in_cutscene      = resolve_main_symbol<InCutsceneFn>("_ZN9EScriptVM10InCutsceneEv", gog_macos_addr::kInCutscene);
        lua_dostring     = resolve_main_symbol<LuaDoStringFn>("lua_dostring", gog_macos_addr::kLuaDoString);
        lua_getglobal    = resolve_main_symbol<LuaGetGlobalFn>("lua_getglobal", gog_macos_addr::kLuaGetGlobal);
        lua_gettop       = resolve_main_symbol<LuaGetTopFn>("lua_gettop", gog_macos_addr::kLuaGetTop);
        lua_settop       = resolve_main_symbol<LuaSetTopFn>("lua_settop", gog_macos_addr::kLuaSetTop);
        lua_tonumber     = resolve_main_symbol<LuaToNumberFn>("lua_tonumber", gog_macos_addr::kLuaToNumber);
        lua_tostring     = resolve_main_symbol<LuaToStringFn>("lua_tostring", gog_macos_addr::kLuaToString);
        lua_type         = resolve_main_symbol<LuaTypeFn>("lua_type", gog_macos_addr::kLuaType);
    }
};

constexpr const char* kLuaHelperBootstrap = R"lua(
if not __psycoop_helpers_loaded then
    __psycoop_helpers_loaded = 1
    __psycoop_puppets = {}
    __psycoop_puppet_anims = {}
    __psycoop_puppet_names = {}
    __psycoop_level = ""
    __psycoop_anim = ""
    __psycoop_px = 0
    __psycoop_py = 0
    __psycoop_pz = 0
    __psycoop_rx = 0
    __psycoop_ry = 0
    __psycoop_rz = 0
    __psycoop_hp = 100
    __psycoop_rank = 0
    __psycoop_arrowheads = 0
    __psycoop_powers = 0
    __psycoop_keep_cutscenes = 0
    __psycoop_hud_msgs = {}
    __psycoop_hud_ticks = {}

    function __psycoop_hud_msg(text)
        -- Shift up to 4 slots (Lua 4.0 compatible, no # operator)
        local i = 4
        while i > 1 do
            __psycoop_hud_msgs[i] = __psycoop_hud_msgs[i - 1]
            __psycoop_hud_ticks[i] = __psycoop_hud_ticks[i - 1]
            i = i - 1
        end
        __psycoop_hud_msgs[1] = text
        __psycoop_hud_ticks[1] = 240
        if GamePrint then
            GamePrint(text)
        end
    end

    function __psycoop_draw_hud()
        if not DrawText or not Global or not Global.player or not GetPosition then return end
        local px, py, pz = GetPosition(Global.player)
        if not px then return end
        local i = 1
        while i <= 4 do
            local t = __psycoop_hud_ticks[i]
            local m = __psycoop_hud_msgs[i]
            if t and t > 0 and m then
                DrawText(px, py + 220 - (i - 1) * 28, pz, m, 1.0)
                __psycoop_hud_ticks[i] = t - 1
            end
            i = i + 1
        end
    end

    function __psycoop_poll_local()
        __psycoop_draw_hud()
        if GetCurrentLevelName then
            __psycoop_level = GetCurrentLevelName() or ""
        end
        if __psycoop_level == "" and saved and saved.ST and saved.ST.lastSubLevel then
            __psycoop_level = saved.ST.lastSubLevel
        end
        if Global and Global.player then
            local p = Global.player
            if GetPosition then
                local x, y, z = GetPosition(p)
                if x then __psycoop_px, __psycoop_py, __psycoop_pz = x, y, z end
            end
            if GetOrientation then
                local rx, ry, rz = GetOrientation(p)
                if rx then __psycoop_rx, __psycoop_ry, __psycoop_rz = rx, ry, rz end
            end
            if GetCurrentAnimName then
                __psycoop_anim = GetCurrentAnimName(p) or ""
            end
            if p.stats then
                if p.stats.psiHealth then __psycoop_hp = p.stats.psiHealth end
                if p.stats.rank then __psycoop_rank = p.stats.rank end
                if p.stats.arrowheads then __psycoop_arrowheads = p.stats.arrowheads end
            end
            if IsPowerEnabled then
                local mask = 0
                local bitval = 1
                local b = 0
                while b < 8 do
                    if IsPowerEnabled(b) == 1 then
                        mask = mask + bitval
                    end
                    bitval = bitval * 2
                    b = b + 1
                end
                __psycoop_powers = mask
            end
        end
        if __psycoop_keep_cutscenes == 0 and Global and Global.cutsceneScript and Global.cutsceneScript.skipCutscene then
            Global.cutsceneScript:skipCutscene()
        end
    end

    function __psycoop_ensure_puppet(id, meshPath)
        __psycoop_puppet_ready = 0
        if __psycoop_puppets[id] then
            __psycoop_puppet_ready = 1
            return
        end
        if not Global or not Global.player then return end
        if SpawnScript then
            local puppet = SpawnScript('Global.Characters.GenericMover', 'PsyCoopPuppet_' .. id)
            if not puppet then
                puppet = SpawnScript('Global.Characters.Dart', 'PsyCoopPuppet_' .. id)
            end
            if puppet then
                if SetPhysics then SetPhysics(puppet, 0) end
                if SetVelocity then SetVelocity(puppet, 0, 0, 0) end
                if LoadMesh and meshPath and meshPath ~= "" then
                    LoadMesh(puppet, meshPath)
                end
                __psycoop_puppets[id] = puppet
                __psycoop_puppet_anims[id] = ""
                __psycoop_puppet_ready = 1
            end
        end
    end

    function __psycoop_set_puppet_name(id, name)
        __psycoop_puppet_names[id] = name
    end

    function __psycoop_update_puppet(id, x, y, z, rx, ry, rz, animName)
        local puppet = __psycoop_puppets[id]
        if not puppet then return end
        if SetPosition then SetPosition(puppet, x, y, z) end
        if SetOrientation then SetOrientation(puppet, rx, ry, rz) end
        if SetVelocity then SetVelocity(puppet, 0, 0, 0) end
        if animName and animName ~= "" and animName ~= __psycoop_puppet_anims[id] and LoadAnim then
            LoadAnim(puppet, animName, 0.1, 1)
            __psycoop_puppet_anims[id] = animName
        end
        local pname = __psycoop_puppet_names[id]
        if DrawText and pname and pname ~= "" then
            DrawText(x, y + 185, z, pname, 1.0)
        end
    end

    function __psycoop_despawn_puppet(id)
        local puppet = __psycoop_puppets[id]
        if puppet and KillScript then
            KillScript(puppet)
        end
        __psycoop_puppets[id] = nil
        __psycoop_puppet_anims[id] = nil
        __psycoop_puppet_names[id] = nil
    end
end
)lua";

} // namespace

class MacOSDylibAdapter final : public EngineAdapter {
public:
    bool initialize() override {
        syms_.resolve();
        write_log_line("[psycoopdx] MacOSDylibAdapter initialized (native 64-bit x86_64 Mach-O, main-queue timer)");
        return true;
    }

    void shutdown() override {
        write_log_line("[psycoopdx] MacOSDylibAdapter shutting down");
    }

    bool is_lua_ready() const override {
        lua_State* L = active_lua_state();
        static bool s_logged_lua = false;
        if (L && !s_logged_lua) {
            s_logged_lua = true;
            write_log_line("[psycoopdx] Lua VM is ready!");
        }
        return L != nullptr;
    }

    std::string get_current_level_code() const override {
        lua_State* L = active_lua_state();
        if (!L) return {};
        ensure_helpers(L);
        syms_.lua_dostring(L, "__psycoop_poll_local()");
        std::string lvl = read_global_string(L, "__psycoop_level");
        static std::string s_last_logged_lvl = "__unset__";
        if (lvl != s_last_logged_lvl) {
            s_last_logged_lvl = lvl;
            write_log_line("[psycoopdx] Observed level='" + lvl + "'");
        }
        return lvl;
    }

    PlayerState read_local_player_state() const override {
        PlayerState state{};
        lua_State* L = active_lua_state();
        if (!L) return state;

        ensure_helpers(L);
        syms_.lua_dostring(L, "__psycoop_poll_local()");

        state.position.x = read_global_float(L, "__psycoop_px");
        state.position.y = read_global_float(L, "__psycoop_py");
        state.position.z = read_global_float(L, "__psycoop_pz");
        state.rotation_deg.x = read_global_float(L, "__psycoop_rx");
        state.rotation_deg.y = read_global_float(L, "__psycoop_ry");
        state.rotation_deg.z = read_global_float(L, "__psycoop_rz");
        state.anim_name = read_global_string(L, "__psycoop_anim");
        state.health = static_cast<std::uint16_t>(read_global_float(L, "__psycoop_hp"));

        if (EScriptVM* vm = active_script_vm()) {
            state.in_cutscene = syms_.in_cutscene(vm);
        }
        return state;
    }

    bool ensure_remote_puppet(std::uint8_t global_index, CharacterId character) override {
        lua_State* L = active_lua_state();
        if (!L) return false;
        ensure_helpers(L);
        const auto& def = CharacterRegistry::find_by_id(character);
        char cmd[256];
        std::snprintf(cmd, sizeof(cmd), "__psycoop_ensure_puppet(%u, '%s')",
                      static_cast<unsigned>(global_index), def.mesh_path.c_str());
        syms_.lua_dostring(L, cmd);
        return read_global_float(L, "__psycoop_puppet_ready") == 1.0f;
    }

    void set_remote_puppet_name(std::uint8_t global_index, const std::string& display_name) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        const std::string cmd = "__psycoop_set_puppet_name(" + std::to_string(global_index) + ", '" + escape_lua_single_quoted(display_name) + "')";
        syms_.lua_dostring(L, cmd.c_str());
    }

    void update_remote_puppet(std::uint8_t global_index, const PlayerState& state) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        const std::string anim = escape_lua_single_quoted(state.anim_name);
        char cmd[384];
        std::snprintf(cmd, sizeof(cmd),
                      "__psycoop_update_puppet(%u, %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, '%s')",
                      static_cast<unsigned>(global_index),
                      state.position.x, state.position.y, state.position.z,
                      state.rotation_deg.x, state.rotation_deg.y, state.rotation_deg.z,
                      anim.c_str());
        syms_.lua_dostring(L, cmd);
    }

    void despawn_remote_puppet(std::uint8_t global_index) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        char cmd[96];
        std::snprintf(cmd, sizeof(cmd), "__psycoop_despawn_puppet(%u)", static_cast<unsigned>(global_index));
        syms_.lua_dostring(L, cmd);
    }

    SavedProgression read_local_saved_progression() const override {
        SavedProgression prog{};
        lua_State* L = active_lua_state();
        if (!L) return prog;
        ensure_helpers(L);
        prog.psi_rank = static_cast<std::uint16_t>(read_global_float(L, "__psycoop_rank"));
        prog.arrowheads = static_cast<std::uint32_t>(read_global_float(L, "__psycoop_arrowheads"));
        prog.unlocked_powers = static_cast<std::uint32_t>(read_global_float(L, "__psycoop_powers"));
        return prog;
    }

    void apply_saved_progression(const SavedProgression& progression) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        std::ostringstream oss;
        oss << "if Global and Global.player and Global.player.stats then "
            << "if Global.player.stats.rank and Global.player.stats.rank < " << progression.psi_rank
            << " then Global.player.stats.rank = " << progression.psi_rank << " end end ";
        if (progression.unlocked_powers != kPsiNone) {
            for (int bit = 0; bit < 8; ++bit) {
                if (progression.unlocked_powers & (1u << bit)) {
                    oss << "if EnablePower then EnablePower(" << bit << ", 1) end ";
                }
            }
        }
        syms_.lua_dostring(L, oss.str().c_str());
    }

    void warp_to_level(const std::string& level_code) override {
        lua_State* L = active_lua_state();
        if (!L || level_code.empty()) return;
        write_log_line("[psycoopdx] Warping to level " + level_code);
        char cmd[320];
        std::snprintf(cmd, sizeof(cmd),
                      "if Global and LoadNewLevel then "
                      "if Global.prepareNewGame then Global:prepareNewGame() end "
                      "if saved and saved.Global then saved.Global.bLoadedFromMainMenu = 1 end "
                      "LoadNewLevel('%s') end",
                      level_code.c_str());
        syms_.lua_dostring(L, cmd);
    }

    void set_local_character(CharacterId character) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        const auto& def = CharacterRegistry::find_by_id(character);
        char cmd[256];
        std::snprintf(cmd, sizeof(cmd), "if LoadNewPlayerMesh then LoadNewPlayerMesh('%s') end",
                      def.mesh_path.c_str());
        syms_.lua_dostring(L, cmd);
    }

    void show_hud_message(const std::string& message) override {
        write_log_line(message);
        g_hud.push_message(message);
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        const std::string cmd = "__psycoop_hud_msg('" + escape_lua_single_quoted(message) + "')";
        syms_.lua_dostring(L, cmd.c_str());
    }

    void set_cutscenes_enabled(bool enabled) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        syms_.lua_dostring(L, enabled ? "__psycoop_keep_cutscenes = 1" : "__psycoop_keep_cutscenes = 0");
    }

    bool execute_game_lua(const std::string& lua_chunk) override {
        lua_State* L = active_lua_state();
        if (!L) return false;
        return syms_.lua_dostring(L, lua_chunk.c_str()) == 0;
    }

private:
    EScriptVM* active_script_vm() const {
        if (syms_.script_vm_slot && *syms_.script_vm_slot) {
            return *syms_.script_vm_slot;
        }
        if (syms_.game_app_slot && *syms_.game_app_slot && syms_.get_script_vm) {
            return syms_.get_script_vm(*syms_.game_app_slot);
        }
        return nullptr;
    }

    lua_State* active_lua_state() const {
        EScriptVM* vm = active_script_vm();
        if (!vm || !syms_.get_global_state) return nullptr;
        return syms_.get_global_state(vm);
    }

    void ensure_helpers(lua_State* L) const {
        if (read_global_float(L, "__psycoop_helpers_loaded") != 1.0f) {
            syms_.lua_dostring(L, kLuaHelperBootstrap);
        }
    }

    float read_global_float(lua_State* L, const char* name) const {
        const int top = syms_.lua_gettop(L);
        syms_.lua_getglobal(L, name);
        float result = 0.0f;
        if (syms_.lua_type(L, -1) == kLuaTNumber) {
            result = syms_.lua_tonumber(L, -1);
        }
        syms_.lua_settop(L, top);
        return result;
    }

    std::string read_global_string(lua_State* L, const char* name) const {
        const int top = syms_.lua_gettop(L);
        syms_.lua_getglobal(L, name);
        std::string result;
        if (syms_.lua_type(L, -1) == kLuaTString) {
            const char* s = syms_.lua_tostring(L, -1);
            if (s) result = s;
        }
        syms_.lua_settop(L, top);
        return result;
    }

    MacSymbols syms_{};
};

static MacOSDylibAdapter g_adapter;
static CoopNetworkManager g_net;
static dispatch_source_t g_tick_timer = nullptr;
static CFRunLoopTimerRef g_runloop_timer = nullptr;
static std::chrono::steady_clock::time_point g_last_frame;
static std::mutex g_tick_mutex;
static IMP g_orig_flush_buffer = nullptr;

static void tick_from_macos_loop() {
    if (!pthread_main_np()) {
        dispatch_async(dispatch_get_main_queue(), ^{
            tick_from_macos_loop();
        });
        return;
    }
    std::lock_guard<std::mutex> lock(g_tick_mutex);
    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float>(now - g_last_frame).count();
    if (dt < 0.005f) {
        return;
    }
    g_last_frame = now;
    static bool s_logged_first_tick = false;
    if (!s_logged_first_tick) {
        s_logged_first_tick = true;
        write_log_line("[psycoopdx] First main-thread tick running");
    }
    g_net.tick(g_adapter, dt);
}

static std::string build_macos_status_line(const CoopNetworkManager& net) {
    if (net.role() == NetworkRole::Disconnected) {
        return "PSYCOOPDX | STANDBY";
    }
    int count = 0;
    for (const auto& p : net.session().network_players()) {
        if (p.connected) ++count;
    }
    const auto& me = net.session().network_players()[net.local_global_index()];
    const std::string lvl = me.level_code.empty() ? "MENU" : me.level_code;
    if (net.role() == NetworkRole::Host) {
        return "PSYCOOPDX | HOST UDP:" + std::to_string(net.local_port()) +
               " | " + std::to_string(count) + "/16 | " + lvl;
    }
    if (!net.is_connected()) {
        return "PSYCOOPDX | CONNECTING... | " + lvl;
    }
    return "PSYCOOPDX | ONLINE | " + std::to_string(count) + "/16 | " + lvl;
}

static void psycoop_nsopengl_flush_buffer(id self, SEL _cmd) {
    static int s_flush_count = 0;
    ++s_flush_count;
    if (s_flush_count == 1 || s_flush_count == 120) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "[psycoopdx] flushBuffer #%d (main=%d lua_ready=%d)",
                      s_flush_count, pthread_main_np() ? 1 : 0, g_adapter.is_lua_ready() ? 1 : 0);
        write_log_line(buf);
    }
    tick_from_macos_loop();
    g_hud.set_status_line(build_macos_status_line(g_net));
    g_hud.render_if_available();
    if (g_orig_flush_buffer) {
        reinterpret_cast<void (*)(id, SEL)>(g_orig_flush_buffer)(self, _cmd);
    }
}

static void install_nsopengl_flush_hook() {
    SEL sel = sel_registerName("flushBuffer");
    // Swizzle SDLOpenGLContext if it defines its own flushBuffer, otherwise NSOpenGLContext
    Class sdl_cls = objc_getClass("SDLOpenGLContext");
    Class base_cls = objc_getClass("NSOpenGLContext");
    Class target_cls = base_cls;
    if (sdl_cls) {
        Method sdl_m = class_getInstanceMethod(sdl_cls, sel);
        Method base_m = base_cls ? class_getInstanceMethod(base_cls, sel) : nullptr;
        if (sdl_m && sdl_m != base_m) {
            target_cls = sdl_cls;
        }
    }
    if (!target_cls) {
        write_log_line("[psycoopdx] WARN: NSOpenGLContext class not found for swizzling");
        return;
    }
    Method method = class_getInstanceMethod(target_cls, sel);
    if (!method) {
        write_log_line("[psycoopdx] WARN: flushBuffer method not found");
        return;
    }
    g_orig_flush_buffer = method_setImplementation(method, reinterpret_cast<IMP>(psycoop_nsopengl_flush_buffer));
    write_log_line(std::string("[psycoopdx] Swizzled -[") + class_getName(target_cls) + " flushBuffer] for per-frame ticking");
}

static void psycoop_runloop_timer_cb(CFRunLoopTimerRef /*timer*/, void* /*info*/) {
    if (!g_orig_flush_buffer) {
        install_nsopengl_flush_hook();
    }
    tick_from_macos_loop();
}

__attribute__((constructor))
static void psycoop_macos_on_load() {
    if (const char* home = std::getenv("HOME")) {
        std::ofstream clear_log(std::string(home) + "/Library/Logs/psycoopdx.log", std::ios::trunc);
    }
    write_log_line("[psycoopdx] libpsycoopdx.dylib constructor entered");
    g_adapter.initialize();
    g_last_frame = std::chrono::steady_clock::now();

    const CoopConfig cfg = load_coop_config("psycoopdx.ini");
    g_net.configure_world_entry(cfg.skip_intro, cfg.keep_cutscenes, cfg.start_level);
    g_net.set_gamemode(cfg.gamemode);
    if (auto cdef = CharacterRegistry::find_by_short_name(cfg.character)) {
        g_net.set_local_character(cdef->id, nullptr);
    }

    if (cfg.mode == "host") {
        if (g_net.start_host(cfg.port, cfg.player_name)) {
            const std::string msg = "[psycoopdx] Hosting lobby on UDP " + std::to_string(cfg.port) + " as " + cfg.player_name;
            write_log_line(msg + " (skip_intro=" + (cfg.skip_intro ? "1" : "0") +
                           ", keep_cutscenes=" + (cfg.keep_cutscenes ? "1" : "0") +
                           ", start_level=" + cfg.start_level + ")");
            g_hud.push_message(msg);
        } else {
            write_log_line("[psycoopdx] ERROR: Failed to bind UDP port " + std::to_string(cfg.port));
        }
    } else if (cfg.mode == "client") {
        if (g_net.start_client(cfg.host_ip, cfg.port, cfg.player_name)) {
            const std::string msg = "[psycoopdx] Connecting to " + cfg.host_ip + ":" + std::to_string(cfg.port) + " as " + cfg.player_name;
            write_log_line(msg);
            g_hud.push_message(msg);
        } else {
            write_log_line("[psycoopdx] ERROR: Failed to open UDP client socket");
        }
    } else {
        write_log_line("[psycoopdx] Loaded in standby mode (configure psycoopdx.ini or PSYCOOP_MODE)");
    }

    // 1. Swizzle -[NSOpenGLContext flushBuffer], which statically linked SDL2 Cocoa_GL_SwapWindow calls every frame.
    install_nsopengl_flush_hook();

    // 2. Attach a 30 Hz CFRunLoopTimer to CFRunLoopGetMain() in kCFRunLoopCommonModes
    //    so ticks also fire whenever SDL2 Cocoa_PumpEvents polls NSApp events.
    g_runloop_timer = CFRunLoopTimerCreate(
        kCFAllocatorDefault,
        CFAbsoluteTimeGetCurrent() + 0.1,
        0.033,
        0,
        0,
        psycoop_runloop_timer_cb,
        nullptr);
    if (g_runloop_timer) {
        CFRunLoopAddTimer(CFRunLoopGetMain(), g_runloop_timer, kCFRunLoopCommonModes);
    }

    // 3. Fallback main-queue GCD timer.
    g_tick_timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
    dispatch_source_set_timer(g_tick_timer,
                              dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC),
                              33 * NSEC_PER_MSEC,
                              5 * NSEC_PER_MSEC);
    dispatch_source_set_event_handler(g_tick_timer, ^{
        tick_from_macos_loop();
    });
    dispatch_resume(g_tick_timer);
}

__attribute__((destructor))
static void psycoop_macos_on_unload() {
    if (g_runloop_timer) {
        CFRunLoopTimerInvalidate(g_runloop_timer);
        CFRelease(g_runloop_timer);
        g_runloop_timer = nullptr;
    }
    if (g_tick_timer) {
        dispatch_source_cancel(g_tick_timer);
        g_tick_timer = nullptr;
    }
    g_net.stop();
    g_adapter.shutdown();
}

} // namespace psycoop

#endif // __APPLE__
