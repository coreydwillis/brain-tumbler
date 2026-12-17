#ifdef __linux__

#include "adapter/engine_adapter.h"

#include <cstdio>
#include <dlfcn.h>

namespace psycoop {

// Phase 1 Native Linux EngineAdapter for GOG / Steam 32-bit ELF Psychonauts.
// The native Linux binary (icculus port) is unstripped and dynamically linked
// against libSDL-1.2.so.0 + OpenGL, allowing clean LD_PRELOAD hooking without
// fragile byte-pattern scanning.
class LinuxPreloadAdapter final : public EngineAdapter {
public:
    bool initialize() override {
        std::fprintf(stderr, "[psycoopdx] LinuxPreloadAdapter initialized (32-bit native ELF target)\n");
        return true;
    }

    void shutdown() override {
        std::fprintf(stderr, "[psycoopdx] LinuxPreloadAdapter shutting down\n");
    }

    std::string get_current_level_code() const override {
        // TODO(M1): Query active level code from EGameApp / Lua Global.level
        return "";
    }

    PlayerState read_local_player_state() const override {
        // TODO(M1): Read Global.player (Dart) transform, velocity, and anim state
        return PlayerState{};
    }

    void ensure_remote_puppet(std::uint8_t /*global_index*/, CharacterId /*character*/) override {
        // TODO(M1): Spawn remote puppet entity via Lua_SpawnScript / EEntity
    }

    void update_remote_puppet(std::uint8_t /*global_index*/, const PlayerState& /*state*/) override {
        // TODO(M1): Interpolate and call EEntity::SetPosition / SetVelocity / anim update
    }

    void despawn_remote_puppet(std::uint8_t /*global_index*/) override {
        // TODO(M1): Despawn puppet entity when peer leaves current level
    }

    void apply_saved_progression(const SavedProgression& /*progression*/) override {
        // TODO(M2): Merge progression deltas into Psychonauts Lua Saved table
    }

    bool execute_game_lua(const std::string& /*lua_chunk*/) override {
        // TODO(M1): Invoke unstripped lua_dostring(lua_State*, const char*) on game thread
        return false;
    }
};

static LinuxPreloadAdapter g_adapter;
static bool g_initialized = false;

} // namespace psycoop

// Intercept SDL 1.2 frame presentation to drive our per-frame tick & ImGui OpenGL overlay
extern "C" void SDL_GL_SwapBuffers(void) {
    using SwapFn = void (*)(void);
    static SwapFn real_swap = reinterpret_cast<SwapFn>(dlsym(RTLD_NEXT, "SDL_GL_SwapBuffers"));

    if (!psycoop::g_initialized) {
        psycoop::g_initialized = psycoop::g_adapter.initialize();
    }

    // TODO(M1): Poll ENet packets, update remote puppets, render ImGui OpenGL overlay

    if (real_swap) {
        real_swap();
    }
}

#endif // __linux__
