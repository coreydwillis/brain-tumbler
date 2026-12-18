#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>

#include "adapter/engine_adapter.h"
#include "adapter/win32_scanner.h"
#include "core/config.h"
#include "mods/character_registry.h"
#include "net/network_manager.h"
#include "ui/win32_hud_overlay.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

namespace psycoop {

namespace {

struct EScriptVM;
struct lua_State;

using LuaDoStringFn  = int (__cdecl*)(lua_State*, const char*);
using LuaGetGlobalFn = void (__cdecl*)(lua_State*, const char*);
using LuaGetTopFn    = int (__cdecl*)(lua_State*);
using LuaSetTopFn    = void (__cdecl*)(lua_State*, int);
using LuaToNumberFn  = float (__cdecl*)(lua_State*, int);
using LuaToStringFn  = const char* (__cdecl*)(lua_State*, int);
using LuaTypeFn      = int (__cdecl*)(lua_State*, int);

// Lua 4.0 type constants: LUA_TNIL=0, LUA_TUSERDATA=1, LUA_TNUMBER=2, LUA_TSTRING=3, LUA_TTABLE=4, LUA_TFUNCTION=5
constexpr int kLuaTNumber = 2;
constexpr int kLuaTString = 3;

HMODULE g_self_module = nullptr;

std::string resolve_module_dir() {
    char path[MAX_PATH] = {};
    DWORD len = GetModuleFileNameA(g_self_module, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return {};
    }
    std::string full(path, len);
    const std::size_t slash = full.find_last_of("\\/");
    return (slash == std::string::npos) ? std::string{} : full.substr(0, slash + 1);
}

std::string resolve_win_path(const char* filename) {
    const std::string dir = resolve_module_dir();
    return dir.empty() ? std::string(filename) : (dir + filename);
}

void write_win_log(const std::string& msg) {
    OutputDebugStringA((msg + "\n").c_str());
    std::ofstream out(resolve_win_path("psycoopdx.log"), std::ios::app);
    if (out.is_open()) {
        out << msg << "\n";
    }
}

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

HMODULE g_real_dinput8 = nullptr;
std::atomic<bool> g_running{false};
std::thread g_worker_thread;
Win32HudOverlay g_win_hud;

std::string build_win_status_line(const CoopNetworkManager& net) {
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

// Phase 1 Windows x86 EngineAdapter (targets Windows Steam/GOG Psychonauts.exe
// natively on Windows and under CrossOver/Whisky/Wine on macOS & Proton on Linux).
class Win32Adapter final : public EngineAdapter {
public:
    bool initialize() override {
        {
            std::ofstream clear(resolve_win_path("psycoopdx.log"), std::ios::trunc);
        }
        offsets_ = load_win32_offsets(resolve_win_path("psycoopdx.ini"));
        if (offsets_.is_complete()) {
            write_win_log("[psycoopdx] Win32Adapter initialized with Lua 4.0 VM bridge active");
        } else {
            write_win_log("[psycoopdx] Win32Adapter initialized (UDP netcode + 2D HUD active; configure [win32_offsets] for in-game Lua 4.0 bridge)");
        }
        return true;
    }

    void shutdown() override {
        write_win_log("[psycoopdx] Win32Adapter shutting down");
    }

    bool is_lua_ready() const override {
        const bool ready = active_lua_state() != nullptr;
        static bool logged_ready = false;
        if (ready && !logged_ready) {
            logged_ready = true;
            write_win_log("[psycoopdx] Lua VM is ready!");
        }
        return ready;
    }

    std::string get_current_level_code() const override {
        lua_State* L = active_lua_state();
        if (!L) return {};
        ensure_helpers(L);
        do_string(L, "__psycoop_poll_local()");
        const std::string lvl = read_global_string(L, "__psycoop_level");
        static std::string last_logged_lvl;
        if (lvl != last_logged_lvl) {
            last_logged_lvl = lvl;
            write_win_log("[psycoopdx] Observed level='" + lvl + "'");
        }
        return lvl;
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
        write_win_log("[psycoopdx] Warping to level " + level_code);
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
        write_win_log(message);
        g_win_hud.push_message(message);
        if (HWND hwnd = GetForegroundWindow()) {
            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            if (pid == GetCurrentProcessId()) {
                SetWindowTextA(hwnd, ("Psychonauts - " + message).c_str());
            }
        }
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
    lua_State* active_lua_state() const {
        if (!offsets_.is_complete()) return nullptr;
        auto** slot = reinterpret_cast<EScriptVM**>(offsets_.script_vm_singleton);
        if (!slot || !*slot) return nullptr;
        auto* state_ptr = reinterpret_cast<lua_State**>(
            reinterpret_cast<std::uintptr_t>(*slot) + offsets_.lua_state_member_offset);
        return state_ptr ? *state_ptr : nullptr;
    }

    int do_string(lua_State* L, const char* code) const {
        auto fn = reinterpret_cast<LuaDoStringFn>(offsets_.lua_dostring);
        return fn(L, code);
    }

    void ensure_helpers(lua_State* L) const {
        if (read_global_float(L, "__psycoop_helpers_loaded") != 1.0f) {
            do_string(L, kLuaHelperBootstrap);
        }
    }

    float read_global_float(lua_State* L, const char* name) const {
        auto get_top = reinterpret_cast<LuaGetTopFn>(offsets_.lua_gettop);
        auto set_top = reinterpret_cast<LuaSetTopFn>(offsets_.lua_settop);
        auto get_global = reinterpret_cast<LuaGetGlobalFn>(offsets_.lua_getglobal);
        auto lua_type = reinterpret_cast<LuaTypeFn>(offsets_.lua_type);
        auto to_number = reinterpret_cast<LuaToNumberFn>(offsets_.lua_tonumber);

        const int top = get_top(L);
        get_global(L, name);
        float result = 0.0f;
        if (lua_type(L, -1) == kLuaTNumber) {
            result = to_number(L, -1);
        }
        set_top(L, top);
        return result;
    }

    std::string read_global_string(lua_State* L, const char* name) const {
        auto get_top = reinterpret_cast<LuaGetTopFn>(offsets_.lua_gettop);
        auto set_top = reinterpret_cast<LuaSetTopFn>(offsets_.lua_settop);
        auto get_global = reinterpret_cast<LuaGetGlobalFn>(offsets_.lua_getglobal);
        auto lua_type = reinterpret_cast<LuaTypeFn>(offsets_.lua_type);
        auto to_string = reinterpret_cast<LuaToStringFn>(offsets_.lua_tostring);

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

    Win32LuaOffsets offsets_{};
};

void worker_loop() {
    Win32Adapter adapter;
    CoopNetworkManager net;
    adapter.initialize();

    const CoopConfig cfg = load_coop_config(resolve_win_path("psycoopdx.ini"));
    net.configure_world_entry(cfg.skip_intro, cfg.keep_cutscenes, cfg.start_level);
    net.set_gamemode(cfg.gamemode);
    if (auto cdef = CharacterRegistry::find_by_short_name(cfg.character)) {
        net.set_local_character(cdef->id, nullptr);
    }

    if (cfg.mode == "host") {
        if (net.start_host(cfg.port, cfg.player_name)) {
            adapter.show_hud_message("[psycoopdx] Hosting lobby on UDP " + std::to_string(cfg.port) + " as " + cfg.player_name);
        }
    } else if (cfg.mode == "client") {
        if (net.start_client(cfg.host_ip, cfg.port, cfg.player_name)) {
            adapter.show_hud_message("[psycoopdx] Connecting to " + cfg.host_ip + ":" + std::to_string(cfg.port) + " as " + cfg.player_name);
        }
    } else {
        const std::string msg = "[psycoopdx] Standby mode (edit psycoopdx.ini to set mode = host or client)";
        write_win_log(msg);
        g_win_hud.push_message(msg);
    }

    auto last = std::chrono::steady_clock::now();
    while (g_running.load()) {
        const auto now = std::chrono::steady_clock::now();
        const float dt = std::chrono::duration<float>(now - last).count();
        last = now;

        net.tick(adapter, dt);
        g_win_hud.set_status_line(build_win_status_line(net));
        g_win_hud.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

    g_win_hud.shutdown();
    net.stop();
    adapter.shutdown();
}

void ensure_real_dinput8() {
    if (g_real_dinput8) return;
    char sys_dir[MAX_PATH] = {};
    if (GetSystemDirectoryA(sys_dir, MAX_PATH) > 0) {
        std::string full_path = std::string(sys_dir) + "\\dinput8.dll";
        g_real_dinput8 = LoadLibraryA(full_path.c_str());
    }
}

} // namespace

} // namespace psycoop

extern "C" HRESULT WINAPI PsyCoop_DirectInput8Create(
    HINSTANCE hinst,
    DWORD dwVersion,
    REFIID riidltf,
    LPVOID* ppvOut,
    void* punkOuter) {
    psycoop::ensure_real_dinput8();
    if (!psycoop::g_real_dinput8) {
        return E_FAIL;
    }

    using DirectInput8CreateFn = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, void*);
    auto real_fn = reinterpret_cast<DirectInput8CreateFn>(
        GetProcAddress(psycoop::g_real_dinput8, "DirectInput8Create"));
    if (!real_fn) {
        return E_FAIL;
    }
    return real_fn(hinst, dwVersion, riidltf, ppvOut, punkOuter);
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID /*lpReserved*/) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        psycoop::g_self_module = hModule;
        psycoop::g_running.store(true);
        psycoop::g_worker_thread = std::thread(psycoop::worker_loop);
    } else if (ul_reason_for_call == DLL_PROCESS_DETACH) {
        psycoop::g_running.store(false);
        if (psycoop::g_worker_thread.joinable()) {
            psycoop::g_worker_thread.join();
        }
        if (psycoop::g_real_dinput8) {
            FreeLibrary(psycoop::g_real_dinput8);
            psycoop::g_real_dinput8 = nullptr;
        }
    }
    return TRUE;
}

#endif // _WIN32
