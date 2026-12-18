#pragma once

#include "adapter/engine_adapter.h"
#include "net/network_manager.h"

#include <cstdint>
#include <string>

namespace psycoop {

enum class GameMode : std::uint8_t {
    Coop = 0,
    HideAndSeek = 1,
    Tag = 2,
    FigmentHunt = 3,
};

enum class RoundState : std::int64_t {
    Waiting = 0,
    Hiding  = 1,
    Active  = 2,
    Ended   = 3,
};

// Host-authoritative gamemode engine built directly on gGlobalSyncTable & gPlayerSyncTable
// (mirrors sm64coopdx mods/hide-and-seek.lua, Tag, and Figment Hunt).
class GameModeManager {
public:
    void set_mode(CoopNetworkManager& net, GameMode mode);
    void start_hide_and_seek(CoopNetworkManager& net,
                             EngineAdapter* adapter,
                             const std::string& arena_level = "CAMA",
                             float hide_seconds = 20.0f,
                             float round_seconds = 180.0f);
    void start_tag(CoopNetworkManager& net,
                   EngineAdapter* adapter,
                   const std::string& arena_level = "",
                   float round_seconds = 120.0f);
    void start_figment_hunt(CoopNetworkManager& net,
                            EngineAdapter* adapter,
                            const std::string& arena_level = "",
                            float round_seconds = 180.0f,
                            std::int64_t score_goal = 200);

    // Starts or restarts a round for the currently active competitive mode (Host F10 shortcut)
    bool start_active_mode_round(CoopNetworkManager& net, EngineAdapter* adapter);
    // Cycles live between Co-op -> Hide & Seek -> Psychic Tag -> Figment Hunt (Host F11 shortcut)
    GameMode cycle_mode(CoopNetworkManager& net, EngineAdapter* adapter);
    void reset_scores(CoopNetworkManager& net);

    // Processes chat commands like "/char sasha", "/hidestart CASA", "/tagstart", "/huntstart", "/scores"
    // Returns true if the message was handled as a command.
    bool handle_chat_command(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& text);

    // Advances timers, scores, collectible points, and proximity tags (host-authoritative)
    void tick(CoopNetworkManager& net, float dt_seconds);

    void set_tag_radius(float radius) { tag_radius_ = radius; }
    RoundState round_state(const CoopNetworkManager& net) const;
    GameMode current_mode(const CoopNetworkManager& net) const;

    static std::int64_t collectible_points_for_name(const std::string& entity_name);

private:
    static float distance_3d(const Vec3& a, const Vec3& b);
    static std::int64_t read_player_int(const CoopNetworkManager& net, std::uint8_t idx, const std::string& key);
    static void add_player_int(CoopNetworkManager& net, std::uint8_t idx, const std::string& key, std::int64_t delta);
    std::uint8_t pick_next_rotated_player(const CoopNetworkManager& net) const;
    std::string find_top_scorer_and_award_win(CoopNetworkManager& net, std::int64_t& out_score) const;

    void tick_coop(CoopNetworkManager& net);
    void tick_hide_and_seek(CoopNetworkManager& net, float dt_seconds);
    void tick_tag(CoopNetworkManager& net, float dt_seconds);
    void tick_figment_hunt(CoopNetworkManager& net, float dt_seconds);

    GameMode mode_ = GameMode::Coop;
    float timer_sec_ = 0.0f;
    float round_duration_sec_ = 180.0f;
    float hide_duration_sec_ = 20.0f;
    float tag_round_duration_sec_ = 120.0f;
    float hunt_round_duration_sec_ = 180.0f;
    std::int64_t hunt_score_goal_ = 200;
    float tag_radius_ = 120.0f;
    float tag_cooldown_sec_ = 0.0f;
    float survival_tick_accum_ = 0.0f;
    std::int64_t last_published_timer_ = -1;
    std::int64_t last_published_cooldown_ = -1;
    std::int64_t round_number_ = 0;
    std::int64_t total_coop_collected_ = 0;
    std::uint8_t last_seeker_index_ = 0;
    bool first_find_awarded_ = false;
};

} // namespace psycoop
