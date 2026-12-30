#pragma once

#include "adapter/engine_adapter.h"
#include "adapter/lua_bridge_script.h"
#include "mods/character_registry.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace psycoop {

// Phase 2 native integration hook table for DrDecki/psychonauts-decomp (#6).
// Allows linking brain_tumbler_core directly into a native 64-bit Linux, Apple Silicon macOS,
// or 64-bit Windows build of Psychonauts with zero runtime injection (no LD_PRELOAD,
// DYLD_INSERT_LIBRARIES, or dinput8.dll proxy).
struct DecompEngineHooks {
    using GetLuaStateFn = void* (*)(void* user_data);
    using SetRequirePreloadFn = void (*)(void* user_data, bool required);
    using IsInCutsceneFn = bool (*)(void* user_data);
    using OnHudMessageFn = void (*)(void* user_data, const char* message);

    // Lua 4.0 C API callbacks matching Psychonauts' embedded Lua 4.0 runtime
    using LuaDoStringFn = int (*)(void* L, const char* str);
    using LuaGetGlobalFn = void (*)(void* L, const char* name);
    using LuaGetTopFn = int (*)(void* L);
    using LuaSetTopFn = void (*)(void* L, int idx);
    using LuaToNumberFn = float (*)(void* L, int idx);
    using LuaToStringFn = const char* (*)(void* L, int idx);
    using LuaTypeFn = int (*)(void* L, int idx);

    void* user_data = nullptr;
    GetLuaStateFn get_global_lua_state = nullptr;
    SetRequirePreloadFn set_require_preload = nullptr;
    IsInCutsceneFn is_in_cutscene = nullptr;
    OnHudMessageFn on_hud_message = nullptr;
    // Optional sink for multiplayer log messages in a native engine integration.
    OnHudMessageFn on_log_message = nullptr;

    LuaDoStringFn lua_dostring = nullptr;
    LuaGetGlobalFn lua_getglobal = nullptr;
    LuaGetTopFn lua_gettop = nullptr;
    LuaSetTopFn lua_settop = nullptr;
    LuaToNumberFn lua_tonumber = nullptr;
    LuaToStringFn lua_tostring = nullptr;
    LuaTypeFn lua_type = nullptr;
    // Optional runtime input bindings for modes that temporarily remap Attack.
    int (*get_input_binding)(void*, int, int) = nullptr;
    bool (*set_input_binding)(void*, int, int, int) = nullptr;

    bool is_complete() const {
        return get_global_lua_state != nullptr &&
               lua_dostring != nullptr &&
               lua_getglobal != nullptr &&
               lua_gettop != nullptr &&
               lua_settop != nullptr &&
               lua_tonumber != nullptr &&
               lua_tostring != nullptr &&
               lua_type != nullptr;
    }
};

// Phase 2 EngineAdapter for native source-port / decomp builds (64-bit clean).
// Reuses the exact shared Lua 4.0 bridge (`kSharedLuaHelperChunks`) so all 12 gamemodes,
// 45 playable characters, co-op sync, Chaos Mutators, and Lobby Voting work out of the box.
class DecompEngineAdapter final : public EngineAdapter {
public:
    int get_input_binding(int action, int slot) const override {
        return hooks_.get_input_binding ? hooks_.get_input_binding(hooks_.user_data, action, slot) : -1;
    }
    bool set_input_binding(int action, int input, int slot) override {
        return hooks_.set_input_binding && hooks_.set_input_binding(hooks_.user_data, action, input, slot);
    }

    explicit DecompEngineAdapter(DecompEngineHooks hooks = {}) : hooks_(hooks) {}

    void set_hooks(const DecompEngineHooks& hooks) {
        hooks_ = hooks;
        if (initialized_) {
            initialized_ = hooks_.is_complete();
        }
    }
    const DecompEngineHooks& hooks() const { return hooks_; }

    bool initialize() override {
        initialized_ = hooks_.is_complete();
        return initialized_;
    }

    void shutdown() override {
        initialized_ = false;
    }

    bool is_lua_ready() const override {
        return initialized_ && active_lua_state() != nullptr;
    }

    std::string get_current_level_code() const override {
        void* L = active_lua_state();
        if (!L) return {};
        ensure_helpers(L);
        do_string(L, "__psycoop_poll_local()");
        return read_global_string(L, "__psycoop_level");
    }

    std::string get_next_level_code() const override {
        void* L = active_lua_state();
        return L ? read_global_string(L, "__psycoop_next_level") : std::string{};
    }

    PlayerState read_local_player_state() const override {
        PlayerState state{};
        void* L = active_lua_state();
        if (!L) return state;
        ensure_helpers(L);
        state.position.x = read_global_float(L, "__psycoop_px");
        state.position.y = read_global_float(L, "__psycoop_py");
        state.position.z = read_global_float(L, "__psycoop_pz");
        state.rotation_deg.x = read_global_float(L, "__psycoop_rx");
        state.rotation_deg.y = read_global_float(L, "__psycoop_ry");
        state.rotation_deg.z = read_global_float(L, "__psycoop_rz");
        state.radar_camera_forward.x = read_global_float(L, "__psycoop_radar_fx");
        state.radar_camera_forward.z = read_global_float(L, "__psycoop_radar_fz");
        state.radar_camera_right.x = read_global_float(L, "__psycoop_radar_rx");
        state.radar_camera_right.z = read_global_float(L, "__psycoop_radar_rz");
        state.anim_name = read_global_string(L, "__psycoop_anim");
        state.active_psi_power = clamp_u32(read_global_float(L, "__psycoop_fx_flags"));
        state.health = clamp_u16(read_global_float(L, "__psycoop_hp"));
        state.in_cutscene = hooks_.is_in_cutscene
                                ? hooks_.is_in_cutscene(hooks_.user_data)
                                : (read_global_float(L, "__psycoop_in_cutscene") == 1.0f);
        return state;
    }

    bool ensure_remote_puppet(std::uint8_t global_index, CharacterId character) override {
        void* L = active_lua_state();
        if (!L) return false;
        ensure_helpers(L);
        const auto& def = CharacterRegistry::find_by_id(character);
        do_string(L, format_ensure_puppet_lua(global_index, def).c_str());
        return read_global_float(L, "__psycoop_puppet_ready") == 1.0f;
    }

    void set_remote_puppet_name(std::uint8_t global_index, const std::string& display_name) override {
        if (global_index < kMaxPlayers) {
            cached_names_[global_index] = display_name;
        }
        void* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        const std::string cmd = "__psycoop_set_puppet_name(" + std::to_string(global_index) + ", '" +
                                escape_lua_single_quoted_str(display_name) + "')";
        do_string(L, cmd.c_str());
    }

    void update_remote_puppet(std::uint8_t global_index, const PlayerState& state) override {
        void* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        const std::string anim = normalize_raz_anim_path(state.anim_name);
        char prefix[256];
        std::snprintf(prefix, sizeof(prefix),
                      "__psycoop_update_puppet(%u, %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, '",
                      static_cast<unsigned>(global_index),
                      sanitize_net_float(state.position.x),
                      sanitize_net_float(state.position.y),
                      sanitize_net_float(state.position.z),
                      sanitize_net_float(state.rotation_deg.x),
                      sanitize_net_float(state.rotation_deg.y),
                      sanitize_net_float(state.rotation_deg.z));
        const std::string cmd = std::string(prefix) + anim + "', " +
                                std::to_string(static_cast<unsigned>(state.active_psi_power)) + ")";
        do_string(L, cmd.c_str());
        if (read_global_float(L, "__psycoop_puppet_missing") == 1.0f) {
            if (ensure_remote_puppet(global_index, state.character)) {
                if (global_index < kMaxPlayers && !cached_names_[global_index].empty()) {
                    set_remote_puppet_name(global_index, cached_names_[global_index]);
                }
                do_string(L, cmd.c_str());
            }
        }
    }

    void despawn_remote_puppet(std::uint8_t global_index) override {
        void* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        char cmd[96];
        std::snprintf(cmd, sizeof(cmd), "__psycoop_despawn_puppet(%u)", static_cast<unsigned>(global_index));
        do_string(L, cmd);
    }

    SavedProgression read_local_saved_progression() const override {
        SavedProgression prog{};
        void* L = active_lua_state();
        if (!L) return prog;
        ensure_helpers(L);
        prog.psi_rank = clamp_u16(read_global_float(L, "__psycoop_rank"));
        prog.unlocked_powers = clamp_u32(read_global_float(L, "__psycoop_powers"));
        return prog;
    }

    Purse read_purse() const override {
        Purse purse{};
        void* L = active_lua_state();
        if (!L) return purse;
        ensure_helpers(L);
        for (std::size_t i = 0; i < purse.count.size(); ++i) {
            purse.count[i] = purse_count(read_global_float(L, kPurseGlobals[i]));
        }
        purse.placed = read_global_float(L, "__psycoop_purse_placed") == 1.0f;
        return purse;
    }

    void apply_saved_progression(const SavedProgression& progression) override {
        void* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        std::ostringstream oss;
        oss << "if Global and Global.player and Global.player.stats then "
            << "local st = Global.player.stats "
            << "if st.rank and st.rank < " << progression.psi_rank << " then st.rank = " << progression.psi_rank << " end "
            << "end ";
        if (progression.unlocked_powers != kPsiNone) {
            oss << "if __psycoop_begin_silent_tutorial_window then __psycoop_begin_silent_tutorial_window(90) end ";
            for (int bit = 0; bit < 8; ++bit) {
                if (progression.unlocked_powers & (1u << bit)) {
                    oss << "if EnablePower then EnablePower(" << bit << ", 0) end ";
                }
            }
            if ((progression.unlocked_powers & kPsiAll) == kPsiAll) {
                oss << "if Global and Global.player and Global.player.stats then "
                    << "local st = Global.player.stats "
                    << "if st.psiBlastAmmo and st.psiBlastAmmo < 30 then st.psiBlastAmmo = 30 end "
                    << "if st.confusionAmmo and st.confusionAmmo < 10 then st.confusionAmmo = 10 end "
                    << "end ";
            }
        }
        do_string(L, oss.str().c_str());
    }

    void warp_to_level(const std::string& level_code) override {
        void* L = active_lua_state();
        if (!L || !is_valid_level_code(level_code)) return;
        ensure_helpers(L);
        const std::string cmd = "__psycoop_warp_to_level('" + escape_lua_single_quoted_str(level_code, 16) + "')";
        do_string(L, cmd.c_str());
    }

    void teleport_local_player(const Vec3& pos) override {
        void* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        char cmd[128];
        std::snprintf(cmd, sizeof(cmd), "__psycoop_teleport_local(%.3f, %.3f, %.3f)",
                      sanitize_net_float(pos.x), sanitize_net_float(pos.y), sanitize_net_float(pos.z));
        do_string(L, cmd);
    }

    bool set_local_character(CharacterId character) override {
        void* L = active_lua_state();
        if (!L) return false;
        ensure_helpers(L);
        const auto& def = CharacterRegistry::find_by_id(character);
        do_string(L, format_set_local_char_lua(def).c_str());
        return read_global_float(L, "__psycoop_local_char_applied") == 1.0f;
    }

    void write_hud_log(const std::string& message) override {
        if (hooks_.on_log_message) hooks_.on_log_message(hooks_.user_data, message.c_str());
        else std::fprintf(stderr, "%s\n", message.c_str());
    }

    void show_hud_message(const std::string& message) override {
        write_hud_log(message);
        if (hooks_.on_hud_message) {
            hooks_.on_hud_message(hooks_.user_data, without_log_tag(message).c_str());
        }
        void* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        const std::string cmd = "__psycoop_hud_msg('" + escape_lua_single_quoted_str(without_log_tag(message)) + "')";
        do_string(L, cmd.c_str());
    }

    void set_cutscenes_enabled(bool enabled) override {
        keep_cutscenes_ = enabled;
        void* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        do_string(L, enabled ? "__psycoop_keep_cutscenes = 1" : "__psycoop_keep_cutscenes = 0");
    }

    std::vector<std::string> drain_local_collected_entities() override {
        void* L = active_lua_state();
        if (!L) return {};
        ensure_helpers(L);
        const std::string csv = read_global_string(L, "__psycoop_collected_csv");
        if (csv.empty()) return {};
        do_string(L, "__psycoop_collected_csv = ''");
        return split_pipe_delimited(csv);
    }

    void mark_remote_entity_collected(const std::string& entity_name) override {
        void* L = active_lua_state();
        if (!L || entity_name.empty()) return;
        ensure_helpers(L);
        const std::string cmd = "__psycoop_mark_collected('" + escape_lua_single_quoted_str(entity_name) + "')";
        do_string(L, cmd.c_str());
    }

    std::vector<WorldEvent> drain_local_world_events() override {
        void* L = active_lua_state();
        if (!L) return {};
        ensure_helpers(L);
        const std::string wire = read_global_string(L, "__psycoop_world_events_csv");
        if (wire.empty()) return {};
        do_string(L, "__psycoop_world_events_csv = ''");
        return parse_world_events_wire(wire);
    }

    void apply_remote_world_event(const WorldEvent& ev) override {
        void* L = active_lua_state();
        if (!L || ev.key.empty()) return;
        ensure_helpers(L);
        const std::string cmd = format_apply_world_event_lua(ev);
        do_string(L, cmd.c_str());
    }

    void stage_story(const std::vector<WorldEvent>& story) override {
        void* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        do_string(L, "__psycoop_staged_story = {} __psycoop_staged_count = 0");
        for (const auto& ev : story) do_string(L, format_stage_story_lua(ev).c_str());
    }

    std::vector<NpcSyncEntry> read_local_npc_states() override {
        void* L = active_lua_state();
        if (!L) return {};
        ensure_helpers(L);
        do_string(L, "__psycoop_poll_npcs()");
        const std::string wire = read_global_string(L, "__psycoop_npc_states_csv");
        if (wire.empty()) return {};
        do_string(L, "__psycoop_npc_states_csv = ''");
        return parse_npc_states_wire(wire);
    }

    void apply_remote_npc_states(const std::vector<NpcSyncEntry>& npcs) override {
        void* L = active_lua_state();
        if (!L || npcs.empty()) return;
        ensure_helpers(L);
        for (const auto& e : npcs) {
            const std::string cmd = format_apply_npc_state_lua(e);
            do_string(L, cmd.c_str());
        }
    }

    void set_local_controls_paused(bool paused) override {
        void* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        do_string(L, paused ? "__psycoop_set_controls_paused(1)" : "__psycoop_set_controls_paused(0)");
    }

    bool is_in_hub_portal() const override {
        void* L = active_lua_state();
        if (!L) return false;
        return read_global_float(L, "__psycoop_in_hub_portal") == 1.0f;
    }

    int read_script_number(const char* name) const override {
        void* L = active_lua_state();
        if (!L || read_global_float(L, "__psycoop_helpers_loaded") != 1.0f) return 0;
        return static_cast<int>(read_global_float(L, name));
    }

    int nearby_world_portal_slot() const override {
        void* L = active_lua_state();
        if (!L || read_global_float(L, "__psycoop_helpers_loaded") != 1.0f) return -1;
        return static_cast<int>(read_global_float(L, "__psycoop_near_portal_slot"));
    }

    std::string read_last_hit_by() const override {
        void* L = active_lua_state();
        if (!L) return {};
        return read_global_string(L, "__psycoop_hit_by");
    }

    std::string read_active_boss_status() const override {
        void* L = active_lua_state();
        if (!L) return {};
        return read_global_string(L, "__psycoop_boss_hud_info");
    }

    std::string read_highest_collectible() const override {
        void* L = active_lua_state();
        if (!L) return {};
        ensure_helpers(L);
        do_string(L, "if __psycoop_scan_heights then __psycoop_scan_heights() end");
        return read_global_string(L, "__psycoop_highest_item");
    }

    std::string read_koth_map_spots() const override {
        void* L = active_lua_state();
        if (!L) return {};
        ensure_helpers(L);
        std::string csv = read_global_string(L, "__psycoop_koth_spots_csv");
        if (csv.empty()) {
            do_string(L, "if __psycoop_scan_koth_spots then __psycoop_scan_koth_spots(1) end");
            csv = read_global_string(L, "__psycoop_koth_spots_csv");
        }
        return csv;
    }

    bool is_in_cutscene() const override {
        if (hooks_.is_in_cutscene) {
            return hooks_.is_in_cutscene(hooks_.user_data);
        }
        void* L = active_lua_state();
        if (!L) return false;
        return read_global_float(L, "__psycoop_in_cutscene") == 1.0f;
    }

    void set_remote_puppet_seeker(std::uint8_t global_index, bool is_seeker) override {
        set_remote_puppet_role(global_index, is_seeker ? RemotePuppetRole::Seeker : RemotePuppetRole::None);
    }

    void set_remote_puppet_role(std::uint8_t global_index, RemotePuppetRole role) override {
        void* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        char cmd[96];
        std::snprintf(cmd, sizeof(cmd), "__psycoop_set_puppet_seeker(%u, %d)",
                      static_cast<unsigned>(global_index), static_cast<int>(role));
        do_string(L, cmd);
    }

    bool execute_game_lua(const std::string& lua_chunk) override {
        void* L = active_lua_state();
        if (!L) return false;
        ensure_helpers(L);
        return do_string(L, lua_chunk.c_str()) == 0;
    }

private:
    static constexpr int kLuaTNumber = 2;
    static constexpr int kLuaTString = 3;

    static std::uint16_t clamp_u16(float v) {
        if (!std::isfinite(v) || v <= 0.0f) return 0u;
        if (v >= 65535.0f) return 65535u;
        return static_cast<std::uint16_t>(v);
    }

    static std::uint32_t clamp_u32(float v) {
        if (!std::isfinite(v) || v <= 0.0f) return 0u;
        if (v >= 4294967040.0f) return 0xFFFFFFFFu;
        return static_cast<std::uint32_t>(v);
    }

    void* active_lua_state() const {
        if (!initialized_ || !hooks_.is_complete()) return nullptr;
        return hooks_.get_global_lua_state(hooks_.user_data);
    }

    int do_string(void* L, const char* str) const {
        return (L && hooks_.lua_dostring) ? hooks_.lua_dostring(L, str) : -1;
    }

    void ensure_helpers(void* L) const {
        if (hooks_.set_require_preload) {
            hooks_.set_require_preload(hooks_.user_data, false);
        }
        if (read_global_float(L, "__psycoop_helpers_loaded") != 1.0f) {
            for (const char* chunk : kSharedLuaHelperChunks) {
                do_string(L, chunk);
            }
            do_string(L, keep_cutscenes_ ? "__psycoop_keep_cutscenes = 1" : "__psycoop_keep_cutscenes = 0");
        }
    }

    float read_global_float(void* L, const char* name) const {
        const int top = hooks_.lua_gettop(L);
        hooks_.lua_getglobal(L, name);
        float result = 0.0f;
        if (hooks_.lua_type(L, -1) == kLuaTNumber) {
            result = hooks_.lua_tonumber(L, -1);
        }
        hooks_.lua_settop(L, top);
        return result;
    }

    std::string read_global_string(void* L, const char* name) const {
        const int top = hooks_.lua_gettop(L);
        hooks_.lua_getglobal(L, name);
        std::string result;
        if (hooks_.lua_type(L, -1) == kLuaTString) {
            if (const char* s = hooks_.lua_tostring(L, -1)) {
                result = s;
            }
        }
        hooks_.lua_settop(L, top);
        return result;
    }

    DecompEngineHooks hooks_{};
    bool initialized_ = false;
    bool keep_cutscenes_ = false;
    std::array<std::string, kMaxPlayers> cached_names_{};
};

} // namespace psycoop
