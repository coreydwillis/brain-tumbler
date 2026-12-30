// Web Busters: everyone has the Cobweb Duster and a first-person view, and the most cobwebs wins.
//
// The host decides everything that counts. It keeps the list of places a web can be, which of them have
// one, and who gets it when two players dust it at once: whoever's claim it reads first. A guest only ever
// says which web it dusted. The webs are the mode's own, so none of this touches the story's cobwebs.
#include "mods/gamemode_helpers.h"
#include "mods/world_registry.h"

#include <random>

namespace psycoop {

namespace {

constexpr float kMapReach = 60000.0f;      // further than any of these maps is wide
constexpr float kClaimSlack = 700.0f;      // a player's last known place can be behind where they are
constexpr float kClaimGapSec = 0.25f;      // a little under how long dusting takes
constexpr float kWebBackSec = 1.5f;        // before a new web comes after one is taken
constexpr float kWebClearance = 500.0f;    // a new web isn't put right in front of someone, if it can be helped
constexpr float kNoSpotsSec = 12.0f;       // how long to wait for a player's game to find places
constexpr std::size_t kMaxSpotText = 960;  // a shared text is cut at 1024

std::string text_of(const SyncTable& table, const char* key) {
    const auto v = table.get(key);
    return v && std::holds_alternative<std::string>(*v) ? std::get<std::string>(*v) : std::string();
}

float apart(const Vec3& a, const Vec3& b) {
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x * x + y * y + z * z);
}

} // namespace

const std::array<const char*, GameModeManager::kWebMapCount>& GameModeManager::web_maps() {
    // Every map that has cobwebs of its own, so its files have the cobweb's model
    static const std::array<const char*, kWebMapCount> kMaps = {
        "BBLT", "BBA2", "SACU", "NIMP", "MIFL", "MILL", "LOMA", "MMI1", "MMI2", "THMS", "WWMA", "BVRB", "MCTC"};
    return kMaps;
}

bool GameModeManager::is_web_map(const std::string& level) {
    return std::any_of(web_maps().begin(), web_maps().end(), [&](const char* m) { return level == m; });
}

bool GameModeManager::is_web_trial_map(const std::string& level) {
    const auto* world = WorldRegistry::find_by_code(level);
    return world && !is_web_map(world->code);
}

bool GameModeManager::valid_web_trial_spots(const std::vector<WebSpot>& spots) {
    if (spots.size() < kMinWebTrialSpots || spots.size() > kMaxWebSpots) return false;
    for (std::size_t i = 0; i < spots.size(); ++i) {
        if (spots[i].on_wall) return false;
        const auto& p = spots[i].pos;
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) ||
            std::fabs(p.x) > 1.0e6f || std::fabs(p.y) > 1.0e6f || std::fabs(p.z) > 1.0e6f) return false;
        for (std::size_t j = 0; j < i; ++j) {
            if (apart(spots[i].pos, spots[j].pos) < 140.0f) return false;
        }
    }
    return true;
}

std::string GameModeManager::web_spots_text(const std::vector<WebSpot>& spots) {
    std::string out;
    for (std::size_t i = 0; i < spots.size() && i < kMaxWebSpots; ++i) {
        const WebSpot& s = spots[i];
        char item[96];
        if (s.on_wall) {
            std::snprintf(item, sizeof(item), "%.0f,%.0f,%.0f,%.0f,%.0f,%.0f", s.pos.x, s.pos.y, s.pos.z, s.turn.x, s.turn.y, s.turn.z);
        } else {
            std::snprintf(item, sizeof(item), "%.0f,%.0f,%.0f", s.pos.x, s.pos.y, s.pos.z);
        }
        if (out.size() + std::string(item).size() + 1 > kMaxSpotText) break;
        out += (out.empty() ? "" : ";") + std::string(item);
    }
    return out;
}

std::vector<WebSpot> GameModeManager::read_web_spots(const std::string& text) {
    std::vector<WebSpot> out;
    std::istringstream list(text);
    std::string item;
    while (std::getline(list, item, ';')) {
        WebSpot s;
        const int n = std::sscanf(item.c_str(), "%f,%f,%f,%f,%f,%f", &s.pos.x, &s.pos.y, &s.pos.z, &s.turn.x, &s.turn.y, &s.turn.z);
        if ((n != 3 && n != 6) || out.size() >= kMaxWebSpots) return {};
        s.on_wall = n == 6;
        for (const float v : {s.pos.x, s.pos.y, s.pos.z}) {
            if (!std::isfinite(v) || std::fabs(v) > 1.0e6f) return {};
        }
        for (const float v : {s.turn.x, s.turn.y, s.turn.z}) {
            if (!std::isfinite(v) || std::fabs(v) > 720.0f) return {};
        }
        out.push_back(s);
    }
    return out;
}

std::vector<WebSpot> GameModeManager::web_spots(const CoopNetworkManager& net) {
    return read_web_spots(text_of(net.session().global_sync_table(), "webSpots"));
}

std::uint32_t GameModeManager::webs_up(const CoopNetworkManager& net) {
    const auto v = net.session().global_sync_table().get("webUp");
    return v && std::holds_alternative<std::int64_t>(*v) ? static_cast<std::uint32_t>(std::get<std::int64_t>(*v)) : 0u;
}

void GameModeManager::offer_web_spots(CoopNetworkManager& net, const std::vector<WebSpot>& spots) {
    const std::uint8_t me = net.local_global_index();
    const auto v = net.session().global_sync_table().get("roundNumber");
    const std::int64_t round = v && std::holds_alternative<std::int64_t>(*v) ? std::get<std::int64_t>(*v) : 0;
    const std::string out = std::to_string(round) + " " + net.session().network_players()[me].level_code + " " + web_spots_text(spots);
    auto& mine = net.session().player_sync_table(me);
    if (text_of(mine, "webOffer") != out) mine.set("webOffer", out);
}

void GameModeManager::claim_web(CoopNetworkManager& net, int spot) {
    auto& mine = net.session().player_sync_table(net.local_global_index());
    const auto v = net.session().global_sync_table().get("roundNumber");
    const std::int64_t round = v && std::holds_alternative<std::int64_t>(*v) ? std::get<std::int64_t>(*v) : 0;
    // The last three, newest first, since only the latest value is sure to arrive
    std::int64_t of = 0, count = 0;
    int a = -1, b = -1, c = -1;
    std::istringstream before(text_of(mine, "webTake"));
    if (!(before >> of >> count >> a >> b >> c) || of != round) {
        count = 0;
        a = b = -1;
    }
    mine.set("webTake", std::to_string(round) + " " + std::to_string(count + 1) + " " + std::to_string(spot) + " " +
                            std::to_string(a) + " " + std::to_string(b));
}

void GameModeManager::clear_webs(CoopNetworkManager& net) {
    webs_ = {};
    auto& g = net.session().global_sync_table();
    if (text_of(g, "webSpots").empty() && webs_up(net) == 0) return;
    g.set("webSpots", std::string());
    g.set("webUp", std::int64_t{0});
}

std::string GameModeManager::next_web_map(const std::string& here, bool stay) {
    if (stay && is_web_map(here)) return here;
    web_deck_.erase(std::remove(web_deck_.begin(), web_deck_.end(), here), web_deck_.end());
    if (web_deck_.empty()) {
        for (const char* map : web_maps()) {
            if (here != map) web_deck_.emplace_back(map);
        }
        std::shuffle(web_deck_.begin(), web_deck_.end(), round_rng_);
    }
    const std::string next = web_deck_.back();
    web_deck_.pop_back();
    return next;
}

void GameModeManager::start_web_busters(CoopNetworkManager& net, EngineAdapter* adapter, const std::string& arena_level,
                                        float round_seconds) {
    if (net.role() != NetworkRole::Host || nobody_to_play(net, adapter)) return;
    web_round_duration_sec_ = std::clamp(round_seconds, 30.0f, 600.0f);
    // Other registered maps can be tried explicitly. Automatic rotation stays
    // on the authored maps until a trial has enough reachable floor spots.
    const std::string here = arena_level.empty() ? anchor_level(net) : arena_level;
    const std::string level = !arena_level.empty() && is_web_trial_map(arena_level)
        ? WorldRegistry::find_by_code(arena_level)->code
        : next_web_map(is_web_map(here) ? here : "", true);
    begin_round(net, GameMode::WebBusters, level, web_round_duration_sec_, 0);
    clear_webs(net);
    web_waiting_ = true;
    web_wait_sec_ = 0.0f;
    web_offer_seen_sec_ = -1.0f;
    begin_start_hold(net);
    gather_in_arena(net, adapter, level, true);
    net.send_chat("Web Busters Round #" + std::to_string(round_number_) + " in " + WorldRegistry::friendly_name(level) +
                  "! Aim at a cobweb and hold the left mouse button or the right trigger to dust it. The most webs wins.");
}

// Puts a web on a free spot, not where the last one was. Away from players if it can be.
bool GameModeManager::put_up_web(const CoopNetworkManager& net, int not_here) {
    std::vector<std::size_t> open, clear;
    for (std::size_t i = 0; i < webs_.spots.size(); ++i) {
        if ((webs_.up >> i & 1u) != 0 || static_cast<int>(i) == not_here) continue;
        open.push_back(i);
        bool too_close = false;
        for (std::uint8_t p = 0; p < kMaxPlayers; ++p) {
            too_close = too_close || (mode_player(net, p) && net.has_player_state(p) &&
                            apart(net.latest_player_state(p).position, webs_.spots[i].pos) < kWebClearance);
        }
        if (!too_close) clear.push_back(i);
    }
    const auto& from = clear.empty() ? open : clear;
    if (from.empty()) {
        // A tiny room may have only one reachable spot. Reuse it after the
        // normal respawn delay so the round can continue.
        if (webs_.spots.size() == 1 && not_here == 0 && webs_.up == 0) {
            webs_.up = 1u;
            return true;
        }
        return false;
    }
    webs_.up |= 1u << from[round_rng_() % from.size()];
    return true;
}

void GameModeManager::use_web_spots(CoopNetworkManager& net, const std::vector<WebSpot>& spots) {
    webs_ = {};
    web_waiting_ = false;
    webs_.spots = spots;
    // At least a third of the places stay free, so there's somewhere for the next web
    const std::size_t most = std::max<std::size_t>(1, spots.size() * 2 / 3);
    const std::size_t out = std::min(most, static_cast<std::size_t>(settings_[WebCount]));
    for (std::size_t i = 0; i < out; ++i) put_up_web(net, -1);
    auto& g = net.session().global_sync_table();
    g.set("webSpots", web_spots_text(spots));
    g.set("webUp", static_cast<std::int64_t>(webs_.up));
}

void GameModeManager::find_web_spots(CoopNetworkManager& net, float dt_seconds, const std::string& arena) {
    const auto& players = net.session().network_players();
    web_wait_sec_ += dt_seconds;
    // Places the host marked with /markspot come first
    if (const std::vector<Vec3> marked = marked_spots(arena); !is_web_trial_map(arena) && marked.size() >= 4) {
        std::vector<WebSpot> spots;
        for (const Vec3& p : marked) spots.push_back({Vec3{p.x, p.y + 80.0f, p.z}, Vec3{}, false});
        use_web_spots(net, spots);
        return;
    }
    std::vector<WebSpot> best;
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        // Trial geometry must come from the host local collision scan.
        if (is_web_trial_map(arena) && i != net.local_global_index()) continue;
        if (!mode_player(net, i) || !net.has_player_state(i) || players[i].level_code != arena) continue;
        std::istringstream offer(text_of(net.session().player_sync_table(i), "webOffer"));
        std::int64_t round = 0;
        std::string level, list;
        if (!(offer >> round >> level >> list) || round != round_number_ || level != arena) continue;
        const std::vector<WebSpot> spots = read_web_spots(list);
        if (is_web_trial_map(arena) && !valid_web_trial_spots(spots)) continue;
        const Vec3 there = net.latest_player_state(i).position;
        if (spots.size() <= best.size() || std::any_of(spots.begin(), spots.end(), [&](const WebSpot& s) { return apart(s.pos, there) > kMapReach; })) continue;
        best = spots;
    }
    // Let other clients finish scanning and publish improvements before
    // choosing. This also covers a sparse first scan in a small room.
    if (!best.empty() && web_offer_seen_sec_ < 0.0f) web_offer_seen_sec_ = web_wait_sec_;
    if (!best.empty() && (best.size() == kMaxWebSpots || web_wait_sec_ - web_offer_seen_sec_ >= 3.5f ||
                          web_wait_sec_ >= kNoSpotsSec)) {
        use_web_spots(net, best);
        return;
    }
    if (web_wait_sec_ < kNoSpotsSec) return;
    if (is_web_trial_map(arena)) return;
    // No geometry was reported. The known start is reachable; arbitrary
    // offsets can put webs outside small rooms or behind walls.
    use_web_spots(net, {{Vec3{race_start_.x, race_start_.y + 80.0f, race_start_.z}, Vec3{}, false}});
}

void GameModeManager::take_claimed_webs(CoopNetworkManager& net, float dt_seconds, const std::string& arena) {
    const auto& players = net.session().network_players();
    // From a different player first each time, so a tie isn't always the same player's
    const std::size_t first = round_rng_() % kMaxPlayers;
    for (std::size_t n = 0; n < kMaxPlayers; ++n) {
        const auto p = static_cast<std::uint8_t>((first + n) % kMaxPlayers);
        webs_.wait[p] = std::max(0.0f, webs_.wait[p] - dt_seconds);
        if (!mode_player(net, p)) {
            webs_.seen[p] = 0;   // the slot can go to someone new
            continue;
        }
        if (webs_.wait[p] > 0.0f || !net.has_player_state(p) || players[p].level_code != arena || is_player_downed(net, p)) continue;
        std::istringstream claim(text_of(net.session().player_sync_table(p), "webTake"));
        std::int64_t round = 0, count = 0;
        std::array<int, 3> spot{-1, -1, -1};
        if (!(claim >> round >> count >> spot[0] >> spot[1] >> spot[2]) || round != round_number_ || count < 1) continue;
        if (count < webs_.seen[p]) webs_.seen[p] = count - 1;   // their game started again
        if (count == webs_.seen[p]) continue;
        webs_.seen[p] = std::max(webs_.seen[p] + 1, count - 2);   // the oldest one still listed
        const int web = spot[static_cast<std::size_t>(count - webs_.seen[p])];
        if (web < 0 || web >= static_cast<int>(webs_.spots.size()) || (webs_.up >> web & 1u) == 0) continue;
        if (apart(net.latest_player_state(p).position, webs_.spots[static_cast<std::size_t>(web)].pos) > kWebReach + kClaimSlack) continue;
        webs_.up &= ~(1u << web);
        webs_.coming.push_back({kWebBackSec, web});
        webs_.wait[p] = kClaimGapSec;
        webs_.reached[p] = web_elapsed_sec_;
        add_player_int(net, p, "score", 1);
    }
    for (auto& next : webs_.coming) next.first -= dt_seconds;
    while (!webs_.coming.empty() && webs_.coming.front().first <= 0.0f) {
        const int last = webs_.coming.front().second;
        webs_.coming.erase(webs_.coming.begin());
        put_up_web(net, last);
    }
    if (webs_.up != webs_up(net)) net.session().global_sync_table().set("webUp", static_cast<std::int64_t>(webs_.up));
}

void GameModeManager::finish_web_busters(CoopNetworkManager& net, EngineAdapter* adapter) {
    // On a tie, whoever got to that number first
    std::uint8_t winner = 0xFF;
    std::int64_t best = 0;
    bool tied = false;
    for (std::uint8_t p = 0; p < kMaxPlayers; ++p) {
        if (!mode_player(net, p)) continue;
        const std::int64_t webs = read_player_int(net, p, "score");
        if (webs <= 0 || webs < best) continue;
        if (webs == best) {
            tied = true;
            if (webs_.reached[p] >= webs_.reached[winner]) continue;
        } else {
            tied = false;
        }
        best = webs;
        winner = p;
    }
    clear_webs(net);
    if (winner == 0xFF) {
        end_round(net, adapter, "NO ONE", "Time's up, and nobody dusted a single web!");
        return;
    }
    add_player_int(net, winner, "wins", 1);
    const std::string& name = net.session().network_players()[winner].display_name;
    end_round(net, adapter, name, name + " wins with " + std::to_string(best) + (best == 1 ? " web" : " webs") +
                                      (tied ? ". It was a tie, and they reached that many first!" : "!"));
}

void GameModeManager::tick_web_busters(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter) {
    (void)net.drain_collected_records();
    if (between_rounds(net, dt_seconds, adapter) || round_state(net) != RoundState::Active) return;
    if (too_few_players(net, adapter)) return;
    const std::string arena = text_of(net.session().global_sync_table(), "arenaLevel");
    // The webs are up during the countdown, so nobody waits for them after GO
    if (web_waiting_ && race_start_known_) find_web_spots(net, dt_seconds, arena);
    if (web_waiting_ && race_start_known_ && is_web_trial_map(arena) && web_wait_sec_ >= kNoSpotsSec) {
        net.send_chat("Web Busters: this map has too few reachable floor spots. Moving to an established map.");
        start_web_busters(net, adapter, next_web_map("", false), web_round_duration_sec_);
        return;
    }
    if (!web_waiting_ || !race_start_known_) web_wait_sec_ = 0.0f;
    if (hold_race_start(net, dt_seconds, adapter, arena)) {
        web_elapsed_sec_ = 0.0f;
        return;
    }
    if (web_waiting_) return;
    web_elapsed_sec_ += dt_seconds;
    take_claimed_webs(net, dt_seconds, arena);
    run_clock(net, dt_seconds);
    if (timer_sec_ <= 0.0f) finish_web_busters(net, adapter);
}

} // namespace psycoop
