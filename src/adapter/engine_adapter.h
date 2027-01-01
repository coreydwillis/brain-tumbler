#pragma once

#include "sync/sync_types.h"
#include "core/ambient_volume.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace psycoop {

// Where the game's helpers keep what a Purse holds, in its order
inline constexpr const char* kPurseGlobals[] = {"__psycoop_arrowheads", "__psycoop_cards", "__psycoop_cores", "__psycoop_webs"};
inline std::int32_t purse_count(float v) {
    return std::isfinite(v) ? static_cast<std::int32_t>(std::clamp(v, 0.0f, 99999.0f)) : 0;
}

inline float sanitize_net_float(float v) {
    if (!std::isfinite(v)) return 0.0f;
    return std::clamp(v, -1000000.0f, 1000000.0f);
}

// Messages carry a "[multiplayer]" tag for the log. Players see them without it.
inline std::string without_log_tag(const std::string& message) {
    static const std::string tag = "[multiplayer] ";
    return message.rfind(tag, 0) == 0 ? message.substr(tag.size()) : message;
}

// Decouples multiplayer networking/sync/mods from how we talk to Psychonauts:
// - Phase 1 implementation: Runtime memory hooks + Lua 4.0 VM bridge on Psychonauts.exe
// - Phase 2 implementation: Direct calls into native psychonauts-decomp build
enum class RemotePuppetRole : int { None = 0, Seeker = 1, Bomb = 2, HuntSeeker = 3, Crown = 4, Brain = 5 };

class EngineAdapter {
public:
    virtual ~EngineAdapter() = default;

    // Runtime input bindings. Unsupported engines return -1 and leave settings untouched.
    virtual int get_input_binding(int, int) const { return -1; }
    virtual bool set_input_binding(int, int, int) { return false; }

    virtual bool initialize() = 0;
    virtual void shutdown() = 0;

    // Returns true once the game's Lua 4.0 VM is active and ready for scripts
    virtual bool is_lua_ready() const { return true; }

    // Local player inspection & control
    virtual std::string get_current_level_code() const = 0;
    // The level the game is about to load, while it leaves the current one. Empty the rest of the time.
    virtual std::string get_next_level_code() const { return {}; }
    virtual PlayerState read_local_player_state() const = 0;

    // Remote puppet management (only active when remote player shares local level_code).
    // Returns true if the remote puppet exists / was spawned in the engine.
    virtual bool ensure_remote_puppet(std::uint8_t global_index, CharacterId character) = 0;
    virtual void set_remote_puppet_name(std::uint8_t /*global_index*/, const std::string& /*display_name*/) {}
    virtual void update_remote_puppet(std::uint8_t global_index, const PlayerState& state) = 0;
    virtual void despawn_remote_puppet(std::uint8_t global_index) = 0;

    // Shared progression (Lua Saved table bridge)
    virtual SavedProgression read_local_saved_progression() const { return SavedProgression{}; }
    virtual void apply_saved_progression(const SavedProgression& progression) = 0;

    // The arrowheads, cards, cores and cobwebs that the game holds now
    virtual Purse read_purse() const { return {}; }
    // Gives the game these amounts, or changes what it has by them when add is true. Adding keeps something
    // that was found or spent since the last look.
    virtual void set_purse(const std::array<std::int32_t, 4>& count, bool add) {
        char code[160];
        std::snprintf(code, sizeof(code), "if __psycoop_set_purse then __psycoop_set_purse(%d, %d, %d, %d, %d) end",
                      add ? 1 : 0, static_cast<int>(count[0]), static_cast<int>(count[1]), static_cast<int>(count[2]),
                      static_cast<int>(count[3]));
        execute_game_lua(code);
    }

    // Optional level warp, local teleport, character mesh swap, and on-screen HUD notification hooks
    virtual void warp_to_level(const std::string& /*level_code*/) {}
    virtual void teleport_local_player(const Vec3& /*position*/) {}
    // To this player's own safe place beside a point, looking the way yaw_deg does. When nobody is there and
    // taken is false, or when no place beside it is safe, it's the point itself.
    virtual void teleport_beside(const Vec3& position, float yaw_deg, bool taken) {
        char code[200];
        std::snprintf(code, sizeof(code), "if __psycoop_teleport_beside then __psycoop_teleport_beside(%.3f, %.3f, %.3f, %.2f, %d) end",
                      sanitize_net_float(position.x), sanitize_net_float(position.y), sanitize_net_float(position.z),
                      sanitize_net_float(yaw_deg), taken ? 1 : 0);
        execute_game_lua(code);
    }
    // Returns true once applied to Global.player (false if Global.player isn't spawned yet so caller retries)
    virtual bool set_local_character(CharacterId /*character*/) { return true; }
    // Player-facing messages are visible by default. Routine connection and synchronization
    // updates use show_hud_status so they remain available in the log.
    virtual void show_hud_message(const std::string& /*message*/) {}
    virtual void write_hud_log(const std::string& /*message*/) {}
    void set_show_all_messages(bool enabled) { show_all_messages_ = enabled; }
    bool show_all_messages() const { return show_all_messages_; }
    void show_hud_status(const std::string& message) {
        if (show_all_messages_) show_hud_message(message);
        else write_hud_log(message);
    }
    virtual void set_cutscenes_enabled(bool /*enabled*/) {}

    // Live co-op collectible synchronization (CollectiblePickedUp hook)
    virtual std::vector<std::string> drain_local_collected_entities() { return {}; }
    virtual void mark_remote_entity_collected(const std::string& /*entity_name*/) {}

    // Live co-op world event synchronization (Global:save, goalManager, doors/switches/enemies)
    virtual std::vector<WorldEvent> drain_local_world_events() { return {}; }
    virtual void apply_remote_world_event(const WorldEvent& /*ev*/) {}
    // The story's saved values, for the next warp_to_level to put in place before the level loads
    virtual void stage_story(const std::vector<WorldEvent>& /*story*/) {}

    // Area-Host authoritative NPC & enemy movement/animation sync
    virtual std::vector<NpcSyncEntry> read_local_npc_states() { return {}; }
    virtual void apply_remote_npc_states(const std::vector<NpcSyncEntry>& /*npcs*/) {}

    // Live Hide & Seek / Tag gameplay feedback (PausePlayerControls + SetEntityAuraColor)
    virtual void set_local_controls_paused(bool /*paused*/) {}
    virtual void set_remote_puppet_seeker(std::uint8_t /*global_index*/, bool /*is_seeker*/) {}
    // Older adapters still show the seeker aura for the Hot Potato holder.
    virtual void set_remote_puppet_role(std::uint8_t global_index, RemotePuppetRole role) {
        set_remote_puppet_seeker(global_index, role != RemotePuppetRole::None);
    }

    // Hub Psychic Warp Portal in Whispering Rock Main Grounds (CAMA / CAMA_NIGHT)
    virtual void set_hub_portal_enabled(bool enabled) {
        execute_game_lua(enabled
                             ? "if __psycoop_set_hub_portal then __psycoop_set_hub_portal(1) end"
                             : "if __psycoop_set_hub_portal then __psycoop_set_hub_portal(0) end");
    }
    // Lets the opening movie's file through, for players whose own settings would skip it
    virtual void allow_story_movie() {}
    virtual void play_story_intro_video() {
        execute_game_lua("if __psycoop_play_story_intro then __psycoop_play_story_intro() end");
    }
    // Enter the Collective Unconscious Mental Door Room (CASA -> PlayerCULocator)
    virtual void enter_collective_unconscious() {
        execute_game_lua("if __psycoop_enter_collective_unconscious then __psycoop_enter_collective_unconscious() end");
    }
    // Grant all verified key Psychonauts inventory items (Brainer, Smelling Salts, Cobweb Duster, Dowsing Rod, Dream Fluff, Mental Magnet, Bacon)
    virtual void set_unlock_all_items(bool enabled) {
        execute_game_lua(enabled
                             ? "if __psycoop_set_unlock_all_items then __psycoop_set_unlock_all_items(1) end"
                             : "if __psycoop_set_unlock_all_items then __psycoop_set_unlock_all_items(0) end");
    }
    // Unlock all 10 Collective Unconscious Mental World doors (CU_BBdoor..CU_MCdoor) inside CASA
    virtual void set_unlock_cu_doors(bool enabled) {
        execute_game_lua(enabled
                             ? "if __psycoop_set_unlock_cu_doors then __psycoop_set_unlock_cu_doors(1) end"
                             : "if __psycoop_set_unlock_cu_doors then __psycoop_set_unlock_cu_doors(0) end");
    }
    // Toggle solid player-to-player collision and PvP friendly fire
    virtual void set_player_collision(bool enabled) {
        execute_game_lua(enabled
                             ? "if __psycoop_set_player_collision then __psycoop_set_player_collision(1) end"
                             : "if __psycoop_set_player_collision then __psycoop_set_player_collision(0) end");
    }
    virtual void set_friendly_fire(bool enabled) {
        execute_game_lua(enabled
                             ? "if __psycoop_set_friendly_fire then __psycoop_set_friendly_fire(1) end"
                             : "if __psycoop_set_friendly_fire then __psycoop_set_friendly_fire(0) end");
    }
    // Server-wide enemy & boss difficulty multipliers (percentages: 100 = 1.0x normal)
    virtual void set_enemy_difficulty(int damage_pct, int health_pct, int speed_pct) {
        execute_game_lua("if __psycoop_set_enemy_difficulty then __psycoop_set_enemy_difficulty(" +
                         std::to_string(damage_pct) + ", " + std::to_string(health_pct) + ", " +
                         std::to_string(speed_pct) + ") end");
    }
    // Server-wide fun physics modifiers (gravity_pct: 25..200, player_speed_pct: 50..250)
    virtual void set_physics_modifiers(int gravity_pct, int player_speed_pct) {
        execute_game_lua("if __psycoop_set_physics_modifiers then __psycoop_set_physics_modifiers(" +
                         std::to_string(gravity_pct) + ", " + std::to_string(player_speed_pct) + ") end");
    }
    // Server-wide character scale modifier (50..175%; 100 = normal, 55 = Tiny, 150 = Giant)
    virtual void set_player_scale(int scale_pct) {
        execute_game_lua("if __psycoop_set_player_scale then __psycoop_set_player_scale(" +
                         std::to_string(scale_pct) + ") end");
    }
    // Shared Team Psychic Checkpoint 3D beacon (slot 92)
    virtual void sync_team_checkpoint(const std::string& level_code,
                                      const std::string& owner_name,
                                      const Vec3& pos) {
        auto clean = [](const std::string& s, std::size_t max_len) {
            std::string out;
            out.reserve(s.size() < max_len ? s.size() : max_len);
            for (unsigned char c : s) {
                if (out.size() >= max_len) break;
                if (c >= 0x20 && c <= 0x7E && c != '\'' && c != '\\' && c != '\n' && c != '\r') {
                    out.push_back(static_cast<char>(c));
                }
            }
            return out;
        };
        execute_game_lua("if __psycoop_set_team_checkpoint then __psycoop_set_team_checkpoint('" +
                         clean(level_code, 16) + "', '" + clean(owner_name, 24) + "', " +
                         std::to_string(pos.x) + ", " + std::to_string(pos.y) + ", " +
                         std::to_string(pos.z) + ") end");
    }
    virtual void clear_team_checkpoint() {
        execute_game_lua("if __psycoop_clear_team_checkpoint then __psycoop_clear_team_checkpoint() end");
    }
    // Inform Lua bridge whether this peer is the authoritative Area-Host for its current level
    virtual void set_area_host_status(bool is_area_host) {
        execute_game_lua(is_area_host
                             ? "if __psycoop_set_area_host then __psycoop_set_area_host(1) end"
                             : "if __psycoop_set_area_host then __psycoop_set_area_host(0) end");
    }
    virtual void set_local_player_slot(std::uint8_t slot) {
        execute_game_lua("if __psycoop_set_local_slot then __psycoop_set_local_slot(" +
                         std::to_string(static_cast<int>(slot)) + ") end");
    }
    // Co-op Psychic Revive (downed stasis & teammate rescue) and Shared Co-op Healing toggles
    virtual void set_coop_revive(bool enabled) {
        execute_game_lua(enabled
                             ? "if __psycoop_set_coop_revive then __psycoop_set_coop_revive(1) end"
                             : "if __psycoop_set_coop_revive then __psycoop_set_coop_revive(0) end");
    }
    virtual void set_revive_sec(int seconds) {
        execute_game_lua("if __psycoop_set_revive_sec then __psycoop_set_revive_sec(" + std::to_string(seconds) + ") end");
    }
    virtual void set_shared_healing(bool enabled) {
        execute_game_lua(enabled
                             ? "if __psycoop_set_shared_healing then __psycoop_set_shared_healing(1) end"
                             : "if __psycoop_set_shared_healing then __psycoop_set_shared_healing(0) end");
    }
    // Photo Mode flag: suppresses Lua 3D DrawText overlays (nameplates, portals, HUD text) for clean screenshots
    virtual void set_photo_mode(bool enabled) {
        execute_game_lua(enabled
                             ? "if __psycoop_set_photo_mode then __psycoop_set_photo_mode(1) end"
                             : "if __psycoop_set_photo_mode then __psycoop_set_photo_mode(0) end");
    }
    // One-Hit KO challenge modifier: any player damage triggers immediate KO / Co-op Revive stasis
    virtual void set_one_hit_ko(bool enabled) {
        execute_game_lua(enabled
                             ? "if __psycoop_set_one_hit_ko then __psycoop_set_one_hit_ko(1) end"
                             : "if __psycoop_set_one_hit_ko then __psycoop_set_one_hit_ko(0) end");
    }
    // Toggle whether enemies & bosses attack players (false = Peaceful Mode, ideal for Free-Roam Hangout)
    virtual void set_enemies_attack(bool enabled) {
        execute_game_lua(enabled
                             ? "if __psycoop_set_enemies_attack then __psycoop_set_enemies_attack(1) end"
                             : "if __psycoop_set_enemies_attack then __psycoop_set_enemies_attack(0) end");
    }
    // Wildlife protection rules:
    // - attack_passive_animals=false: non-aggressive animals (squirrels, birds, crows, bunnies, fish) cannot be attacked/hurt
    // - peaceful_aggressive_animals=true: aggressive animals (bears, cougars, rats, etc.) will not attack and cannot be attacked
    virtual void set_wildlife_rules(bool attack_passive_animals, bool peaceful_aggressive_animals) {
        execute_game_lua("if __psycoop_set_wildlife_rules then __psycoop_set_wildlife_rules(" +
                         std::string(attack_passive_animals ? "1, " : "0, ") +
                         std::string(peaceful_aggressive_animals ? "1" : "0") + ") end");
    }
    // The options that the shared Lua (shared/tweaks) runs, as ",name,name,". Only our own fixed names.
    virtual void set_shared_tweaks(const std::string& list) {
        const bool suppress_shake = list.find(",disable_camera_shake,") != std::string::npos;
        int original = camera_shake_original_;
        if (suppress_shake && original < 0) {
            const std::string value = ask_game(
                "__psycoop_shake_value = '' if GetCameraShakeEnable and SetCameraShakeEnable then "
                "if GetCameraShakeEnable() == 0 then __psycoop_shake_value = '0' else __psycoop_shake_value = '1' end end",
                "__psycoop_shake_value");
            if (value == "0" || value == "1") original = value == "1" ? 1 : 0;
        }
        // Re-seed the original after a level clears Lua's globals, before the tweak runs.
        std::string code;
        if (original >= 0) code = original ? "PsyCoopTweakOldCameraShake = 1 " : "PsyCoopTweakOldCameraShake = 0 ";
        std::string local_list = list;
        const int ambient = psy_read_ambient_volume();
        if (ambient >= 0) local_list += (local_list.empty() ? "," : "") + std::string("ambient_volume_") + std::to_string(ambient) + ",";
        long local_shake = -1;
        if (const char* env_shake = std::getenv("BT_CAMERA_SHAKE")) {
            char* end = nullptr;
            const long pct = std::strtol(env_shake, &end, 10);
            if (end != env_shake && *end == '\0' && pct >= 0 && pct <= 100) local_shake = pct;
        }
        if (local_shake < 0) {
            if (const char* env_tweaks = std::getenv("PSY_TWEAKS")) {
                const std::string padded = std::string(",") + env_tweaks + ",";
                const std::size_t pos = padded.find(",camera_shake_");
                if (pos != std::string::npos) {
                    const char* start = padded.c_str() + pos + 14;
                    char* end = nullptr;
                    const long pct = std::strtol(start, &end, 10);
                    if (end != start && *end == ',' && pct >= 0 && pct <= 100) local_shake = pct;
                }
            }
        }
        if (local_shake >= 0) {
            local_list += (local_list.empty() ? "," : "") + std::string("camera_shake_") + std::to_string(local_shake) + ",";
        }
        code += "if __psycoop_set_shared_tweaks then __psycoop_set_shared_tweaks('" + local_list + "') end";
        if (execute_game_lua(code)) camera_shake_original_ = suppress_shake ? original : -1;
    }
    // Assign the 3 Psychonauts PSI power quick-slots (kQUICKPICK_TRIGR=2, kQUICKPICK_WHITE=1, kQUICKPICK_BLACK=0)
    // EPsiPower IDs: 0=Levitation, 1=TK, 2=Invisibility, 3=Pyrokinesis, 4=Clairvoyance, 5=Confusion, 6=Shield, 7=PsiBlast
    virtual void set_power_loadout(int primary_power, int slot2_power, int slot3_power, bool force_unlock = true) {
        execute_game_lua("if __psycoop_set_power_loadout then __psycoop_set_power_loadout(" +
                         std::to_string(primary_power) + ", " + std::to_string(slot2_power) + ", " +
                         std::to_string(slot3_power) + ", " + (force_unlock ? "1" : "0") + ") end");
    }
    // Battle Royale slow sky-drop descent (lifts player to drop_x/y/z and clamps fall velocity until landing)
    virtual void set_sky_drop_mode(bool active, const Vec3& drop_pos = Vec3{}) {
        if (active) {
            execute_game_lua("if __psycoop_set_sky_drop then __psycoop_set_sky_drop(1, " +
                             std::to_string(drop_pos.x) + ", " + std::to_string(drop_pos.y) + ", " +
                             std::to_string(drop_pos.z) + ") end");
        } else {
            execute_game_lua("if __psycoop_set_sky_drop then __psycoop_set_sky_drop(0, 0, 0, 0) end");
        }
    }
    // Live active boss status string from Area-Host: "BossName|hp_pct|TargetName" (empty if no live boss)
    virtual std::string read_active_boss_status() const { return {}; }

    // Who last hit this player, as "<player slot>:<hit count>", or "-" for nobody. Empty if the game can't tell.
    virtual std::string read_last_hit_by() const { return {}; }
    // Semicolon-separated grounded map-wide King of the Mind candidate spots ("x,y,z;x,y,z;...")
    virtual std::string read_koth_map_spots() const { return {}; }
    // Height of the highest collectible within 80 m of the player, as text. Empty if there is none.
    virtual std::string read_highest_collectible() const { return {}; }
    // Record which remote player slot dealt damage to an enemy/boss so Area-Host shifts aggro fairly
    virtual void note_remote_enemy_attacker(std::uint8_t attacker_index, const std::string& entity_name) {
        std::string clean;
        clean.reserve(entity_name.size() < 96 ? entity_name.size() : 96);
        for (unsigned char c : entity_name) {
            if (clean.size() >= 96) break;
            if (c >= 0x20 && c <= 0x7E && c != '\'' && c != '\\' && c != '\n' && c != '\r') {
                clean.push_back(static_cast<char>(c));
            }
        }
        if (clean.empty()) return;
        execute_game_lua("if __psycoop_note_enemy_attacker then __psycoop_note_enemy_attacker(" +
                         std::to_string(static_cast<int>(attacker_index)) + ", '" + clean + "') end");
    }
    virtual bool is_in_hub_portal() const { return false; }
    virtual bool is_in_cutscene() const { return false; }
    virtual bool is_game_menu_open() const { return false; }

    // Synchronize a Diablo-style player-dropped 3D Psychic Portal object in the current map
    virtual void sync_world_portal(std::uint8_t slot,
                                   const std::string& owner_name,
                                   const std::string& source_level,
                                   const std::string& dest_level,
                                   const std::string& dest_label,
                                   const Vec3& pos) {
        auto clean = [](const std::string& s, std::size_t max_len) {
            std::string out;
            out.reserve(s.size() < max_len ? s.size() : max_len);
            for (unsigned char c : s) {
                if (out.size() >= max_len) break;
                if (c >= 0x20 && c <= 0x7E && c != '\'' && c != '\\' && c != '\n' && c != '\r') {
                    out.push_back(static_cast<char>(c));
                }
            }
            return out;
        };
        const std::string cmd =
            "if __psycoop_set_world_portal then __psycoop_set_world_portal(" +
            std::to_string(static_cast<int>(slot)) + ", '" + clean(owner_name, 24) + "', '" +
            clean(source_level, 16) + "', '" + clean(dest_level, 16) + "', '" +
            clean(dest_label, 36) + "', " + std::to_string(pos.x) + ", " +
            std::to_string(pos.y) + ", " + std::to_string(pos.z) + ") end";
        execute_game_lua(cmd);
    }
    virtual void clear_world_portal(std::uint8_t slot) {
        execute_game_lua("if __psycoop_clear_world_portal then __psycoop_clear_world_portal(" +
                         std::to_string(static_cast<int>(slot)) + ") end");
    }
    // Returns the owner slot (0..15) of a nearby dropped 3D world portal, or -1 if not near one
    virtual int nearby_world_portal_slot() const { return -1; }

    // A whole number from a game script global. 0 when it isn't set.
    virtual int read_script_number(const char* /*name*/) const { return 0; }

    // Plays a native Psychonauts sound cue via Lua LoadSound/PlaySound
    virtual void play_sound_cue(const std::string& cue_name) {
        if (cue_name.empty() || cue_name.size() > 64) return;
        for (unsigned char c : cue_name) {
            const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                            (c >= '0' && c <= '9') || c == '_';
            if (!ok) return;
        }
        execute_game_lua("if __psycoop_play_sfx then __psycoop_play_sfx('" + cue_name + "', 0) end");
    }

    // Plays a priority voice line (spawn greeting, Emote Wheel, Quick-Chat) protected from action-vocal / puppet cutoffs
    virtual void play_priority_sound_cue(const std::string& cue_name) {
        if (cue_name.empty() || cue_name.size() > 64) return;
        for (unsigned char c : cue_name) {
            const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                            (c >= '0' && c <= '9') || c == '_';
            if (!ok) return;
        }
        execute_game_lua("if __psycoop_play_sfx then __psycoop_play_sfx('" + cue_name + "', 1) end");
    }

    // Plays a random available cue from a pipe-delimited list (e.g. "GLAA004RA|GLRA030RA|GLRA067RA")
    virtual void play_random_sound_cue(const std::string& pipe_cues) {
        if (pipe_cues.empty() || pipe_cues.size() > 256) return;
        for (unsigned char c : pipe_cues) {
            const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                            (c >= '0' && c <= '9') || c == '_' || c == '|';
            if (!ok) return;
        }
        execute_game_lua("if __psycoop_play_random_sfx then __psycoop_play_random_sfx('" + pipe_cues + "', 0, 0) end");
    }

    void play_puppet_voice(std::uint8_t id, const std::string& cues) {
        if (cues.empty() || cues.size() > 256 ||
            cues.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_|") != std::string::npos) return;
        execute_game_lua("if __psycoop_play_random_sfx then __psycoop_play_random_sfx('" +
                         cues + "', 0, 0, " + std::to_string(id) + ") end");
    }

    // Play a character-selection preview with a separately tracked sound instance.
    void play_preview_sound_cue(const std::string& pipe_cues) {
        if (pipe_cues.empty() || pipe_cues.size() > 256 ||
            pipe_cues.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_|") != std::string::npos) return;
        execute_game_lua("if __psycoop_play_preview_sfx then __psycoop_play_preview_sfx('" + pipe_cues + "') end");
    }

    // Plays a priority random character voice line (spawn greetings) protected from cutoffs
    virtual void play_priority_random_sound_cue(const std::string& pipe_cues) {
        if (pipe_cues.empty() || pipe_cues.size() > 256) return;
        for (unsigned char c : pipe_cues) {
            const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                            (c >= '0' && c <= '9') || c == '_' || c == '|';
            if (!ok) return;
        }
        execute_game_lua("if __psycoop_play_random_sfx then __psycoop_play_random_sfx('" + pipe_cues + "', 0, 1) end");
    }

    // Runs a script without loading multiplayer's helpers, and returns the text in a global. For when multiplayer is off.
    virtual std::string ask_game(const char* /*script*/, const char* /*global*/) { return {}; }
    // Puts back the game's own settings that the adapter changed
    // Lets a level use files that aren't in its packs, such as our own, until restore_game_settings
    virtual void allow_loose_files() {}
    virtual void restore_game_settings() {}

    // Lua 4.0 bridge for game-side helpers
    virtual bool execute_game_lua(const std::string& lua_chunk) = 0;

private:
    int camera_shake_original_ = -1;
    bool show_all_messages_ = false;
};

} // namespace psycoop
