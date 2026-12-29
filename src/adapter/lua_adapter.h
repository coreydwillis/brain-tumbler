#pragma once

// Everything the multiplayer code asks of the game goes through the game's own Lua, with the helpers in
// lua_bridge_script.h. This holds the part that is the same wherever the game runs. What's left for each
// platform is running a script, reading a global and writing the log.
//
// Only Recomp uses it so far. The Windows, Linux and Mac adapters have copies of the same functions.

#include "adapter/engine_adapter.h"
#include "adapter/lua_bridge_script.h"
#include "mods/character_registry.h"
#include "sync/sync_types.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace psycoop {

// Which of the game's movies to leave out. See video_skip_filter.h.
struct MovieRules {
    std::atomic<bool> multiplayer{false};
    std::atomic<bool> skip_intro{false};
    std::atomic<bool> keep_cutscenes{true};
    std::atomic<bool> show_story_intro{false};
};

class LuaAdapter : public EngineAdapter {
public:
    MovieRules movies;

    bool is_lua_ready() const override {
        const bool ready = find_lua();
        if (ready && !logged_ready_) {
            logged_ready_ = true;
            log("[multiplayer] Lua VM is ready!");
        }
        return ready;
    }

    void begin_frame() { polled_this_frame_ = false; }

    std::string get_current_level_code() const override {
        if (polled_this_frame_) return cached_level_;
        if (!find_lua()) return {};
        ensure_helpers();
        run("__psycoop_poll_local()");
        cached_level_ = text("__psycoop_level");
        polled_this_frame_ = true;
        if (cached_level_ != logged_level_) {
            logged_level_ = cached_level_;
            log("[multiplayer] Observed level='" + cached_level_ + "'");
        }
        return cached_level_;
    }

    std::string get_next_level_code() const override { return find_lua() ? text("__psycoop_next_level") : std::string{}; }

    PlayerState read_local_player_state() const override {
        PlayerState state{};
        if (!find_lua()) return state;

        ensure_helpers();

        state.position.x = number("__psycoop_px");
        state.position.y = number("__psycoop_py");
        state.position.z = number("__psycoop_pz");
        state.rotation_deg.x = number("__psycoop_rx");
        state.rotation_deg.y = number("__psycoop_ry");
        state.rotation_deg.z = number("__psycoop_rz");
        state.radar_camera_forward.x = number("__psycoop_radar_fx");
        state.radar_camera_forward.z = number("__psycoop_radar_fz");
        state.radar_camera_right.x = number("__psycoop_radar_rx");
        state.radar_camera_right.z = number("__psycoop_radar_rz");
        state.anim_name = text("__psycoop_anim");
        const float fx_bits = number("__psycoop_fx_flags");
        state.active_psi_power = static_cast<std::uint32_t>(std::max(0.0f, fx_bits));
        const float hp = number("__psycoop_hp");
        state.health = static_cast<std::uint16_t>(std::clamp(hp, 0.0f, 65535.0f));
        state.in_cutscene = number("__psycoop_in_cutscene") == 1.0f;
        return state;
    }

    bool ensure_remote_puppet(std::uint8_t global_index, CharacterId character) override {
        if (!find_lua()) return false;
        ensure_helpers();
        const auto& def = CharacterRegistry::find_by_id(character);
        run(format_ensure_puppet_lua(global_index, def).c_str());
        return number("__psycoop_puppet_ready") == 1.0f;
    }

    void set_remote_puppet_name(std::uint8_t global_index, const std::string& display_name) override {
        if (global_index < kMaxPlayers) {
            cached_names_[global_index] = display_name;
        }
        if (!find_lua()) return;
        ensure_helpers();
        const std::string cmd = "__psycoop_set_puppet_name(" + std::to_string(global_index) + ", '" + escape_lua_single_quoted_str(display_name) + "')";
        run(cmd.c_str());
    }

    void update_remote_puppet(std::uint8_t global_index, const PlayerState& state) override {
        if (!find_lua()) return;
        ensure_helpers();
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
        run(cmd.c_str());
        if (number("__psycoop_puppet_missing") == 1.0f) {
            if (ensure_remote_puppet(global_index, state.character)) {
                if (global_index < kMaxPlayers && !cached_names_[global_index].empty()) {
                    set_remote_puppet_name(global_index, cached_names_[global_index]);
                }
                run(cmd.c_str());
            }
        }
    }

    void despawn_remote_puppet(std::uint8_t global_index) override {
        if (!find_lua()) return;
        ensure_helpers();
        char cmd[96];
        std::snprintf(cmd, sizeof(cmd), "__psycoop_despawn_puppet(%u)", static_cast<unsigned>(global_index));
        run(cmd);
    }

    SavedProgression read_local_saved_progression() const override {
        SavedProgression prog{};
        if (!find_lua()) return prog;
        ensure_helpers();
        prog.psi_rank = static_cast<std::uint16_t>(number("__psycoop_rank"));
        prog.unlocked_powers = static_cast<std::uint32_t>(number("__psycoop_powers"));
        return prog;
    }

    Purse read_purse() const override {
        Purse purse{};
        if (!find_lua()) return purse;
        ensure_helpers();
        for (std::size_t i = 0; i < purse.count.size(); ++i) {
            purse.count[i] = purse_count(number(kPurseGlobals[i]));
        }
        purse.placed = number("__psycoop_purse_placed") == 1.0f;
        return purse;
    }

    void apply_saved_progression(const SavedProgression& progression) override {
        if (!find_lua()) return;
        ensure_helpers();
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
        run(oss.str().c_str());
    }

    void warp_to_level(const std::string& level_code) override {
        if (!find_lua() || !is_valid_level_code(level_code)) return;
        ensure_helpers();
        log("[multiplayer] Warping to level " + level_code);
        const std::string cmd = "__psycoop_warp_to_level('" + escape_lua_single_quoted_str(level_code, 16) + "')";
        run(cmd.c_str());
    }

    void teleport_local_player(const Vec3& pos) override {
        if (!find_lua()) return;
        ensure_helpers();
        char cmd[128];
        std::snprintf(cmd, sizeof(cmd), "__psycoop_teleport_local(%.3f, %.3f, %.3f)",
                      sanitize_net_float(pos.x), sanitize_net_float(pos.y), sanitize_net_float(pos.z));
        run(cmd);
    }

    bool set_local_character(CharacterId character) override {
        if (!find_lua()) return false;
        ensure_helpers();
        const auto& def = CharacterRegistry::find_by_id(character);
        run(format_set_local_char_lua(def).c_str());
        return number("__psycoop_local_char_applied") == 1.0f;
    }

    void write_hud_log(const std::string& message) override { log(message); }

    void show_hud_message(const std::string& message) override {
        log(message);
        show(without_log_tag(message));
        if (!find_lua()) return;
        ensure_helpers();
        const std::string cmd = "__psycoop_hud_msg('" + escape_lua_single_quoted_str(without_log_tag(message)) + "')";
        run(cmd.c_str());
    }

    void allow_story_movie() override { movies.show_story_intro = true; }

    void set_cutscenes_enabled(bool enabled) override {
        keep_cutscenes_ = enabled;
        movies.keep_cutscenes = enabled;
        if (!find_lua()) return;
        ensure_helpers();
        run(enabled ? "__psycoop_keep_cutscenes = 1" : "__psycoop_keep_cutscenes = 0");
    }

    std::vector<std::string> drain_local_collected_entities() override {
        if (!find_lua()) return {};
        ensure_helpers();
        const std::string csv = text("__psycoop_collected_csv");
        if (csv.empty()) return {};
        run("__psycoop_collected_csv = ''");
        return split_pipe_delimited(csv);
    }

    void mark_remote_entity_collected(const std::string& entity_name) override {
        if (!find_lua() || entity_name.empty()) return;
        ensure_helpers();
        const std::string cmd = "__psycoop_mark_collected('" + escape_lua_single_quoted_str(entity_name) + "')";
        run(cmd.c_str());
    }

    std::vector<WorldEvent> drain_local_world_events() override {
        if (!find_lua()) return {};
        ensure_helpers();
        const std::string wire = text("__psycoop_world_events_csv");
        if (wire.empty()) return {};
        run("__psycoop_world_events_csv = ''");
        return parse_world_events_wire(wire);
    }

    void apply_remote_world_event(const WorldEvent& ev) override {
        if (!find_lua() || ev.key.empty()) return;
        ensure_helpers();
        const std::string cmd = format_apply_world_event_lua(ev);
        run(cmd.c_str());
    }

    void stage_story(const std::vector<WorldEvent>& story) override {
        if (!find_lua()) return;
        ensure_helpers();
        run("__psycoop_staged_story = {} __psycoop_staged_count = 0");
        for (const auto& ev : story) run(format_stage_story_lua(ev).c_str());
    }

    std::vector<NpcSyncEntry> read_local_npc_states() override {
        if (!find_lua()) return {};
        ensure_helpers();
        run("__psycoop_poll_npcs()");
        const std::string wire = text("__psycoop_npc_states_csv");
        if (wire.empty()) return {};
        run("__psycoop_npc_states_csv = ''");
        return parse_npc_states_wire(wire);
    }

    void apply_remote_npc_states(const std::vector<NpcSyncEntry>& npcs) override {
        if (!find_lua() || npcs.empty()) return;
        ensure_helpers();
        for (const auto& e : npcs) {
            const std::string cmd = format_apply_npc_state_lua(e);
            run(cmd.c_str());
        }
    }

    void set_local_controls_paused(bool paused) override {
        if (!find_lua()) return;
        ensure_helpers();
        run(paused ? "__psycoop_set_controls_paused(1)" : "__psycoop_set_controls_paused(0)");
    }

    bool is_in_hub_portal() const override {
        if (!find_lua()) return false;
        return number("__psycoop_in_hub_portal") == 1.0f;
    }

    int read_script_number(const char* name) const override {
        if (!find_lua() || number("__psycoop_helpers_loaded") != 1.0f) return 0;
        return static_cast<int>(number(name));
    }

    int nearby_world_portal_slot() const override {
        if (!find_lua() || number("__psycoop_helpers_loaded") != 1.0f) return -1;
        return static_cast<int>(number("__psycoop_near_portal_slot"));
    }

    std::string read_last_hit_by() const override {
        if (!find_lua()) return {};
        return text("__psycoop_hit_by");
    }

    std::string read_active_boss_status() const override {
        if (!find_lua()) return {};
        return text("__psycoop_boss_hud_info");
    }

    std::string read_highest_collectible() const override {
        if (!find_lua()) return {};
        ensure_helpers();
        run("if __psycoop_scan_heights then __psycoop_scan_heights() end");
        return text("__psycoop_highest_item");
    }

    std::string read_koth_map_spots() const override {
        if (!find_lua()) return {};
        ensure_helpers();
        std::string csv = text("__psycoop_koth_spots_csv");
        if (csv.empty()) {
            run("if __psycoop_scan_koth_spots then __psycoop_scan_koth_spots(1) end");
            csv = text("__psycoop_koth_spots_csv");
        }
        return csv;
    }

    bool is_in_cutscene() const override {
        if (!find_lua()) return false;
        return number("__psycoop_in_cutscene") == 1.0f;
    }

    void set_remote_puppet_seeker(std::uint8_t global_index, bool is_seeker) override {
        set_remote_puppet_role(global_index, is_seeker ? RemotePuppetRole::Seeker : RemotePuppetRole::None);
    }

    void set_remote_puppet_role(std::uint8_t global_index, RemotePuppetRole role) override {
        if (!find_lua()) return;
        ensure_helpers();
        char cmd[96];
        std::snprintf(cmd, sizeof(cmd), "__psycoop_set_puppet_seeker(%u, %d)",
                      static_cast<unsigned>(global_index), static_cast<int>(role));
        run(cmd);
    }

    std::string ask_game(const char* script, const char* global) override {
        if (!find_lua()) return {};
        run(script);
        return text(global);
    }

    bool execute_game_lua(const std::string& lua_chunk) override {
        if (!find_lua()) return false;
        ensure_helpers();
        return run(lua_chunk.c_str()) == 0;
    }

protected:
    virtual bool find_lua() const = 0;                       // false until the game has made its Lua
    virtual int run(const char* code) const = 0;             // 0 when it worked
    virtual float number(const char* global) const = 0;      // 0 when it isn't a number
    virtual std::string text(const char* global) const = 0;  // empty when it isn't text
    virtual void before_helpers() const {}
    virtual void log(const std::string& line) const = 0;
    virtual void show(const std::string& line) const = 0;    // on the screen

private:
    // Loading a level clears the game's globals, so this checks each time.
    void ensure_helpers() const {
        before_helpers();
        if (number("__psycoop_helpers_loaded") == 1.0f) return;
        std::size_t index = 0;
        for (const char* chunk : kSharedLuaHelperChunks) {
            if (const int error = run(chunk)) {
                log("[multiplayer] Lua helper chunk " + std::to_string(index) + " failed (" + std::to_string(error) + ")");
            }
            ++index;
        }
        run(keep_cutscenes_ ? "__psycoop_keep_cutscenes = 1" : "__psycoop_keep_cutscenes = 0");
    }

    bool keep_cutscenes_ = true;
    mutable bool logged_ready_ = false;
    mutable std::string logged_level_;
    mutable bool polled_this_frame_ = false;
    mutable std::string cached_level_;
    std::array<std::string, kMaxPlayers> cached_names_{};
};

} // namespace psycoop
