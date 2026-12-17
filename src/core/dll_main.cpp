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
#include "core/config.h"
#include "mods/character_registry.h"
#include "net/network_manager.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

namespace psycoop {

namespace {

HMODULE g_real_dinput8 = nullptr;
std::atomic<bool> g_running{false};
std::thread g_worker_thread;

// Phase 1 Windows x86 EngineAdapter (targets Windows Steam/GOG Psychonauts.exe
// natively on Windows and under CrossOver/Whisky/Wine on macOS & Proton on Linux).
class Win32Adapter final : public EngineAdapter {
public:
    bool initialize() override {
        OutputDebugStringA("[psycoopdx] Win32Adapter initialized (Windows / macOS Wine / Proton)\n");
        return true;
    }

    void shutdown() override {
        OutputDebugStringA("[psycoopdx] Win32Adapter shutting down\n");
    }

    std::string get_current_level_code() const override {
        // TODO(M2-Win32): Wire Steam/GOG Psychonauts.exe EScriptVM Lua 4.0 bridge
        return level_code_;
    }

    PlayerState read_local_player_state() const override {
        return local_state_;
    }

    void ensure_remote_puppet(std::uint8_t /*global_index*/, CharacterId /*character*/) override {}
    void update_remote_puppet(std::uint8_t /*global_index*/, const PlayerState& /*state*/) override {}
    void despawn_remote_puppet(std::uint8_t /*global_index*/) override {}
    void apply_saved_progression(const SavedProgression& /*progression*/) override {}
    bool execute_game_lua(const std::string& /*lua_chunk*/) override { return false; }

private:
    std::string level_code_;
    PlayerState local_state_{};
};

void worker_loop() {
    Win32Adapter adapter;
    CoopNetworkManager net;
    adapter.initialize();

    const CoopConfig cfg = load_coop_config("psycoopdx.ini");
    if (auto cdef = CharacterRegistry::find_by_short_name(cfg.character)) {
        net.set_local_character(cdef->id, nullptr);
    }

    if (cfg.mode == "host") {
        net.start_host(cfg.port, cfg.player_name);
    } else if (cfg.mode == "client") {
        net.start_client(cfg.host_ip, cfg.port, cfg.player_name);
    }

    auto last = std::chrono::steady_clock::now();
    while (g_running.load()) {
        const auto now = std::chrono::steady_clock::now();
        const float dt = std::chrono::duration<float>(now - last).count();
        last = now;

        net.tick(adapter, dt);
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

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
