#pragma once
// Small helpers that the game modes share. Only the gamemode_*.cpp files use them.

#include "mods/gamemode_manager.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace psycoop {

// A dedicated server holds slot 0 but isn't a player: it is never picked, scored or counted,
// and modes centre on the players' level and position (see CoopNetworkManager).
template <typename Index>
inline bool mode_player(const CoopNetworkManager& net, Index idx) {
    return net.is_mode_player(static_cast<std::size_t>(idx));
}

inline std::string anchor_level(const CoopNetworkManager& net) { return net.anchor_level(); }

// The level the round is being played in. It stays the arena as long as anyone is still there, so
// a host who walks out doesn't move the round away from everyone else.
inline std::string play_level(const CoopNetworkManager& net) {
    auto v = net.session().global_sync_table().get("arenaLevel");
    if (v && std::holds_alternative<std::string>(*v) && !std::get<std::string>(*v).empty()) {
        const std::string& arena = std::get<std::string>(*v);
        const auto& players = net.session().network_players();
        for (std::size_t i = 0; i < kMaxPlayers; ++i) {
            if (net.is_mode_player(i) && players[i].level_code == arena) return arena;
        }
    }
    return net.anchor_level();
}

// Beacons and checkpoints mark a spot on the ground. Players stand above or below it on slopes
// and steps, so height counts for less than distance.
inline bool inside_marker(const Vec3& pos, const Vec3& marker, float radius) {
    const float dx = pos.x - marker.x;
    const float dz = pos.z - marker.z;
    return dx * dx + dz * dz <= radius * radius && std::fabs(pos.y - marker.y) <= std::max(radius, 400.0f);
}

inline constexpr std::size_t kMaxMarkedSpots = 12;
inline constexpr float kMarkedSpotGap = 650.0f; // the map scan keeps its spots this far apart too

inline std::vector<Vec3> read_map_spots(EngineAdapter* adapter, std::size_t limit = 10) {
    std::vector<Vec3> spots;
    if (!adapter) return spots;
    std::istringstream list(adapter->read_koth_map_spots());
    std::string token;
    while (spots.size() < limit && std::getline(list, token, ';')) {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        if (std::sscanf(token.c_str(), "%f,%f,%f", &x, &y, &z) == 3 &&
            std::isfinite(x) && std::isfinite(y) && std::isfinite(z)) {
            spots.push_back(Vec3{x, y, z});
        }
    }
    return spots;
}

// Modes that hand one player a role can't start on a dedicated server that nobody has joined:
// slot 0 would get the role.
inline bool nobody_to_play(const CoopNetworkManager& net, EngineAdapter* adapter) {
    for (std::size_t i = 0; i < kMaxPlayers; ++i) {
        if (net.is_mode_player(i)) return false;
    }
    if (adapter) adapter->show_hud_message("[multiplayer] Wait for a player to join before starting this mode.");
    return true;
}

inline bool is_player_seeker(const CoopNetworkManager& net, std::uint8_t idx) {
    auto val = net.session().player_sync_table(idx).get("isSeeker");
    return val.has_value() && std::holds_alternative<bool>(*val) && std::get<bool>(*val);
}

inline bool is_player_downed(const CoopNetworkManager& net, std::uint8_t idx) {
    const auto v = net.session().player_sync_table(idx).get("isDowned");
    return v && std::holds_alternative<bool>(*v) && std::get<bool>(*v);
}

inline bool is_player_caught(const CoopNetworkManager& net, std::uint8_t idx) {
    auto val = net.session().player_sync_table(idx).get("isCaught");
    return val.has_value() && std::holds_alternative<bool>(*val) && std::get<bool>(*val);
}

inline std::string clock_text(std::int64_t sec) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02lld:%02lld", static_cast<long long>(sec / 60), static_cast<long long>(sec % 60));
    return buf;
}

} // namespace psycoop
