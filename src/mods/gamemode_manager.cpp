#include "mods/gamemode_manager.h"
#include "mods/character_registry.h"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <vector>

namespace psycoop {

namespace {

bool is_player_seeker(const CoopNetworkManager& net, std::uint8_t idx) {
    auto val = net.session().player_sync_table(idx).get("isSeeker");
    return val.has_value() && std::holds_alternative<bool>(*val) && std::get<bool>(*val);
}

} // namespace

float GameModeManager::distance_3d(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

void GameModeManager::set_mode(CoopNetworkManager& net, GameMode mode) {
    mode_ = mode;
    if (net.role() != NetworkRole::Host) return;

    const char* mode_name = "coop";
    if (mode == GameMode::HideAndSeek) mode_name = "hide_and_seek";
    else if (mode == GameMode::Tag) mode_name = "tag";

    net.session().global_sync_table().set("gamemode", std::string(mode_name));
    net.session().global_sync_table().set("roundState", static_cast<std::int64_t>(RoundState::Waiting));
}

void GameModeManager::start_hide_and_seek(CoopNetworkManager& net,
                                          EngineAdapter* adapter,
                                          const std::string& arena_level,
                                          float hide_seconds,
                                          float round_seconds) {
    if (net.role() != NetworkRole::Host) return;

    mode_ = GameMode::HideAndSeek;
    timer_sec_ = hide_seconds;
    hide_duration_sec_ = hide_seconds;
    round_duration_sec_ = round_seconds;
    last_published_timer_ = static_cast<std::int64_t>(std::ceil(hide_seconds));

    auto& g = net.session().global_sync_table();
    g.set("gamemode", std::string("hide_and_seek"));
    g.set("arenaLevel", arena_level);
    g.set("roundState", static_cast<std::int64_t>(RoundState::Hiding));
    g.set("timer", last_published_timer_);

    // Host starts as initial Seeker; all other connected players start as Hiders
    const auto& players = net.session().network_players();
    last_seeker_index_ = 0;
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (!players[i].connected) continue;
        net.session().player_sync_table(i).set("isSeeker", i == 0);
    }

    if (!arena_level.empty()) {
        net.broadcast_warp(arena_level, adapter);
    }
    net.send_chat("Hide & Seek started in " + arena_level + "! Hiders, scatter!");
}

bool GameModeManager::handle_chat_command(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& text) {
    if (text.empty() || text[0] != '/') {
        return false;
    }

    std::istringstream iss(text);
    std::string cmd;
    iss >> cmd;

    if (cmd == "/char") {
        std::string arg;
        iss >> arg;
        if (auto cdef = CharacterRegistry::find_by_short_name(arg)) {
            net.set_local_character(cdef->id, adapter);
            net.send_chat("Switched character to " + cdef->display_name + "!");
        }
        return true;
    }

    if (cmd == "/hidestart") {
        std::string arena = "CAMA";
        if (iss >> arena) {
            // use requested arena
        }
        start_hide_and_seek(net, adapter, arena);
        return true;
    }

    if (cmd == "/warp") {
        std::string level;
        if (iss >> level) {
            net.broadcast_warp(level, adapter);
        }
        return true;
    }

    if (cmd == "/mode") {
        std::string m;
        if (iss >> m) {
            if (m == "coop") set_mode(net, GameMode::Coop);
            else if (m == "hide_and_seek") set_mode(net, GameMode::HideAndSeek);
            else if (m == "tag") set_mode(net, GameMode::Tag);
        }
        return true;
    }

    if (cmd == "/cutscenes") {
        std::string flag;
        if (net.role() == NetworkRole::Host && (iss >> flag)) {
            const bool keep = (flag == "on" || flag == "1" || flag == "true" || flag == "story");
            net.session().global_sync_table().set("keep_cutscenes", keep);
            if (adapter) {
                adapter->set_cutscenes_enabled(keep);
            }
            net.send_chat(keep ? "Story Co-op cutscenes enabled." : "Open-World cutscene skipping enabled.");
        }
        return true;
    }

    return false;
}

RoundState GameModeManager::round_state(const CoopNetworkManager& net) const {
    auto val = net.session().global_sync_table().get("roundState");
    if (val.has_value() && std::holds_alternative<std::int64_t>(*val)) {
        return static_cast<RoundState>(std::get<std::int64_t>(*val));
    }
    return RoundState::Waiting;
}

void GameModeManager::tick(CoopNetworkManager& net, float dt_seconds) {
    if (net.role() != NetworkRole::Host) return;
    if (mode_ == GameMode::HideAndSeek) {
        tick_hide_and_seek(net, dt_seconds);
    } else if (mode_ == GameMode::Tag) {
        tick_tag(net, dt_seconds);
    }
}

void GameModeManager::tick_hide_and_seek(CoopNetworkManager& net, float dt_seconds) {
    const RoundState state = round_state(net);
    auto& g = net.session().global_sync_table();

    if (state == RoundState::Hiding) {
        timer_sec_ -= dt_seconds;
        const std::int64_t sec_left = std::max<std::int64_t>(0, static_cast<std::int64_t>(std::ceil(timer_sec_)));
        if (sec_left != last_published_timer_) {
            last_published_timer_ = sec_left;
            g.set("timer", sec_left);
        }
        if (timer_sec_ <= 0.0f) {
            timer_sec_ = round_duration_sec_;
            last_published_timer_ = static_cast<std::int64_t>(std::ceil(timer_sec_));
            g.set("roundState", static_cast<std::int64_t>(RoundState::Active));
            g.set("timer", last_published_timer_);
            net.send_chat("Seekers released! Ready or not, here they come!");
        }
        return;
    }

    if (state == RoundState::Ended) {
        timer_sec_ -= dt_seconds;
        if (timer_sec_ <= 0.0f) {
            // Auto-start a fresh Hide & Seek round rotating Seeker if 2+ players are still connected
            const auto& players = net.session().network_players();
            std::vector<std::uint8_t> connected_ids;
            for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
                if (players[i].connected) connected_ids.push_back(i);
            }
            if (connected_ids.size() >= 2) {
                std::uint8_t next_seeker = connected_ids.front();
                for (std::uint8_t id : connected_ids) {
                    if (id > last_seeker_index_) {
                        next_seeker = id;
                        break;
                    }
                }
                last_seeker_index_ = next_seeker;
                timer_sec_ = hide_duration_sec_;
                last_published_timer_ = static_cast<std::int64_t>(std::ceil(timer_sec_));
                g.set("roundState", static_cast<std::int64_t>(RoundState::Hiding));
                g.set("timer", last_published_timer_);
                for (std::uint8_t id : connected_ids) {
                    net.session().player_sync_table(id).set("isSeeker", id == next_seeker);
                }
                net.send_chat("New Hide & Seek round! " + players[next_seeker].display_name + " is the Seeker!");
            } else {
                g.set("roundState", static_cast<std::int64_t>(RoundState::Waiting));
            }
        }
        return;
    }

    if (state != RoundState::Active) {
        return;
    }

    timer_sec_ -= dt_seconds;
    const std::int64_t sec_left = std::max<std::int64_t>(0, static_cast<std::int64_t>(std::ceil(timer_sec_)));
    if (sec_left != last_published_timer_) {
        last_published_timer_ = sec_left;
        g.set("timer", sec_left);
    }
    if (timer_sec_ <= 0.0f) {
        timer_sec_ = 10.0f; // 10s intermission before next round
        g.set("roundState", static_cast<std::int64_t>(RoundState::Ended));
        g.set("winner", std::string("hiders"));
        net.send_chat("Time's up! Hiders win!");
        return;
    }

    const auto& players = net.session().network_players();
    int connected_count = 0;
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (players[i].connected) ++connected_count;
    }
    if (connected_count < 2) {
        g.set("roundState", static_cast<std::int64_t>(RoundState::Waiting));
        return;
    }

    int remaining_hiders = 0;

    for (std::uint8_t seeker = 0; seeker < kMaxPlayers; ++seeker) {
        if (!players[seeker].connected || !is_player_seeker(net, seeker)) continue;
        const PlayerState& seeker_state = net.latest_player_state(seeker);

        for (std::uint8_t victim = 0; victim < kMaxPlayers; ++victim) {
            if (victim == seeker || !players[victim].connected) continue;
            if (is_player_seeker(net, victim)) continue;
            if (players[victim].level_code != players[seeker].level_code) continue;

            const PlayerState& victim_state = net.latest_player_state(victim);
            if (distance_3d(seeker_state.position, victim_state.position) <= tag_radius_) {
                net.session().player_sync_table(victim).set("isSeeker", true);
                net.send_chat(players[victim].display_name + " was found and is now a Seeker!");
            }
        }
    }

    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (players[i].connected && !is_player_seeker(net, i)) {
            ++remaining_hiders;
        }
    }

    if (remaining_hiders == 0) {
        timer_sec_ = 10.0f; // 10s intermission before next round
        g.set("roundState", static_cast<std::int64_t>(RoundState::Ended));
        g.set("winner", std::string("seekers"));
        net.send_chat("All hiders found! Seekers win!");
    }
}

void GameModeManager::tick_tag(CoopNetworkManager& net, float dt_seconds) {
    if (tag_cooldown_sec_ > 0.0f) {
        tag_cooldown_sec_ -= dt_seconds;
        return;
    }

    const auto& players = net.session().network_players();
    for (std::uint8_t it_idx = 0; it_idx < kMaxPlayers; ++it_idx) {
        if (!players[it_idx].connected || !is_player_seeker(net, it_idx)) continue;
        const PlayerState& it_state = net.latest_player_state(it_idx);

        for (std::uint8_t target = 0; target < kMaxPlayers; ++target) {
            if (target == it_idx || !players[target].connected) continue;
            if (players[target].level_code != players[it_idx].level_code) continue;

            if (distance_3d(it_state.position, net.latest_player_state(target).position) <= tag_radius_) {
                net.session().player_sync_table(it_idx).set("isSeeker", false);
                net.session().player_sync_table(target).set("isSeeker", true);
                tag_cooldown_sec_ = 3.0f;
                net.send_chat(players[target].display_name + " is now IT!");
                return;
            }
        }
    }
}

} // namespace psycoop
