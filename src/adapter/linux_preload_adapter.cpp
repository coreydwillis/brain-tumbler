#ifdef __linux__

#include "adapter/engine_adapter.h"
#include "net/network_manager.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <sstream>
#include <string>

namespace psycoop {

namespace {

// Opaque engine handles from native GOG/Steam 32-bit Linux Psychonauts ELF (ET_EXEC, non-PIE)
struct EScriptVM;
struct lua_State;

// Verified fixed virtual addresses from unstripped GOG Linux 2.0.0.4 (32-bit i386)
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

constexpr int kLuaTNumber = 3;
constexpr int kLuaTString = 4;

// Lua 4.0 helper bootstrap injected into the game VM (no Lua 5.x syntax!)
constexpr const char* kLuaHelperBootstrap = R"lua(
if not __psycoop_helpers_loaded then
    __psycoop_helpers_loaded = 1
    __psycoop_puppets = {}
    __psycoop_level = ""
    __psycoop_px = 0
    __psycoop_py = 0
    __psycoop_pz = 0
    __psycoop_rx = 0
    __psycoop_ry = 0
    __psycoop_rz = 0
    __psycoop_hp = 100

    function __psycoop_poll_local()
        if Global and Global.level and Global.level.Name then
            __psycoop_level = Global.level.Name
        elseif GetCurrentLevelName then
            __psycoop_level = GetCurrentLevelName() or ""
        end
        if Global and Global.player then
            local p = Global.player
            if p.getPosition then
                local x, y, z = p:getPosition()
                if x then __psycoop_px, __psycoop_py, __psycoop_pz = x, y, z end
            end
            if p.getOrientation then
                local rx, ry, rz = p:getOrientation()
                if rx then __psycoop_rx, __psycoop_ry, __psycoop_rz = rx, ry, rz end
            end
            if p.stats and p.stats.psiHealth then
                __psycoop_hp = p.stats.psiHealth
            end
        end
    end

    function __psycoop_ensure_puppet(id)
        if __psycoop_puppets[id] then return end
        if SpawnScript then
            local puppet = SpawnScript('Global.Characters.Dart', 'PsyCoopPuppet_' .. id)
            if puppet then
                __psycoop_puppets[id] = puppet
            end
        end
    end

    function __psycoop_update_puppet(id, x, y, z, rx, ry, rz)
        local puppet = __psycoop_puppets[id]
        if not puppet then return end
        if puppet.setPosition then puppet:setPosition(x, y, z) end
        if puppet.setOrientation then puppet:setOrientation(rx, ry, rz) end
    end

    function __psycoop_despawn_puppet(id)
        local puppet = __psycoop_puppets[id]
        if puppet and puppet.killSelf then
            puppet:killSelf()
        end
        __psycoop_puppets[id] = nil
    end
end
)lua";

} // namespace

class LinuxPreloadAdapter final : public EngineAdapter {
public:
    bool initialize() override {
        std::fprintf(stderr, "[psycoopdx] LinuxPreloadAdapter initialized (32-bit GOG/Steam ELF)\n");
        return true;
    }

    void shutdown() override {
        std::fprintf(stderr, "[psycoopdx] LinuxPreloadAdapter shutting down\n");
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
        state.health = static_cast<std::uint16_t>(read_global_float(L, "__psycoop_hp"));

        if (EScriptVM* vm = active_script_vm()) {
            auto in_cutscene = reinterpret_cast<InCutsceneFn>(gog_linux_addr::kInCutscene);
            state.in_cutscene = in_cutscene(vm);
        }
        return state;
    }

    void ensure_remote_puppet(std::uint8_t global_index, CharacterId /*character*/) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        char cmd[96];
        std::snprintf(cmd, sizeof(cmd), "__psycoop_ensure_puppet(%u)", static_cast<unsigned>(global_index));
        do_string(L, cmd);
    }

    void update_remote_puppet(std::uint8_t global_index, const PlayerState& state) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        char cmd[256];
        std::snprintf(cmd, sizeof(cmd),
                      "__psycoop_update_puppet(%u, %.3f, %.3f, %.3f, %.3f, %.3f, %.3f)",
                      static_cast<unsigned>(global_index),
                      state.position.x, state.position.y, state.position.z,
                      state.rotation_deg.x, state.rotation_deg.y, state.rotation_deg.z);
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

    void apply_saved_progression(const SavedProgression& progression) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        std::ostringstream oss;
        oss << "if Global and Global.player and Global.player.stats then "
            << "if Global.player.stats.rank and Global.player.stats.rank < " << progression.psi_rank
            << " then Global.player.stats.rank = " << progression.psi_rank << " end "
            << "end";
        do_string(L, oss.str().c_str());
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

    static void ensure_helpers(lua_State* L) {
        do_string(L, kLuaHelperBootstrap);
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

static void init_from_env() {
    g_adapter.initialize();
    g_last_frame = std::chrono::steady_clock::now();

    const char* mode = std::getenv("PSYCOOP_MODE");
    const char* host = std::getenv("PSYCOOP_HOST");
    const char* port_str = std::getenv("PSYCOOP_PORT");
    const char* name = std::getenv("PSYCOOP_NAME");

    const std::uint16_t port = port_str ? static_cast<std::uint16_t>(std::atoi(port_str)) : 27777;
    const std::string display_name = name ? name : "Raz";

    if (mode && std::strcmp(mode, "host") == 0) {
        if (g_net.start_host(port, display_name)) {
            std::fprintf(stderr, "[psycoopdx] Hosting lobby on UDP port %u as '%s'\n",
                         static_cast<unsigned>(port), display_name.c_str());
        }
    } else if (mode && std::strcmp(mode, "client") == 0) {
        const std::string host_ip = host ? host : "127.0.0.1";
        if (g_net.start_client(host_ip, port, display_name)) {
            std::fprintf(stderr, "[psycoopdx] Connecting to %s:%u as '%s'\n",
                         host_ip.c_str(), static_cast<unsigned>(port), display_name.c_str());
        }
    } else {
        std::fprintf(stderr, "[psycoopdx] Loaded in standby mode (set PSYCOOP_MODE=host|client)\n");
    }
}

} // namespace psycoop

extern "C" void SDL_GL_SwapBuffers(void) {
    using SwapFn = void (*)(void);
    static SwapFn real_swap = reinterpret_cast<SwapFn>(dlsym(RTLD_NEXT, "SDL_GL_SwapBuffers"));

    if (!psycoop::g_initialized) {
        psycoop::g_initialized = true;
        psycoop::init_from_env();
    }

    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float>(now - psycoop::g_last_frame).count();
    psycoop::g_last_frame = now;

    psycoop::g_net.tick(psycoop::g_adapter, dt);

    if (real_swap) {
        real_swap();
    }
}

#endif // __linux__
