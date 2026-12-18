#include "mods/gamemode_manager.h"
#include "mods/character_registry.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>
#include <vector>

namespace psycoop {

namespace {

bool is_player_seeker(const CoopNetworkManager& net, std::uint8_t idx) {
    auto val = net.session().player_sync_table(idx).get("isSeeker");
    return val.has_value() && std::holds_alternative<bool>(*val) && std::get<bool>(*val);
}

std::string to_lower_ascii(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

} // namespace

float GameModeManager::distance_3d(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

std::int64_t GameModeManager::read_player_int(const CoopNetworkManager& net,
                                              std::uint8_t idx,
                                              const std::string& key) {
    auto val = net.session().player_sync_table(idx).get(key);
    if (val.has_value() && std::holds_alternative<std::int64_t>(*val)) {
        return std::get<std::int64_t>(*val);
    }
    return 0;
}

void GameModeManager::add_player_int(CoopNetworkManager& net,
                                     std::uint8_t idx,
                                     const std::string& key,
                                     std::int64_t delta) {
    const std::int64_t cur = read_player_int(net, idx, key);
    net.session().player_sync_table(idx).set(key, cur + delta);
}

std::int64_t GameModeManager::collectible_points_for_name(const std::string& entity_name) {
    const std::string low = to_lower_ascii(entity_name);
    if (low.find("vault") != std::string::npos ||
        low.find("bag") != std::string::npos ||
        low.find("brain") != std::string::npos ||
        low.find("scav") != std::string::npos ||
        low.find("psicard") != std::string::npos ||
        low.find("card") != std::string::npos ||
        low.find("marker") != std::string::npos ||
        low.find("core") != std::string::npos ||
        low.find("cobweb") != std::string::npos) {
        return 25;
    }
    return 10;
}

std::uint8_t GameModeManager::pick_next_rotated_player(const CoopNetworkManager& net) const {
    const auto& players = net.session().network_players();
    std::vector<std::uint8_t> connected_ids;
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (players[i].connected) connected_ids.push_back(i);
    }
    if (connected_ids.empty()) return 0;
    for (std::uint8_t id : connected_ids) {
        if (id > last_seeker_index_) {
            return id;
        }
    }
    return connected_ids.front();
}

std::string GameModeManager::find_top_scorer_and_award_win(CoopNetworkManager& net,
                                                           std::int64_t& out_score) const {
    const auto& players = net.session().network_players();
    std::int64_t best_score = -1;
    std::vector<std::uint8_t> winners;
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (!players[i].connected) continue;
        const std::int64_t sc = read_player_int(net, i, "score");
        if (sc > best_score) {
            best_score = sc;
            winners.clear();
            winners.push_back(i);
        } else if (sc == best_score) {
            winners.push_back(i);
        }
    }
    out_score = std::max<std::int64_t>(0, best_score);
    if (winners.empty() || best_score <= 0) return "NO ONE";
    if (winners.size() == 1) {
        const std::uint8_t w = winners.front();
        add_player_int(net, w, "wins", 1);
        return players[w].display_name;
    }
    // Tie: award win to all tied leaders
    std::string label;
    for (std::size_t k = 0; k < winners.size(); ++k) {
        const std::uint8_t w = winners[k];
        add_player_int(net, w, "wins", 1);
        if (k > 0) label += " & ";
        label += players[w].display_name;
    }
    return "TIE: " + label;
}

void GameModeManager::set_mode(CoopNetworkManager& net, GameMode mode) {
    mode_ = mode;
    round_number_ = 0;
    timer_sec_ = 0.0f;
    tag_cooldown_sec_ = 0.0f;
    survival_tick_accum_ = 0.0f;
    last_published_timer_ = -1;
    last_published_cooldown_ = -1;
    if (net.role() != NetworkRole::Host) return;

    const char* mode_name = "coop";
    if (mode == GameMode::HideAndSeek) mode_name = "hide_and_seek";
    else if (mode == GameMode::Tag) mode_name = "tag";
    else if (mode == GameMode::FigmentHunt) mode_name = "figment_hunt";

    auto& g = net.session().global_sync_table();
    g.set("gamemode", std::string(mode_name));
    g.set("roundState", static_cast<std::int64_t>(RoundState::Waiting));
    g.set("timer", static_cast<std::int64_t>(0));
    g.set("winner", std::string(""));
    g.set("tagCooldown", static_cast<std::int64_t>(0));

    // Clear seeker flags when switching modes (especially back to Co-op)
    const auto& players = net.session().network_players();
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (!players[i].connected) continue;
        net.session().player_sync_table(i).set("isSeeker", false);
    }
}

GameMode GameModeManager::cycle_mode(CoopNetworkManager& net, EngineAdapter* adapter) {
    if (net.role() != NetworkRole::Host) {
        if (adapter) {
            adapter->show_hud_message("[psycoopdx] Only the Host can switch gamemodes (F11).");
        }
        return current_mode(net);
    }
    const GameMode cur = current_mode(net);
    GameMode next = GameMode::Coop;
    const char* label = "Co-op Campaign";
    if (cur == GameMode::Coop) {
        next = GameMode::HideAndSeek;
        label = "Hide & Seek (F10 to start round)";
    } else if (cur == GameMode::HideAndSeek) {
        next = GameMode::Tag;
        label = "Psychic Tag (F10 to start round)";
    } else if (cur == GameMode::Tag) {
        next = GameMode::FigmentHunt;
        label = "Figment Hunt (F10 to start round)";
    } else {
        next = GameMode::Coop;
        label = "Co-op Campaign";
    }
    set_mode(net, next);
    if (adapter) {
        adapter->play_sound_cue("MenuPopup");
    }
    net.send_chat(std::string("Gamemode switched to ") + label);
    return next;
}

void GameModeManager::reset_scores(CoopNetworkManager& net) {
    if (net.role() != NetworkRole::Host) return;
    const auto& players = net.session().network_players();
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (!players[i].connected) continue;
        auto& pst = net.session().player_sync_table(i);
        pst.set("score", static_cast<std::int64_t>(0));
        pst.set("wins", static_cast<std::int64_t>(0));
        pst.set("tags", static_cast<std::int64_t>(0));
        pst.set("items", static_cast<std::int64_t>(0));
    }
    round_number_ = 0;
    net.session().global_sync_table().set("roundNumber", static_cast<std::int64_t>(0));
    net.send_chat("All session scores have been reset!");
}

void GameModeManager::start_hide_and_seek(CoopNetworkManager& net,
                                          EngineAdapter* adapter,
                                          const std::string& arena_level,
                                          float hide_seconds,
                                          float round_seconds) {
    if (net.role() != NetworkRole::Host) return;

    if (mode_ != GameMode::HideAndSeek) {
        round_number_ = 0;
    }
    mode_ = GameMode::HideAndSeek;
    timer_sec_ = hide_seconds;
    hide_duration_sec_ = hide_seconds;
    round_duration_sec_ = round_seconds;
    last_published_timer_ = static_cast<std::int64_t>(std::ceil(hide_seconds));
    ++round_number_;

    auto& g = net.session().global_sync_table();
    g.set("gamemode", std::string("hide_and_seek"));
    g.set("arenaLevel", arena_level);
    g.set("roundNumber", round_number_);
    g.set("roundState", static_cast<std::int64_t>(RoundState::Hiding));
    g.set("timer", last_published_timer_);
    g.set("winner", std::string(""));
    g.set("tagCooldown", static_cast<std::int64_t>(0));

    // Host starts as initial Seeker on Round 1; subsequent rounds rotate
    const auto& players = net.session().network_players();
    const std::uint8_t seeker_idx = (round_number_ == 1) ? 0 : pick_next_rotated_player(net);
    last_seeker_index_ = seeker_idx;
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (!players[i].connected) continue;
        auto& pst = net.session().player_sync_table(i);
        pst.set("isSeeker", i == seeker_idx);
        pst.set("tags", static_cast<std::int64_t>(0));
    }

    if (!arena_level.empty()) {
        bool any_other_level = false;
        for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
            if (players[i].connected && players[i].level_code != arena_level) {
                any_other_level = true;
                break;
            }
        }
        if (any_other_level) {
            net.broadcast_warp(arena_level, players[0].level_code != arena_level ? adapter : nullptr);
        }
    }
    net.send_chat("Hide & Seek Round #" + std::to_string(round_number_) + " in " +
                  (arena_level.empty() ? players[0].level_code : arena_level) + "! " +
                  players[seeker_idx].display_name + " is Seeker (" +
                  std::to_string(last_published_timer_) + "s to hide)!");
}

void GameModeManager::start_tag(CoopNetworkManager& net,
                                EngineAdapter* adapter,
                                const std::string& arena_level,
                                float round_seconds) {
    if (net.role() != NetworkRole::Host) return;

    if (mode_ != GameMode::Tag) {
        round_number_ = 0;
    }
    mode_ = GameMode::Tag;
    tag_round_duration_sec_ = round_seconds;
    timer_sec_ = round_seconds;
    tag_cooldown_sec_ = 2.0f;
    survival_tick_accum_ = 0.0f;
    last_published_timer_ = static_cast<std::int64_t>(std::ceil(round_seconds));
    last_published_cooldown_ = 2;
    ++round_number_;

    const auto& players = net.session().network_players();
    const std::uint8_t it_idx = (round_number_ == 1) ? 0 : pick_next_rotated_player(net);
    last_seeker_index_ = it_idx;

    auto& g = net.session().global_sync_table();
    g.set("gamemode", std::string("tag"));
    g.set("arenaLevel", arena_level.empty() ? players[0].level_code : arena_level);
    g.set("roundNumber", round_number_);
    g.set("roundState", static_cast<std::int64_t>(RoundState::Active));
    g.set("timer", last_published_timer_);
    g.set("tagCooldown", static_cast<std::int64_t>(2));
    g.set("winner", std::string(""));

    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (!players[i].connected) continue;
        auto& pst = net.session().player_sync_table(i);
        pst.set("isSeeker", i == it_idx);
        pst.set("score", static_cast<std::int64_t>(0));
        pst.set("tags", static_cast<std::int64_t>(0));
    }

    if (!arena_level.empty()) {
        bool any_other_level = false;
        for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
            if (players[i].connected && players[i].level_code != arena_level) {
                any_other_level = true;
                break;
            }
        }
        if (any_other_level) {
            net.broadcast_warp(arena_level, players[0].level_code != arena_level ? adapter : nullptr);
        }
    }
    net.send_chat("Psychic Tag Round #" + std::to_string(round_number_) + "! " +
                  players[it_idx].display_name + " is IT! Survive for +10 pts/2s!");
}

void GameModeManager::start_figment_hunt(CoopNetworkManager& net,
                                         EngineAdapter* adapter,
                                         const std::string& arena_level,
                                         float round_seconds,
                                         std::int64_t score_goal) {
    if (net.role() != NetworkRole::Host) return;

    if (mode_ != GameMode::FigmentHunt) {
        round_number_ = 0;
    }
    mode_ = GameMode::FigmentHunt;
    hunt_round_duration_sec_ = round_seconds;
    hunt_score_goal_ = std::max<std::int64_t>(50, score_goal);
    timer_sec_ = round_seconds;
    last_published_timer_ = static_cast<std::int64_t>(std::ceil(round_seconds));
    first_find_awarded_ = false;
    ++round_number_;

    // Discard any stale pickups from prior rounds
    (void)net.drain_collected_records();

    const auto& players = net.session().network_players();
    auto& g = net.session().global_sync_table();
    g.set("gamemode", std::string("figment_hunt"));
    g.set("arenaLevel", arena_level.empty() ? players[0].level_code : arena_level);
    g.set("roundNumber", round_number_);
    g.set("roundState", static_cast<std::int64_t>(RoundState::Active));
    g.set("timer", last_published_timer_);
    g.set("scoreGoal", hunt_score_goal_);
    g.set("winner", std::string(""));
    g.set("tagCooldown", static_cast<std::int64_t>(0));

    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (!players[i].connected) continue;
        auto& pst = net.session().player_sync_table(i);
        pst.set("isSeeker", false);
        pst.set("score", static_cast<std::int64_t>(0));
        pst.set("items", static_cast<std::int64_t>(0));
    }

    if (!arena_level.empty()) {
        bool any_other_level = false;
        for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
            if (players[i].connected && players[i].level_code != arena_level) {
                any_other_level = true;
                break;
            }
        }
        if (any_other_level) {
            net.broadcast_warp(arena_level, players[0].level_code != arena_level ? adapter : nullptr);
        }
    }
    net.send_chat("Figment Hunt Round #" + std::to_string(round_number_) + "! First to " +
                  std::to_string(hunt_score_goal_) + " pts wins (Figments +10, Cards/Vaults +25)!");
}

bool GameModeManager::start_active_mode_round(CoopNetworkManager& net, EngineAdapter* adapter) {
    if (net.role() != NetworkRole::Host) return false;
    const std::string lvl = net.session().network_players()[0].level_code;
    const GameMode active = current_mode(net);
    if (active == GameMode::HideAndSeek) {
        start_hide_and_seek(net, adapter, lvl.empty() ? "CAMA" : lvl, hide_duration_sec_, round_duration_sec_);
        return true;
    }
    if (active == GameMode::Tag) {
        start_tag(net, adapter, lvl, tag_round_duration_sec_);
        return true;
    }
    if (active == GameMode::FigmentHunt) {
        start_figment_hunt(net, adapter, lvl, hunt_round_duration_sec_, hunt_score_goal_);
        return true;
    }
    return false;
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
            if (adapter) {
                if (net.try_switch_local_character(cdef->id, *adapter)) {
                    net.send_chat("Switched character to " + cdef->display_name + "!");
                }
            } else {
                net.set_local_character(cdef->id, nullptr);
                net.send_chat("Switched character to " + cdef->display_name + "!");
            }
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

    if (cmd == "/tagstart") {
        std::string arena;
        iss >> arena;
        start_tag(net, adapter, arena);
        return true;
    }

    if (cmd == "/huntstart") {
        std::string arena;
        iss >> arena;
        start_figment_hunt(net, adapter, arena);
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
        if (net.role() != NetworkRole::Host) {
            if (adapter) adapter->show_hud_message("[psycoopdx] Only the Host can change the gamemode.");
            return true;
        }
        std::string m;
        if (iss >> m) {
            if (m == "coop") {
                set_mode(net, GameMode::Coop);
                net.send_chat("Mode switched to Co-op Campaign!");
            } else if (m == "hide_and_seek" || m == "hideseek") {
                set_mode(net, GameMode::HideAndSeek);
                net.send_chat("Mode switched to Hide & Seek! (Press F10 or /hidestart to start)");
            } else if (m == "tag") {
                set_mode(net, GameMode::Tag);
                net.send_chat("Mode switched to Psychic Tag! (Press F10 or /tagstart to start)");
            } else if (m == "figment_hunt" || m == "hunt") {
                set_mode(net, GameMode::FigmentHunt);
                net.send_chat("Mode switched to Figment Hunt! (Press F10 or /huntstart to start)");
            }
        }
        return true;
    }

    if (cmd == "/scores") {
        const auto& players = net.session().network_players();
        std::string summary = "Scores:";
        for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
            if (!players[i].connected) continue;
            summary += " " + players[i].display_name + "=" +
                       std::to_string(read_player_int(net, i, "score")) + "pts(" +
                       std::to_string(read_player_int(net, i, "wins")) + "W)";
        }
        net.send_chat(summary);
        return true;
    }

    if (cmd == "/resetscores") {
        reset_scores(net);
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

GameMode GameModeManager::current_mode(const CoopNetworkManager& net) const {
    auto val = net.session().global_sync_table().get("gamemode");
    if (val.has_value() && std::holds_alternative<std::string>(*val)) {
        const std::string& m = std::get<std::string>(*val);
        if (m == "hide_and_seek" || m == "hideseek") return GameMode::HideAndSeek;
        if (m == "tag") return GameMode::Tag;
        if (m == "figment_hunt" || m == "hunt") return GameMode::FigmentHunt;
        return GameMode::Coop;
    }
    return mode_;
}

void GameModeManager::tick(CoopNetworkManager& net, float dt_seconds) {
    if (net.role() != NetworkRole::Host) return;
    mode_ = current_mode(net);
    if (mode_ == GameMode::Coop) {
        tick_coop(net);
    } else if (mode_ == GameMode::HideAndSeek) {
        tick_hide_and_seek(net, dt_seconds);
    } else if (mode_ == GameMode::Tag) {
        tick_tag(net, dt_seconds);
    } else if (mode_ == GameMode::FigmentHunt) {
        tick_figment_hunt(net, dt_seconds);
    }
}

void GameModeManager::tick_coop(CoopNetworkManager& net) {
    auto pickups = net.drain_collected_records();
    if (pickups.empty()) return;
    for (const auto& rec : pickups) {
        if (rec.collector_index < kMaxPlayers) {
            add_player_int(net, rec.collector_index, "items", 1);
        }
        ++total_coop_collected_;
    }
    net.session().global_sync_table().set("coopCollected", total_coop_collected_);
}

void GameModeManager::tick_hide_and_seek(CoopNetworkManager& net, float dt_seconds) {
    // Drain unused collectible records so they don't accumulate
    (void)net.drain_collected_records();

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
        const std::int64_t sec_left = std::max<std::int64_t>(0, static_cast<std::int64_t>(std::ceil(timer_sec_)));
        if (sec_left != last_published_timer_) {
            last_published_timer_ = sec_left;
            g.set("timer", sec_left);
        }
        if (timer_sec_ <= 0.0f) {
            const auto& players = net.session().network_players();
            int connected_count = 0;
            for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
                if (players[i].connected) ++connected_count;
            }
            if (connected_count >= 2) {
                const std::uint8_t next_seeker = pick_next_rotated_player(net);
                last_seeker_index_ = next_seeker;
                ++round_number_;
                timer_sec_ = hide_duration_sec_;
                last_published_timer_ = static_cast<std::int64_t>(std::ceil(timer_sec_));
                g.set("roundNumber", round_number_);
                g.set("roundState", static_cast<std::int64_t>(RoundState::Hiding));
                g.set("timer", last_published_timer_);
                g.set("winner", std::string(""));
                for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
                    if (!players[i].connected) continue;
                    net.session().player_sync_table(i).set("isSeeker", i == next_seeker);
                    net.session().player_sync_table(i).set("tags", static_cast<std::int64_t>(0));
                }
                net.send_chat("Hide & Seek Round #" + std::to_string(round_number_) + "! " +
                              players[next_seeker].display_name + " is the Seeker!");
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

    const auto& players = net.session().network_players();
    if (timer_sec_ <= 0.0f) {
        for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
            if (players[i].connected && !is_player_seeker(net, i)) {
                add_player_int(net, i, "score", 250);
                add_player_int(net, i, "wins", 1);
            }
        }
        timer_sec_ = 10.0f;
        last_published_timer_ = 10;
        g.set("roundState", static_cast<std::int64_t>(RoundState::Ended));
        g.set("timer", static_cast<std::int64_t>(10));
        g.set("winner", std::string("HIDERS"));
        net.send_chat("Time's up! Hiders win (+250 pts each)!");
        return;
    }

    int connected_count = 0;
    int active_seekers = 0;
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (players[i].connected) {
            ++connected_count;
            if (is_player_seeker(net, i)) ++active_seekers;
        }
    }
    if (connected_count < 2) {
        for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
            if (players[i].connected) net.session().player_sync_table(i).set("isSeeker", false);
        }
        g.set("roundState", static_cast<std::int64_t>(RoundState::Waiting));
        return;
    }
    if (active_seekers == 0) {
        // Sole Seeker disconnected mid-round: promote a replacement Seeker so the round doesn't softlock
        const std::uint8_t repl = pick_next_rotated_player(net);
        last_seeker_index_ = repl;
        net.session().player_sync_table(repl).set("isSeeker", true);
        net.send_chat(players[repl].display_name + " is now the new Seeker!");
    }

    // Collect newly tagged victims before mutating isSeeker so a victim cannot chain-tag on the same tick
    std::vector<std::uint8_t> newly_tagged;
    for (std::uint8_t seeker = 0; seeker < kMaxPlayers; ++seeker) {
        if (!players[seeker].connected || !is_player_seeker(net, seeker)) continue;
        if (players[seeker].level_code.empty()) continue;
        const PlayerState& seeker_state = net.latest_player_state(seeker);

        for (std::uint8_t victim = 0; victim < kMaxPlayers; ++victim) {
            if (victim == seeker || !players[victim].connected) continue;
            if (is_player_seeker(net, victim)) continue;
            if (std::find(newly_tagged.begin(), newly_tagged.end(), victim) != newly_tagged.end()) continue;
            if (players[victim].level_code != players[seeker].level_code) continue;

            const PlayerState& victim_state = net.latest_player_state(victim);
            if (distance_3d(seeker_state.position, victim_state.position) <= tag_radius_) {
                newly_tagged.push_back(victim);
                add_player_int(net, seeker, "tags", 1);
                add_player_int(net, seeker, "score", 100);
                net.send_chat(players[seeker].display_name + " found " + players[victim].display_name +
                              " (+100 pts)! " + players[victim].display_name + " is now a Seeker!");
            }
        }
    }
    for (std::uint8_t victim : newly_tagged) {
        net.session().player_sync_table(victim).set("isSeeker", true);
    }

    int remaining_hiders = 0;
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (players[i].connected && !is_player_seeker(net, i)) {
            ++remaining_hiders;
        }
    }

    if (remaining_hiders == 0) {
        for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
            if (!players[i].connected) continue;
            if (i == last_seeker_index_ || read_player_int(net, i, "tags") > 0) {
                add_player_int(net, i, "score", 150);
                add_player_int(net, i, "wins", 1);
            }
        }
        timer_sec_ = 10.0f;
        last_published_timer_ = 10;
        g.set("roundState", static_cast<std::int64_t>(RoundState::Ended));
        g.set("timer", static_cast<std::int64_t>(10));
        g.set("winner", std::string("SEEKERS"));
        net.send_chat("All hiders found! Seekers win (+150 pts)!");
    }
}

void GameModeManager::tick_tag(CoopNetworkManager& net, float dt_seconds) {
    (void)net.drain_collected_records();

    const RoundState state = round_state(net);
    auto& g = net.session().global_sync_table();
    const auto& players = net.session().network_players();

    if (state == RoundState::Ended) {
        timer_sec_ -= dt_seconds;
        const std::int64_t sec_left = std::max<std::int64_t>(0, static_cast<std::int64_t>(std::ceil(timer_sec_)));
        if (sec_left != last_published_timer_) {
            last_published_timer_ = sec_left;
            g.set("timer", sec_left);
        }
        if (timer_sec_ <= 0.0f) {
            int connected_count = 0;
            for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
                if (players[i].connected) ++connected_count;
            }
            if (connected_count >= 2) {
                start_tag(net, nullptr, "", tag_round_duration_sec_);
            } else {
                for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
                    if (players[i].connected) net.session().player_sync_table(i).set("isSeeker", false);
                }
                g.set("roundState", static_cast<std::int64_t>(RoundState::Waiting));
            }
        }
        return;
    }

    if (state != RoundState::Active) {
        return;
    }

    int connected_count = 0;
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (players[i].connected) ++connected_count;
    }
    if (connected_count < 2) {
        for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
            if (players[i].connected) net.session().player_sync_table(i).set("isSeeker", false);
        }
        g.set("roundState", static_cast<std::int64_t>(RoundState::Waiting));
        return;
    }

    timer_sec_ -= dt_seconds;
    const std::int64_t sec_left = std::max<std::int64_t>(0, static_cast<std::int64_t>(std::ceil(timer_sec_)));
    if (sec_left != last_published_timer_) {
        last_published_timer_ = sec_left;
        g.set("timer", sec_left);
    }
    if (timer_sec_ <= 0.0f) {
        std::int64_t best_score = 0;
        const std::string winner_name = find_top_scorer_and_award_win(net, best_score);
        timer_sec_ = 10.0f;
        last_published_timer_ = 10;
        g.set("roundState", static_cast<std::int64_t>(RoundState::Ended));
        g.set("timer", static_cast<std::int64_t>(10));
        g.set("tagCooldown", static_cast<std::int64_t>(0));
        g.set("winner", winner_name);
        net.send_chat("Psychic Tag over! Winner: " + winner_name + " (" + std::to_string(best_score) + " pts)!");
        return;
    }

    // Award +10 survival pts every 2.0s to non-IT players in the same level as IT
    std::uint8_t it_holder = 0xFF;
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (players[i].connected && is_player_seeker(net, i)) {
            it_holder = i;
            break;
        }
    }
    if (it_holder == 0xFF) {
        // IT player disconnected mid-round: assign a new IT player with 2s grace shield
        it_holder = pick_next_rotated_player(net);
        last_seeker_index_ = it_holder;
        net.session().player_sync_table(it_holder).set("isSeeker", true);
        tag_cooldown_sec_ = 2.0f;
        last_published_cooldown_ = 2;
        g.set("tagCooldown", static_cast<std::int64_t>(2));
        net.send_chat(players[it_holder].display_name + " is now IT!");
    }
    if (it_holder != 0xFF) {
        survival_tick_accum_ += dt_seconds;
        if (survival_tick_accum_ >= 2.0f) {
            survival_tick_accum_ -= 2.0f;
            const std::string& it_lvl = players[it_holder].level_code;
            for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
                if (i == it_holder || !players[i].connected) continue;
                if (!it_lvl.empty() && players[i].level_code == it_lvl) {
                    add_player_int(net, i, "score", 10);
                }
            }
        }
    }

    if (tag_cooldown_sec_ > 0.0f) {
        tag_cooldown_sec_ = std::max(0.0f, tag_cooldown_sec_ - dt_seconds);
        const std::int64_t cd_sec = static_cast<std::int64_t>(std::ceil(tag_cooldown_sec_));
        if (cd_sec != last_published_cooldown_) {
            last_published_cooldown_ = cd_sec;
            g.set("tagCooldown", cd_sec);
        }
        return;
    }

    for (std::uint8_t it_idx = 0; it_idx < kMaxPlayers; ++it_idx) {
        if (!players[it_idx].connected || !is_player_seeker(net, it_idx)) continue;
        if (players[it_idx].level_code.empty()) continue;
        const PlayerState& it_state = net.latest_player_state(it_idx);

        for (std::uint8_t target = 0; target < kMaxPlayers; ++target) {
            if (target == it_idx || !players[target].connected) continue;
            if (players[target].level_code != players[it_idx].level_code) continue;

            if (distance_3d(it_state.position, net.latest_player_state(target).position) <= tag_radius_) {
                net.session().player_sync_table(it_idx).set("isSeeker", false);
                net.session().player_sync_table(target).set("isSeeker", true);
                add_player_int(net, it_idx, "tags", 1);
                add_player_int(net, it_idx, "score", 25);
                tag_cooldown_sec_ = 3.0f;
                last_published_cooldown_ = 3;
                g.set("tagCooldown", static_cast<std::int64_t>(3));
                net.send_chat(players[it_idx].display_name + " tagged " + players[target].display_name +
                              " (+25 pts)! " + players[target].display_name + " is now IT!");
                return;
            }
        }
    }
}

void GameModeManager::tick_figment_hunt(CoopNetworkManager& net, float dt_seconds) {
    const RoundState state = round_state(net);
    auto& g = net.session().global_sync_table();
    const auto& players = net.session().network_players();

    if (state == RoundState::Ended) {
        (void)net.drain_collected_records();
        timer_sec_ -= dt_seconds;
        const std::int64_t sec_left = std::max<std::int64_t>(0, static_cast<std::int64_t>(std::ceil(timer_sec_)));
        if (sec_left != last_published_timer_) {
            last_published_timer_ = sec_left;
            g.set("timer", sec_left);
        }
        if (timer_sec_ <= 0.0f) {
            int connected_count = 0;
            for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
                if (players[i].connected) ++connected_count;
            }
            if (connected_count >= 2) {
                start_figment_hunt(net, nullptr, "", hunt_round_duration_sec_, hunt_score_goal_);
            } else {
                g.set("roundState", static_cast<std::int64_t>(RoundState::Waiting));
            }
        }
        return;
    }

    if (state != RoundState::Active) {
        (void)net.drain_collected_records();
        return;
    }

    // Award live points for every collectible picked up by Host or any Client
    const auto pickups = net.drain_collected_records();
    for (const auto& rec : pickups) {
        if (rec.collector_index >= kMaxPlayers || !players[rec.collector_index].connected) continue;
        std::int64_t pts = collectible_points_for_name(rec.entity_name);
        std::string bonus_note;
        if (!first_find_awarded_) {
            first_find_awarded_ = true;
            pts += 15;
            bonus_note = " (FIRST FIND +15!)";
        }
        add_player_int(net, rec.collector_index, "items", 1);
        add_player_int(net, rec.collector_index, "score", pts);
        const std::int64_t total_sc = read_player_int(net, rec.collector_index, "score");
        net.send_chat(players[rec.collector_index].display_name + " +" + std::to_string(pts) +
                      " pts" + bonus_note + " (" + std::to_string(total_sc) + "/" +
                      std::to_string(hunt_score_goal_) + ")");

        if (total_sc >= hunt_score_goal_) {
            add_player_int(net, rec.collector_index, "wins", 1);
            timer_sec_ = 10.0f;
            last_published_timer_ = 10;
            g.set("roundState", static_cast<std::int64_t>(RoundState::Ended));
            g.set("timer", static_cast<std::int64_t>(10));
            g.set("winner", players[rec.collector_index].display_name);
            net.send_chat("Figment Hunt Champion: " + players[rec.collector_index].display_name +
                          " reached " + std::to_string(total_sc) + " pts!");
            return;
        }
    }

    timer_sec_ -= dt_seconds;
    const std::int64_t sec_left = std::max<std::int64_t>(0, static_cast<std::int64_t>(std::ceil(timer_sec_)));
    if (sec_left != last_published_timer_) {
        last_published_timer_ = sec_left;
        g.set("timer", sec_left);
    }

    if (timer_sec_ <= 0.0f) {
        std::int64_t best_score = 0;
        const std::string winner_name = find_top_scorer_and_award_win(net, best_score);
        timer_sec_ = 10.0f;
        last_published_timer_ = 10;
        g.set("roundState", static_cast<std::int64_t>(RoundState::Ended));
        g.set("timer", static_cast<std::int64_t>(10));
        g.set("winner", winner_name);
        net.send_chat("Figment Hunt time's up! Winner: " + winner_name +
                      " (" + std::to_string(best_score) + " pts)!");
    }
}

} // namespace psycoop
