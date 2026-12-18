#ifdef __linux__

#include "adapter/engine_adapter.h"
#include "core/config.h"
#include "mods/character_registry.h"
#include "net/network_manager.h"
#include "ui/gl_hud_overlay.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <fstream>
#include <sstream>
#include <string>

namespace psycoop {

namespace {

struct EScriptVM;
struct lua_State;

// Verified fixed virtual addresses from unstripped GOG Linux 2.0.0.4 (32-bit i386, ET_EXEC)
namespace gog_linux_addr {
constexpr std::uintptr_t kScriptVMSingleton = 0x086b17ac; // EScriptVM::m_spScriptVM
constexpr std::uintptr_t kGetGlobalState    = 0x082e212c; // lua_State* EScriptVM::GetGlobalState()
constexpr std::uintptr_t kInCutscene        = 0x084c31f4; // bool EScriptVM::InCutscene()

// Double Fine modified Lua 4.0 C API (lua_Number = float)
constexpr std::uintptr_t kLuaDoString       = 0x081e8505;
constexpr std::uintptr_t kLuaGetGlobal      = 0x081e4be4;
constexpr std::uintptr_t kLuaGetTop         = 0x081e435a;
constexpr std::uintptr_t kLuaSetTop         = 0x081e4375;
constexpr std::uintptr_t kLuaToNumber       = 0x081e4705;
constexpr std::uintptr_t kLuaToString       = 0x081e4784;
constexpr std::uintptr_t kLuaType           = 0x081e44b9;
} // namespace gog_linux_addr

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

// Verified Psychonauts Lua 4.0 C-API calls:
// GetCurrentLevelName, GetPosition, SetPosition, GetOrientation, SetOrientation,
// GetCurrentAnimName, SpawnScript, KillScript, LoadMesh, LoadNewPlayerMesh,
// EnablePower, LoadNewLevel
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

static GlHudOverlay g_hud;

void write_linux_log(const std::string& msg) {
    std::fprintf(stderr, "%s\n", msg.c_str());
    if (const char* home = std::getenv("HOME")) {
        std::string path = std::string(home) + "/.local/share/psycoopdx/psycoopdx.log";
        std::ofstream out(path, std::ios::app);
        if (out.is_open()) {
            out << msg << "\n";
        }
    }
}

} // namespace

class LinuxPreloadAdapter final : public EngineAdapter {
public:
    bool initialize() override {
        if (const char* home = std::getenv("HOME")) {
            std::ofstream clear_log(std::string(home) + "/.local/share/psycoopdx/psycoopdx.log", std::ios::trunc);
        }
        write_linux_log("[psycoopdx] LinuxPreloadAdapter initialized (32-bit GOG/Steam ELF)");
        return true;
    }

    void shutdown() override {
        write_linux_log("[psycoopdx] LinuxPreloadAdapter shutting down");
    }

    bool is_lua_ready() const override {
        return active_lua_state() != nullptr;
    }

    std::string get_current_level_code() const override {
        lua_State* L = active_lua_state();
        if (!L) return {};
        ensure_helpers(L);
        do_string(L, "__psycoop_poll_local()");
        return read_global_string(L, "__psycoop_level");
    }

    PlayerState read_local_player_state() const override {
        PlayerState state{};
        lua_State* L = active_lua_state();
        if (!L) return state;

        ensure_helpers(L);
        do_string(L, "__psycoop_poll_local()");

        state.position.x = read_global_float(L, "__psycoop_px");
        state.position.y = read_global_float(L, "__psycoop_py");
        state.position.z = read_global_float(L, "__psycoop_pz");
        state.rotation_deg.x = read_global_float(L, "__psycoop_rx");
        state.rotation_deg.y = read_global_float(L, "__psycoop_ry");
        state.rotation_deg.z = read_global_float(L, "__psycoop_rz");
        state.anim_name = read_global_string(L, "__psycoop_anim");
        state.health = static_cast<std::uint16_t>(read_global_float(L, "__psycoop_hp"));

        if (EScriptVM* vm = active_script_vm()) {
            auto in_cutscene = reinterpret_cast<InCutsceneFn>(gog_linux_addr::kInCutscene);
            state.in_cutscene = in_cutscene(vm);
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
        do_string(L, cmd);
        return read_global_float(L, "__psycoop_puppet_ready") == 1.0f;
    }

    void set_remote_puppet_name(std::uint8_t global_index, const std::string& display_name) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        std::string escaped;
        for (char c : display_name) {
            if (c == '\\' || c == '\'') escaped.push_back('\\');
            escaped.push_back((c == '\n' || c == '\r') ? ' ' : c);
        }
        const std::string cmd = "__psycoop_set_puppet_name(" + std::to_string(global_index) + ", '" + escaped + "')";
        do_string(L, cmd.c_str());
    }

    void update_remote_puppet(std::uint8_t global_index, const PlayerState& state) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        std::string anim;
        for (char c : state.anim_name) {
            if (c == '\\' || c == '\'') anim.push_back('\\');
            else if (c != '\n' && c != '\r') anim.push_back(c);
        }
        char cmd[384];
        std::snprintf(cmd, sizeof(cmd),
                      "__psycoop_update_puppet(%u, %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, '%s')",
                      static_cast<unsigned>(global_index),
                      state.position.x, state.position.y, state.position.z,
                      state.rotation_deg.x, state.rotation_deg.y, state.rotation_deg.z,
                      anim.c_str());
        do_string(L, cmd);
    }

    void despawn_remote_puppet(std::uint8_t global_index) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        char cmd[96];
        std::snprintf(cmd, sizeof(cmd), "__psycoop_despawn_puppet(%u)", static_cast<unsigned>(global_index));
        do_string(L, cmd);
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
        // Enable unlocked PSI powers via native EnablePower()
        if (progression.unlocked_powers != kPsiNone) {
            for (int bit = 0; bit < 8; ++bit) {
                if (progression.unlocked_powers & (1u << bit)) {
                    oss << "if EnablePower then EnablePower(" << bit << ", 1) end ";
                }
            }
        }
        do_string(L, oss.str().c_str());
    }

    void warp_to_level(const std::string& level_code) override {
        lua_State* L = active_lua_state();
        if (!L || level_code.empty()) return;
        char cmd[320];
        std::snprintf(cmd, sizeof(cmd),
                      "if Global and LoadNewLevel then "
                      "if Global.prepareNewGame then Global:prepareNewGame() end "
                      "if saved and saved.Global then saved.Global.bLoadedFromMainMenu = 1 end "
                      "LoadNewLevel('%s') end",
                      level_code.c_str());
        do_string(L, cmd);
    }

    void set_local_character(CharacterId character) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        const auto& def = CharacterRegistry::find_by_id(character);
        char cmd[256];
        std::snprintf(cmd, sizeof(cmd), "if LoadNewPlayerMesh then LoadNewPlayerMesh('%s') end",
                      def.mesh_path.c_str());
        do_string(L, cmd);
    }

    void show_hud_message(const std::string& message) override {
        write_linux_log(message);
        g_hud.push_message(message);
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        std::string escaped;
        for (char c : message) {
            if (c == '\\' || c == '\'') escaped.push_back('\\');
            escaped.push_back((c == '\n' || c == '\r') ? ' ' : c);
        }
        const std::string cmd = "__psycoop_hud_msg('" + escaped + "')";
        do_string(L, cmd.c_str());
    }

    void set_cutscenes_enabled(bool enabled) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        do_string(L, enabled ? "__psycoop_keep_cutscenes = 1" : "__psycoop_keep_cutscenes = 0");
    }

    bool execute_game_lua(const std::string& lua_chunk) override {
        lua_State* L = active_lua_state();
        if (!L) return false;
        return do_string(L, lua_chunk.c_str()) == 0;
    }

private:
    static EScriptVM* active_script_vm() {
        auto** slot = reinterpret_cast<EScriptVM**>(gog_linux_addr::kScriptVMSingleton);
        return slot ? *slot : nullptr;
    }

    static lua_State* active_lua_state() {
        EScriptVM* vm = active_script_vm();
        if (!vm) return nullptr;
        auto get_state = reinterpret_cast<GetGlobalStateFn>(gog_linux_addr::kGetGlobalState);
        return get_state(vm);
    }

    static int do_string(lua_State* L, const char* code) {
        auto fn = reinterpret_cast<LuaDoStringFn>(gog_linux_addr::kLuaDoString);
        return fn(L, code);
    }

    // O(1) guard: avoids reparsing the helper script every frame
    static void ensure_helpers(lua_State* L) {
        if (read_global_float(L, "__psycoop_helpers_loaded") != 1.0f) {
            do_string(L, kLuaHelperBootstrap);
        }
    }

    static float read_global_float(lua_State* L, const char* name) {
        auto get_top = reinterpret_cast<LuaGetTopFn>(gog_linux_addr::kLuaGetTop);
        auto set_top = reinterpret_cast<LuaSetTopFn>(gog_linux_addr::kLuaSetTop);
        auto get_global = reinterpret_cast<LuaGetGlobalFn>(gog_linux_addr::kLuaGetGlobal);
        auto lua_type = reinterpret_cast<LuaTypeFn>(gog_linux_addr::kLuaType);
        auto to_number = reinterpret_cast<LuaToNumberFn>(gog_linux_addr::kLuaToNumber);

        const int top = get_top(L);
        get_global(L, name);
        float result = 0.0f;
        if (lua_type(L, -1) == kLuaTNumber) {
            result = to_number(L, -1);
        }
        set_top(L, top);
        return result;
    }

    static std::string read_global_string(lua_State* L, const char* name) {
        auto get_top = reinterpret_cast<LuaGetTopFn>(gog_linux_addr::kLuaGetTop);
        auto set_top = reinterpret_cast<LuaSetTopFn>(gog_linux_addr::kLuaSetTop);
        auto get_global = reinterpret_cast<LuaGetGlobalFn>(gog_linux_addr::kLuaGetGlobal);
        auto lua_type = reinterpret_cast<LuaTypeFn>(gog_linux_addr::kLuaType);
        auto to_string = reinterpret_cast<LuaToStringFn>(gog_linux_addr::kLuaToString);

        const int top = get_top(L);
        get_global(L, name);
        std::string result;
        if (lua_type(L, -1) == kLuaTString) {
            const char* s = to_string(L, -1);
            if (s) result = s;
        }
        set_top(L, top);
        return result;
    }
};

static LinuxPreloadAdapter g_adapter;
static CoopNetworkManager g_net;
static bool g_initialized = false;
static std::chrono::steady_clock::time_point g_last_frame;

static std::string build_status_line(const CoopNetworkManager& net) {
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

static void init_from_config() {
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
            write_linux_log(msg);
            g_hud.push_message(msg);
        }
    } else if (cfg.mode == "client") {
        if (g_net.start_client(cfg.host_ip, cfg.port, cfg.player_name)) {
            const std::string msg = "[psycoopdx] Connecting to " + cfg.host_ip + ":" + std::to_string(cfg.port) + " as " + cfg.player_name;
            write_linux_log(msg);
            g_hud.push_message(msg);
        }
    } else {
        write_linux_log("[psycoopdx] Loaded in standby mode (configure psycoopdx.ini or PSYCOOP_MODE)");
    }
}

} // namespace psycoop

extern "C" void SDL_GL_SwapBuffers(void) {
    using SwapFn = void (*)(void);
    static SwapFn real_swap = reinterpret_cast<SwapFn>(dlsym(RTLD_NEXT, "SDL_GL_SwapBuffers"));

    if (!psycoop::g_initialized) {
        psycoop::g_initialized = true;
        psycoop::init_from_config();
    }

    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float>(now - psycoop::g_last_frame).count();
    psycoop::g_last_frame = now;

    psycoop::g_net.tick(psycoop::g_adapter, dt);
    psycoop::g_hud.set_status_line(psycoop::build_status_line(psycoop::g_net));
    psycoop::g_hud.render_if_available();

    if (real_swap) {
        real_swap();
    }
}

#endif // __linux__
