#pragma once

#include "adapter/engine_adapter.h"
#include "net/network_manager.h"

#include <array>
#include <cstdint>
#include <string>

namespace psycoop {

enum class GameMode : std::uint8_t {
    Coop = 0,
    HideAndSeek = 1,
    Tag = 2,
    FigmentHunt = 3,
    KingOfTheMind = 4,
    MentalRace = 5,
    Infection = 6,
};

enum class RoundState : std::int64_t {
    Waiting = 0,
    Hiding  = 1,
    Active  = 2,
    Ended   = 3,
};

// Host-authoritative gamemode engine built directly on gGlobalSyncTable & gPlayerSyncTable
// supporting Co-op, Hide & Seek, Psychic Tag, Figment Hunt, King of the Mind, Mental Race, and Censor Infection.
class GameModeManager {
public:
    static constexpr int kRaceCheckpointCount = 5;
    static constexpr int kKothZoneCount = 5;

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
    void start_king_of_the_mind(CoopNetworkManager& net,
                                EngineAdapter* adapter,
                                const std::string& arena_level = "",
                                float round_seconds = 120.0f,
                                std::int64_t score_goal = 150);
    void start_mental_race(CoopNetworkManager& net,
                           EngineAdapter* adapter,
                           const std::string& arena_level = "",
                           float round_seconds = 120.0f);
    void start_infection(CoopNetworkManager& net,
                         EngineAdapter* adapter,
                         const std::string& arena_level = "",
                         float round_seconds = 90.0f);

    // Starts or restarts a round for the currently active competitive mode (Host F10 shortcut)
    bool start_active_mode_round(CoopNetworkManager& net, EngineAdapter* adapter);
    // Cleanly cancels an active competitive round back to Waiting without changing modes (Host /stopround)
    bool stop_round(CoopNetworkManager& net, EngineAdapter* adapter);
    // Cycles live across all 7 gameplay modes (Host F11 shortcut)
    GameMode cycle_mode(CoopNetworkManager& net, EngineAdapter* adapter);
    void reset_scores(CoopNetworkManager& net);

    // Processes chat commands like "/char sasha", "/hidestart", "/tagstart", "/huntstart", "/kothstart", "/racestart", "/infectstart", "/scores"
    // Returns true if the message was handled as a command.
    bool handle_chat_command(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& text);

    // Advances timers, scores, collectible points, objectives, and proximity tags (host-authoritative)
    void tick(CoopNetworkManager& net, float dt_seconds);

    void set_tag_radius(float radius) { tag_radius_ = radius; }
    void set_koth_radius(float radius) { koth_radius_ = radius; }
    void set_race_radius(float radius) { race_radius_ = radius; }
    void set_infection_radius(float radius) { infection_radius_ = radius; }
    RoundState round_state(const CoopNetworkManager& net) const;
    GameMode current_mode(const CoopNetworkManager& net) const;

    static std::int64_t collectible_points_for_name(const std::string& entity_name);

private:
    static float distance_3d(const Vec3& a, const Vec3& b);
    static std::int64_t read_player_int(const CoopNetworkManager& net, std::uint8_t idx, const std::string& key);
    static void add_player_int(CoopNetworkManager& net, std::uint8_t idx, const std::string& key, std::int64_t delta);
    std::uint8_t pick_next_rotated_player(const CoopNetworkManager& net) const;
    std::string find_top_scorer_and_award_win(CoopNetworkManager& net, std::int64_t& out_score) const;
    static std::string build_podium_summary(const CoopNetworkManager& net);
    void publish_koth_zone(CoopNetworkManager& net, int zone_idx);

    void tick_coop(CoopNetworkManager& net);
    void tick_hide_and_seek(CoopNetworkManager& net, float dt_seconds);
    void tick_tag(CoopNetworkManager& net, float dt_seconds);
    void tick_figment_hunt(CoopNetworkManager& net, float dt_seconds);
    void tick_king_of_the_mind(CoopNetworkManager& net, float dt_seconds);
    void tick_mental_race(CoopNetworkManager& net, float dt_seconds);
    void tick_infection(CoopNetworkManager& net, float dt_seconds);

    GameMode mode_ = GameMode::Coop;
    float timer_sec_ = 0.0f;
    float round_duration_sec_ = 180.0f;
    float hide_duration_sec_ = 20.0f;
    float tag_round_duration_sec_ = 120.0f;
    float hunt_round_duration_sec_ = 180.0f;
    std::int64_t hunt_score_goal_ = 200;
    float koth_round_duration_sec_ = 120.0f;
    std::int64_t koth_score_goal_ = 150;
    float race_round_duration_sec_ = 120.0f;
    float infection_round_duration_sec_ = 90.0f;
    float tag_radius_ = 120.0f;
    float koth_radius_ = 280.0f;
    float race_radius_ = 260.0f;
    float infection_radius_ = 220.0f;
    float tag_cooldown_sec_ = 0.0f;
    float survival_tick_accum_ = 0.0f;
    float koth_rotate_sec_ = 30.0f;
    float koth_score_accum_ = 0.0f;
    std::int64_t last_published_timer_ = -1;
    std::int64_t last_published_cooldown_ = -1;
    std::int64_t last_published_koth_rotate_ = -1;
    std::int64_t round_number_ = 0;
    std::int64_t total_coop_collected_ = 0;
    std::uint8_t last_seeker_index_ = 0;
    std::uint8_t koth_leader_index_ = 0xFF;
    int koth_zone_index_ = 0;
    bool first_find_awarded_ = false;
    bool last_survivor_announced_ = false;
    bool all_ready_announced_ = false;
    RoundState last_observed_round_state_ = RoundState::Waiting;
    std::string pending_arena_reanchor_level_;
    GameMode pending_arena_reanchor_mode_ = GameMode::Coop;
    std::array<Vec3, kKothZoneCount> koth_zones_{};
    std::array<Vec3, kRaceCheckpointCount> race_checkpoints_{};
};

} // namespace psycoop
