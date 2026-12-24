// Capture the Brain and Psi-Ball Dodgeball, and the round handling the newer modes share.
#include "mods/gamemode_helpers.h"
#include "mods/world_registry.h"

namespace psycoop {

namespace {

constexpr float kJarRadius = 170.0f;      // to take a brain or bring one home
constexpr float kGuardRadius = 155.0f;    // to stop a thief
constexpr float kBrainSafeSec = 2.0f;     // a thief's head start
constexpr float kStoppedSafeSec = 3.0f;   // before it can be taken again after that
constexpr float kBrainLiesSec = 15.0f;    // before a dropped brain goes back by itself
constexpr float kOvertimeSec = 60.0f;     // after a tie
constexpr float kDodgeSafeSec = 1.5f;     // one blast can't count twice

std::string brain_key(int team, const char* what) { return "brain" + std::to_string(team) + what; }

float flat_distance(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

} // namespace

void GameModeManager::begin_round(CoopNetworkManager& net, GameMode mode, const std::string& level, float seconds,
                                  std::int64_t goal) {
    if (mode_ != mode) round_number_ = 0;
    mode_ = mode;
    pending_arena_reanchor_level_.clear();
    timer_sec_ = seconds;
    last_published_timer_ = static_cast<std::int64_t>(std::ceil(seconds));
    ++round_number_;

    auto& g = net.session().global_sync_table();
    g.set("gamemode", builtin_modes()[static_cast<std::size_t>(mode)].id);
    g.set("arenaLevel", level);
    g.set("roundState", static_cast<std::int64_t>(RoundState::Active));
    g.set("roundNumber", round_number_);
    g.set("timer", last_published_timer_);
    g.set("scoreGoal", goal);
    g.set("winner", std::string());
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (!mode_player(net, i)) continue;
        auto& pst = net.session().player_sync_table(i);
        pst.set("isSeeker", false);
        pst.set("isCaught", false);
        pst.set("score", std::int64_t{0});
        pst.set("tags", std::int64_t{0});
    }
}

void GameModeManager::end_round(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& winner,
                                const std::string& chat) {
    restore_bounty_friendly_fire(net, adapter);
    auto& g = net.session().global_sync_table();
    g.set("winner", winner);
    g.set("roundState", static_cast<std::int64_t>(RoundState::Ended));
    timer_sec_ = 10.0f;
    last_published_timer_ = 10;
    g.set("timer", std::int64_t{10});
    net.send_chat(chat);
}

void GameModeManager::run_clock(CoopNetworkManager& net, float dt_seconds) {
    timer_sec_ = std::max(0.0f, timer_sec_ - dt_seconds);
    const auto left = static_cast<std::int64_t>(std::ceil(timer_sec_));
    if (left == last_published_timer_) return;
    last_published_timer_ = left;
    net.session().global_sync_table().set("timer", left);
}

bool GameModeManager::between_rounds(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter) {
    if (round_state(net) != RoundState::Ended) return false;
    run_clock(net, dt_seconds);
    if (timer_sec_ > 0.0f) return true;
    int here = 0;
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) here += mode_player(net, i) ? 1 : 0;
    if (here < 2) {
        net.session().global_sync_table().set("roundState", static_cast<std::int64_t>(RoundState::Waiting));
        return true;
    }
    const std::string level = play_level(net);
    if (mode_ == GameMode::CaptureBrain) start_capture_brain(net, adapter, level, brain_round_duration_sec_);
    else if (mode_ == GameMode::Dodgeball) start_dodgeball(net, adapter, level, dodge_round_duration_sec_);
    else start_scavenger_hunt(net, adapter);
    return true;
}

bool GameModeManager::too_few_players(CoopNetworkManager& net, EngineAdapter* adapter) {
    int here = 0;
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) here += mode_player(net, i) ? 1 : 0;
    if (here >= 2) return false;
    restore_bounty_friendly_fire(net, adapter);
    clear_brains(net);
    clear_hunt(net);
    auto& g = net.session().global_sync_table();
    g.set("roundState", static_cast<std::int64_t>(RoundState::Waiting));
    g.set("timer", std::int64_t{0});
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (mode_player(net, i)) net.session().player_sync_table(i).set("isCaught", false);
    }
    net.send_chat("The round stopped, because it needs at least 2 players.");
    return true;
}

void GameModeManager::force_friendly_fire(CoopNetworkManager& net, EngineAdapter* adapter) {
    if (!bounty_ff_override_active_) {
        bounty_saved_ff_ = net.friendly_fire();
        bounty_ff_override_active_ = true;
    }
    net.set_friendly_fire(true, adapter);
}

// --- Capture the Brain ---

void GameModeManager::clear_brains(CoopNetworkManager& net) {
    brain_overtime_ = false;
    net.session().global_sync_table().set("overtime", false);
    brains_.fill({});
    brain_placed_mask_ = 0;
    for (int team = 1; team <= 2; ++team) net.session().global_sync_table().set(brain_key(team, "Carrier"), std::int64_t{-1});
}

void GameModeManager::publish_brain(CoopNetworkManager& net, int team) {
    const Brain& b = brains_[static_cast<std::size_t>(team)];
    auto& g = net.session().global_sync_table();
    g.set(brain_key(team, "X"), static_cast<double>(b.at.x));
    g.set(brain_key(team, "Y"), static_cast<double>(b.at.y));
    g.set(brain_key(team, "Z"), static_cast<double>(b.at.z));
    g.set(brain_key(team, "JarX"), static_cast<double>(b.jar.x));
    g.set(brain_key(team, "JarY"), static_cast<double>(b.jar.y));
    g.set(brain_key(team, "JarZ"), static_cast<double>(b.jar.z));
    g.set(brain_key(team, "Home"), b.home);
    g.set(brain_key(team, "Carrier"), b.carrier < kMaxPlayers ? static_cast<std::int64_t>(b.carrier) : std::int64_t{-1});
}

void GameModeManager::send_brain_home(CoopNetworkManager& net, int team) {
    Brain& b = brains_[static_cast<std::size_t>(team)];
    b.at = b.jar;
    b.carrier = 0xFF;
    b.home = true;
    b.lying_sec = 0.0f;
    publish_brain(net, team);
}

void GameModeManager::place_jars(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& level) {
    rebuild_koth_zones(net, adapter, level);
    // The two spots closest to 45 m apart: far enough for a chase, near enough to find
    constexpr float kApart = 4500.0f;
    std::size_t one = 0, two = 1;
    float best = 1e9f;
    for (std::size_t a = 0; a < koth_zones_.size(); ++a) {
        for (std::size_t b = a + 1; b < koth_zones_.size(); ++b) {
            const float off = std::fabs(flat_distance(koth_zones_[a], koth_zones_[b]) - kApart);
            if (off < best) {
                best = off;
                one = a;
                two = b;
            }
        }
    }
    if (round_rng_() % 2) std::swap(one, two);
    brains_.fill({});
    brains_[1].jar = koth_zones_[one];
    brains_[2].jar = koth_zones_[two];
    brain_placed_mask_ = 0;
    for (int team = 1; team <= 2; ++team) {
        brains_[static_cast<std::size_t>(team)].safe_sec = 3.0f;   // time to get your bearings
        send_brain_home(net, team);
    }
}

void GameModeManager::start_capture_brain(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& arena_level,
                                          float round_seconds) {
    if (net.role() != NetworkRole::Host || nobody_to_play(net, adapter)) return;
    brain_round_duration_sec_ = std::clamp(round_seconds, 60.0f, 600.0f);
    const std::string level = arena_level.empty() ? anchor_level(net) : arena_level;
    const auto goal = static_cast<std::int64_t>(settings_[BrainGoal]);
    begin_round(net, GameMode::CaptureBrain, level, brain_round_duration_sec_, goal);
    reset_hits(net);
    force_friendly_fire(net, adapter);   // teammates still can't hurt each other
    brain_overtime_ = false;
    net.session().global_sync_table().set("overtime", false);
    place_jars(net, adapter, level);
    gather_in_arena(net, adapter, arena_level, true);
    net.send_chat("Capture the Brain Round #" + std::to_string(round_number_) +
                  "! Carry the other team's brain to your own jar. First to " + std::to_string(goal) + " wins!");
}

void GameModeManager::tick_capture_brain(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter) {
    (void)net.drain_collected_records();
    if (between_rounds(net, dt_seconds, adapter) || round_state(net) != RoundState::Active) return;
    if (too_few_players(net, adapter) || !pending_arena_reanchor_level_.empty() || !teams_on(net)) return;
    run_clock(net, dt_seconds);

    const auto& players = net.session().network_players();
    const std::string arena = play_level(net);
    const auto playing = [&](std::uint8_t p) {
        return mode_player(net, p) && net.has_player_state(p) && (arena.empty() || WorldRegistry::same_map(players[p].level_code, arena));
    };
    // Everyone starts next to their own jar, also those who load in late
    for (std::uint8_t p = 0; p < kMaxPlayers; ++p) {
        const std::uint32_t bit = 1u << p;
        if (!mode_player(net, p)) brain_placed_mask_ &= ~bit;
        const int team = team_of(net, p);
        if (!playing(p) || team == 0 || (brain_placed_mask_ & bit)) continue;
        brain_placed_mask_ |= bit;
        const Vec3& jar = brains_[static_cast<std::size_t>(team)].jar;
        const float angle = static_cast<float>(p) * 6.2831853f / static_cast<float>(kMaxPlayers);
        net.move_player_to(p, Vec3{jar.x + std::cos(angle) * 80.0f, jar.y + 25.0f, jar.z + std::sin(angle) * 80.0f}, adapter);
    }

    std::array<bool, kMaxPlayers> knocked_out{};
    for (std::uint8_t p = 0; p < kMaxPlayers; ++p) {
        const bool downed = is_player_downed(net, p) || knocked_down_[p];
        knocked_out[p] = downed || net.down_count(p) != br_down_count_[p];
        br_down_count_[p] = net.down_count(p);
    }

    for (int team = 1; team <= 2 && timer_sec_ > 0.0f; ++team) {
        Brain& b = brains_[static_cast<std::size_t>(team)];
        const int thieves = 3 - team;
        const std::string brain = std::string(team_name(team)) + " brain";
        b.safe_sec = std::max(0.0f, b.safe_sec - dt_seconds);
        const auto near = [&](int side, float radius) {
            return nearest_player(net, b.at, radius, [&](std::uint8_t p) {
                return playing(p) && team_of(net, p) == side && !knocked_out[p];
            });
        };
        if (b.carrier < kMaxPlayers) {
            const std::uint8_t thief = b.carrier;
            if (!playing(thief) || team_of(net, thief) != thieves) {
                send_brain_home(net, team);
                net.send_chat("The " + brain + " is back in its jar.");
                continue;
            }
            const std::string& name = players[thief].display_name;
            if (knocked_out[thief]) {   // it stays where they were, for anyone to reach first
                b.carrier = 0xFF;
                b.lying_sec = 0.0f;
                publish_brain(net, team);
                net.send_chat(name + " dropped the " + brain + "!");
                continue;
            }
            b.at = net.latest_player_state(thief).position;
            const std::uint8_t guard = b.safe_sec > 0.0f ? std::uint8_t{0xFF} : near(team, kGuardRadius);
            if (guard < kMaxPlayers) {
                add_player_int(net, guard, "tags", 1);
                send_brain_home(net, team);
                b.safe_sec = kStoppedSafeSec;
                net.send_chat(players[guard].display_name + " stopped " + name + ". The " + brain + " is safe!");
            } else if (inside_marker(b.at, brains_[static_cast<std::size_t>(thieves)].jar, kJarRadius)) {
                add_player_int(net, thief, "score", 1);
                send_brain_home(net, team);
                publish_team_scores(net);
                net.send_chat(name + " captured the " + brain + "!  RED " + std::to_string(team_score(net, 1)) + " - " +
                              std::to_string(team_score(net, 2)) + " BLUE");
                if (brain_overtime_ || team_score(net, thieves) >= static_cast<std::int64_t>(settings_[BrainGoal])) timer_sec_ = 0.0f;
            }
            continue;
        }
        if (!b.home) {
            b.lying_sec += dt_seconds;
            const std::uint8_t guard = near(team, kGuardRadius);
            if (guard < kMaxPlayers || b.lying_sec >= kBrainLiesSec) {
                send_brain_home(net, team);
                net.send_chat("The " + brain + " is back in its jar" +
                              (guard < kMaxPlayers ? ", thanks to " + players[guard].display_name : std::string()) + ".");
                continue;
            }
        }
        if (b.safe_sec > 0.0f) continue;
        const std::uint8_t thief = near(thieves, kJarRadius);
        if (thief >= kMaxPlayers) continue;
        b.carrier = thief;
        b.home = false;
        b.safe_sec = kBrainSafeSec;
        publish_brain(net, team);
        net.send_chat(players[thief].display_name + " has the " + brain + "!");
    }

    if (timer_sec_ > 0.0f) return;
    if (!brain_overtime_ && team_score(net, 1) == team_score(net, 2)) {
        brain_overtime_ = true;
        timer_sec_ = kOvertimeSec;
        run_clock(net, 0.0f);
        net.session().global_sync_table().set("overtime", true);
        net.send_chat("It's a tie! One more minute, and the next brain wins!");
        return;
    }
    std::int64_t best = 0;
    const std::string winner = find_top_scorer_and_award_win(net, best);
    for (int team = 1; team <= 2; ++team) send_brain_home(net, team);
    end_round(net, adapter, winner, "Capture the Brain over! Winner: " + winner + " (" + std::to_string(best) +
              (best == 1 ? " brain)!" : " brains)!"));
}

// --- Psi-Ball Dodgeball ---

void GameModeManager::start_dodgeball(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& arena_level,
                                      float round_seconds) {
    if (net.role() != NetworkRole::Host || nobody_to_play(net, adapter)) return;
    dodge_round_duration_sec_ = std::clamp(round_seconds, 30.0f, 600.0f);
    const std::string level = arena_level.empty() ? anchor_level(net) : arena_level;
    begin_round(net, GameMode::Dodgeball, level, dodge_round_duration_sec_, 0);
    dodge_safe_sec_.fill(3.0f);
    reset_hits(net);
    force_friendly_fire(net, adapter);
    const auto lives = static_cast<std::int64_t>(settings_[DodgeLives]);
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (mode_player(net, i)) net.session().player_sync_table(i).set("dodgeLives", lives);
    }
    capture_round_roster(net);
    gather_in_arena(net, adapter, arena_level, false);
    net.send_chat("Psi-Ball Dodgeball Round #" + std::to_string(round_number_) + "! Hit the others with PSI Blasts and punches. " +
                  std::to_string(lives) + (lives == 1 ? " hit" : " hits") + " and you're out!");
}

void GameModeManager::tick_dodgeball(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter) {
    (void)net.drain_collected_records();
    if (between_rounds(net, dt_seconds, adapter) || round_state(net) != RoundState::Active) return;
    if (too_few_players(net, adapter)) return;
    run_clock(net, dt_seconds);

    const auto& players = net.session().network_players();
    const auto before = br_hit_by_;
    track_hits(net, dt_seconds);
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        dodge_safe_sec_[i] = std::max(0.0f, dodge_safe_sec_[i] - dt_seconds);
        if (!mode_player(net, i) || is_player_caught(net, i)) continue;
        auto& pst = net.session().player_sync_table(i);
        // Someone let in during the round, because too few of the others were left
        if (read_player_int(net, i, "dodgeLives") <= 0) pst.set("dodgeLives", std::int64_t{1});
        const std::uint8_t by = br_attacker_[i];
        if (before[i] == br_hit_by_[i] || by >= kMaxPlayers || dodge_safe_sec_[i] > 0.0f || same_team(net, i, by)) continue;
        dodge_safe_sec_[i] = kDodgeSafeSec;
        const std::int64_t left = read_player_int(net, i, "dodgeLives") - 1;
        pst.set("dodgeLives", left);
        add_player_int(net, by, "score", 10);
        add_player_int(net, by, "tags", 1);
        if (left <= 0) pst.set("isCaught", true);
        net.send_chat(players[by].display_name + " hit " + players[i].display_name +
                      (left <= 0 ? ". " + players[i].display_name + " is OUT!"
                                 : " (" + std::to_string(left) + " left)"));
    }

    // Whoever has hits left. The most of them wins when time runs out.
    const bool teams = teams_on(net);
    std::array<std::int64_t, 3> team_left{};
    std::vector<std::uint8_t> in;
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (!mode_player(net, i) || is_player_caught(net, i)) continue;
        in.push_back(i);
        team_left[static_cast<std::size_t>(team_of(net, i))] += read_player_int(net, i, "dodgeLives");
    }
    const bool decided = teams ? team_left[1] == 0 || team_left[2] == 0 : in.size() <= 1;
    if (!decided && timer_sec_ > 0.0f) return;

    std::string winner;
    if (teams) {
        for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
            const int team = mode_player(net, i) ? team_of(net, i) : 0;
            if (team != 0 && team_left[static_cast<std::size_t>(team)] > 0 &&
                team_left[static_cast<std::size_t>(team)] >= team_left[static_cast<std::size_t>(3 - team)]) {
                add_player_int(net, i, "wins", 1);
            }
        }
        winner = team_left[1] + team_left[2] == 0 ? "NO ONE" : team_left[1] == team_left[2] ? "TIE: RED & BLUE"
               : std::string(team_name(team_left[1] > team_left[2] ? 1 : 2)) + " TEAM";
    } else {
        std::int64_t most = 0;
        for (const std::uint8_t i : in) most = std::max(most, read_player_int(net, i, "dodgeLives"));
        for (const std::uint8_t i : in) {
            if (read_player_int(net, i, "dodgeLives") < most) continue;
            add_player_int(net, i, "wins", 1);
            winner += (winner.empty() ? "" : " & ") + players[i].display_name;
        }
        if (winner.empty()) winner = "NO ONE";
    }
    end_round(net, adapter, winner, "Psi-Ball Dodgeball over! Winner: " + winner + "!");
}

} // namespace psycoop
