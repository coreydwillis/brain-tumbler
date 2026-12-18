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
};

enum class RoundState : std::int64_t {
    Waiting = 0,
    Hiding  = 1,
    Active  = 2,
    Ended   = 3,
};

// Host-authoritative gamemode engine built directly on gGlobalSyncTable & gPlayerSyncTable
// (mirrors sm64coopdx mods/hide-and-seek.lua and Character Select).
class GameModeManager {
public:
    void set_mode(CoopNetworkManager& net, GameMode mode);
    void start_hide_and_seek(CoopNetworkManager& net,
                             EngineAdapter* adapter,
                             const std::string& arena_level = "CAMA",
                             float hide_seconds = 30.0f,
                             float round_seconds = 240.0f);

    // Processes chat commands like "/char sasha", "/hidestart CASA", "/warp MMI1"
    // Returns true if the message was handled as a command.
    bool handle_chat_command(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& text);

    // Advances timers and checks seeker/hider proximity tags (host-authoritative)
    void tick(CoopNetworkManager& net, float dt_seconds);

    void set_tag_radius(float radius) { tag_radius_ = radius; }
    RoundState round_state(const CoopNetworkManager& net) const;

private:
    static float distance_3d(const Vec3& a, const Vec3& b);
    void tick_hide_and_seek(CoopNetworkManager& net, float dt_seconds);
    void tick_tag(CoopNetworkManager& net, float dt_seconds);

    GameMode mode_ = GameMode::Coop;
    float timer_sec_ = 0.0f;
    float round_duration_sec_ = 240.0f;
    float hide_duration_sec_ = 15.0f;
    float tag_radius_ = 120.0f;
    float tag_cooldown_sec_ = 0.0f;
    std::int64_t last_published_timer_ = -1;
    std::uint8_t last_seeker_index_ = 0;
};

} // namespace psycoop
