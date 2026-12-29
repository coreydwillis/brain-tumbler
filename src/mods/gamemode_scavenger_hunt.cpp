// Scavenger Hunt: a race through camp and Asylum Grounds to find two items on every map.
//
// The items are this mode's own markers, not the game's. The game's items belong to the story save, so
// a player who has already found one wouldn't see it again.
#include "mods/gamemode_helpers.h"

#include <functional>
#include <random>

namespace psycoop {

namespace {

constexpr float kMapReach = 60000.0f;   // further than any camp map is wide
constexpr float kItemRadius = 170.0f;
constexpr float kHuntLimitSec = 30.0f * 60.0f;   // so an abandoned hunt can't hold up a playlist

std::string spots_key(int map) { return "huntSpots" + std::to_string(map); }

std::string last_spots_key(int map) { return "huntLast" + std::to_string(map); }

std::vector<Vec3> read_spots(const std::string& text) {
    std::vector<Vec3> out;
    std::istringstream list(text);
    std::string item;
    while (out.size() < GameModeManager::kHuntItemsPerMap && std::getline(list, item, ';')) {
        Vec3 p{};
        if (std::sscanf(item.c_str(), "%f,%f,%f", &p.x, &p.y, &p.z) != 3) return {};
        for (const float v : {p.x, p.y, p.z}) {
            if (!std::isfinite(v) || std::fabs(v) > 1.0e6f) return {};
        }
        out.push_back(p);
    }
    return out.size() == GameModeManager::kHuntItemsPerMap ? out : std::vector<Vec3>{};
}

std::string text_of(const SyncTable& table, const std::string& key) {
    const auto v = table.get(key);
    return v && std::holds_alternative<std::string>(*v) ? std::get<std::string>(*v) : std::string();
}

float apart(const Vec3& a, const Vec3& b) {
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x * x + y * y + z * z);
}

std::string spots_text(const Vec3& a, const Vec3& b) {
    char out[128];
    std::snprintf(out, sizeof(out), "%.1f,%.1f,%.1f;%.1f,%.1f,%.1f", a.x, a.y, a.z, b.x, b.y, b.z);
    return out;
}

// Two spots that are well apart: at least 60% as far as any two on the map are. Of those, one of the pairs that
// use the fewest places from the last hunt. The same pick each time in a round, so an offer doesn't keep changing.
std::string pick_spots(const std::vector<Vec3>& found, const std::vector<Vec3>& last, std::int64_t round, int map) {
    struct Pair { std::size_t a, b; float gap; int again; };
    const auto again = [&](const Vec3& p) {
        return std::any_of(last.begin(), last.end(), [&](const Vec3& q) { return apart(p, q) < kItemRadius; }) ? 1 : 0;
    };
    std::vector<Pair> pairs;
    float widest = 0.0f;
    for (std::size_t i = 0; i < found.size(); ++i) {
        for (std::size_t j = i + 1; j < found.size(); ++j) {
            pairs.push_back({i, j, apart(found[i], found[j]), again(found[i]) + again(found[j])});
            widest = std::max(widest, pairs.back().gap);
        }
    }
    pairs.erase(std::remove_if(pairs.begin(), pairs.end(), [&](const Pair& p) { return p.gap < widest * 0.6f; }), pairs.end());
    int fewest = 2;
    for (const Pair& p : pairs) fewest = std::min(fewest, p.again);
    pairs.erase(std::remove_if(pairs.begin(), pairs.end(), [&](const Pair& p) { return p.again > fewest; }), pairs.end());
    if (pairs.empty()) return {};
    static const std::uint32_t salt = std::random_device{}();
    const std::size_t pick = std::hash<std::string>{}(std::to_string(salt) + "|" + std::to_string(round) + "|" + std::to_string(map));
    const Pair& chosen = pairs[pick % pairs.size()];
    return spots_text(found[chosen.a], found[chosen.b]);
}

} // namespace

const std::array<GameModeManager::HuntMap, GameModeManager::kHuntMapCount>& GameModeManager::hunt_map_list() {
    static const std::array<HuntMap, kHuntMapCount> kMaps = {{
        {"CAKC", "Kids' Cabins"},
        {"CAMA", "Campgrounds"},
        {"CALI", "Lodge"},
        {"CAGP", "GPC & Wilderness"},
        {"CARE", "Reception"},
        {"CABH", "Boathouse"},
        {"CASA", "Sasha's Lab"},
        {"ASGR", "Asylum Grounds"},
    }};
    return kMaps;
}

int GameModeManager::hunt_map_of(const std::string& level) {
    const std::string base = level.substr(0, level.find("_NIGHT"));
    for (int i = 0; i < kHuntMapCount; ++i) {
        if (base == hunt_map_list()[static_cast<std::size_t>(i)].code) return i;
    }
    return -1;
}

std::vector<Vec3> GameModeManager::hunt_spots(const CoopNetworkManager& net, int map) {
    return map < 0 ? std::vector<Vec3>{} : read_spots(text_of(net.session().global_sync_table(), spots_key(map)));
}

void GameModeManager::offer_hunt_spots(CoopNetworkManager& net, EngineAdapter& adapter, float seconds_on_map) {
    const std::uint8_t me = net.local_global_index();
    const int map = hunt_map_of(net.session().network_players()[me].level_code);
    if (map < 0 || seconds_on_map < 3.0f || !net.has_player_state(me) || !hunt_spots(net, map).empty()) return;
    const std::vector<Vec3> found = read_map_spots(&adapter, 24);
    if (found.size() < 2 && seconds_on_map < 10.0f) return;   // the map's objects can take a moment to appear
    const auto& g = net.session().global_sync_table();
    const auto v = g.get("roundNumber");
    const std::int64_t round = v && std::holds_alternative<std::int64_t>(*v) ? std::get<std::int64_t>(*v) : 0;
    std::string spots = pick_spots(found, read_spots(text_of(g, last_spots_key(map))), round, map);
    if (spots.empty()) {
        const Vec3 here = net.latest_player_state(me).position;
        spots = spots_text(here, Vec3{here.x + 600.0f, here.y, here.z});
    }
    const std::string out = std::to_string(round) + " " + std::to_string(map) + " " + spots;
    auto& mine = net.session().player_sync_table(me);
    if (text_of(mine, "huntOffer") != out) mine.set("huntOffer", out);
}

void GameModeManager::clear_hunt(CoopNetworkManager& net) {
    auto& g = net.session().global_sync_table();
    if (text_of(g, "huntMaps").empty()) return;
    g.set("huntMaps", std::string());
    for (int map = 0; map < kHuntMapCount; ++map) {
        if (const std::string spots = text_of(g, spots_key(map)); !spots.empty()) g.set(last_spots_key(map), spots);
        g.set(spots_key(map), std::string());
    }
}

void GameModeManager::start_scavenger_hunt(CoopNetworkManager& net, EngineAdapter* adapter) {
    if (net.role() != NetworkRole::Host || nobody_to_play(net, adapter)) return;
    const auto goal = static_cast<std::int64_t>(settings_[ScavItems]);
    begin_round(net, GameMode::ScavengerHunt, "", 0.0f, goal);
    hunt_elapsed_sec_ = 0.0f;
    last_hint_second_ = -1;
    hunt_wait_.fill(0.0f);
    hunt_revealed_.fill(false);
    hunt_hint_distance_.fill(-1.0f);
    hunt_hint_map_.fill(-1);
    auto& g = net.session().global_sync_table();
    std::string maps;
    for (const auto& map : hunt_map_list()) maps += (maps.empty() ? "" : ",") + std::string(map.code);
    clear_hunt(net);
    g.set("huntMaps", maps);
    g.set("huntMarkers", static_cast<std::int64_t>(settings_[ScavMarkers]));
    g.set("huntSame", settings_[ScavSamePlaces] >= 0.5f);
    for (int map = 0; map < kHuntMapCount; ++map) g.set("huntShown" + std::to_string(map), false);
    const auto& players = net.session().network_players();
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (!mode_player(net, i)) continue;
        net.session().player_sync_table(i).set("huntMask", std::int64_t{0});
        net.session().player_sync_table(i).set("huntHint", std::string());
        // Everyone starts at the campgrounds
        if (hunt_map_of(players[i].level_code) != hunt_map_of("CAMA")) net.warp_player_to_level(i, "CAMA", adapter);
    }
    begin_start_hold(net);   // so whoever is at camp already doesn't start before the rest
    net.send_chat("Scavenger Hunt #" + std::to_string(round_number_) + "! Find " + std::to_string(goal) +
                  " items, two on each map. Walk, or use /goto <map>. Someone else finding one doesn't take it from you.");
}

void GameModeManager::tick_scavenger_hunt(CoopNetworkManager& net, float dt_seconds, EngineAdapter* adapter) {
    (void)net.drain_collected_records();
    if (between_rounds(net, dt_seconds, adapter) || round_state(net) != RoundState::Active) return;
    if (too_few_players(net, adapter)) return;
    auto& g = net.session().global_sync_table();
    const auto& players = net.session().network_players();

    if (hold_race_start(net, dt_seconds, adapter, "CAMA")) return;

    // The clock counts up
    hunt_elapsed_sec_ += dt_seconds;
    const auto elapsed = static_cast<std::int64_t>(hunt_elapsed_sec_);
    if (elapsed != last_published_timer_) {
        last_published_timer_ = elapsed;
        g.set("timer", elapsed);
    }

    std::array<bool, kHuntMapCount> visited{};
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (!mode_player(net, i) || !net.has_player_state(i)) continue;
        const int map = hunt_map_of(players[i].level_code);
        if (map < 0) continue;
        std::vector<Vec3> spots = hunt_spots(net, map);
        const auto same_places = g.get("huntSame");
        if (spots.empty() && same_places && std::holds_alternative<bool>(*same_places) && std::get<bool>(*same_places)) {
            const std::string previous = text_of(g, last_spots_key(map));
            spots = read_spots(previous);
            if (!spots.empty()) g.set(spots_key(map), previous);
        }
        if (spots.empty()) {
            // Places the host marked with /markspot come first
            if (const std::vector<Vec3> marked = marked_spots(players[i].level_code); marked.size() >= 2) {
                const std::string at = pick_spots(marked, read_spots(text_of(g, last_spots_key(map))), round_number_, map);
                g.set(spots_key(map), at);
                spots = read_spots(at);
            }
        }
        if (spots.empty()) {
            // The first offer from someone who is there sets the items for everyone
            std::istringstream offer(text_of(net.session().player_sync_table(i), "huntOffer"));
            std::int64_t round = 0;
            int where = -1;
            std::string at;
            if (!(offer >> round >> where >> at) || round != round_number_ || where != map) continue;
            spots = read_spots(at);
            // Items can't be further off than the map is wide, so nobody can send them out of reach
            const Vec3 there = net.latest_player_state(i).position;
            if (spots.empty() || std::any_of(spots.begin(), spots.end(), [&](const Vec3& p) { return distance_3d(p, there) > kMapReach; })) continue;
            g.set(spots_key(map), at);
        }
        const std::size_t m = static_cast<std::size_t>(map);
        if (!visited[m]) {
            hunt_wait_[m] += dt_seconds;
            visited[m] = true;
        }
        const auto marker_setting = g.get("huntMarkers");
        const auto markers = marker_setting && std::holds_alternative<std::int64_t>(*marker_setting) ? std::get<std::int64_t>(*marker_setting) : 0;
        if (markers == 1 && !hunt_revealed_[m] && hunt_wait_[m] >= 60.0f) {
            hunt_revealed_[m] = true;
            g.set("huntShown" + std::to_string(map), true);
        }
        // Sample at whole seconds so the hint describes movement, not frame-to-frame noise.
        if (markers != 0 && elapsed != last_hint_second_) {
            const std::int64_t mask = read_player_int(net, i, "huntMask");
            float nearest = kMapReach;
            bool remaining = false;
            for (int item = 0; item < kHuntItemsPerMap; ++item) {
                const std::int64_t bit = std::int64_t{1} << (map * kHuntItemsPerMap + item);
                if (!(mask & bit)) {
                    remaining = true;
                    nearest = std::min(nearest, apart(net.latest_player_state(i).position, spots[static_cast<std::size_t>(item)]));
                }
            }
            if (!remaining) {
                net.session().player_sync_table(i).set("huntHint", std::string());
                hunt_hint_map_[i] = -1;
                hunt_hint_distance_[i] = -1.0f;
            } else {
                const float before = hunt_hint_map_[i] == map ? hunt_hint_distance_[i] : -1.0f;
                const char* trend = before < 0.0f || std::fabs(nearest - before) < 15.0f ? "" : nearest < before ? " | WARMER" : " | COLDER";
                const char* warmth = nearest < 400.0f ? "HOT" : nearest < 1200.0f ? "WARM" : "COLD";
                net.session().player_sync_table(i).set("huntHint", std::string(warmth) + trend);
                hunt_hint_map_[i] = map;
                hunt_hint_distance_[i] = nearest;
            }
        }
        for (int item = 0; item < kHuntItemsPerMap; ++item) {
            const std::int64_t bit = std::int64_t{1} << (map * kHuntItemsPerMap + item);
            const std::int64_t mask = read_player_int(net, i, "huntMask");
            if ((mask & bit) || !inside_marker(net.latest_player_state(i).position, spots[static_cast<std::size_t>(item)], kItemRadius)) continue;
            hunt_wait_[m] = 0.0f;
            hunt_hint_map_[i] = -1;
            net.session().player_sync_table(i).set("huntMask", mask | bit);
            add_player_int(net, i, "score", 1);
            const std::int64_t found = read_player_int(net, i, "score");
            const auto goal = static_cast<std::int64_t>(settings_[ScavItems]);
            const std::string& name = players[i].display_name;
            if (found >= goal) {
                add_player_int(net, i, "wins", 1);
                end_round(net, adapter, name, name + " found all " + std::to_string(goal) + " items in " + clock_text(elapsed) + "!");
                g.set("huntTime", elapsed);
                return;
            }
            net.send_chat(name + " found an item at " + hunt_map_list()[static_cast<std::size_t>(map)].name + " (" +
                          std::to_string(found) + "/" + std::to_string(goal) + ")");
        }
    }
    last_hint_second_ = elapsed;
    if (hunt_elapsed_sec_ < kHuntLimitSec) return;
    std::int64_t best = 0;
    const std::string winner = find_top_scorer_and_award_win(net, best);
    end_round(net, adapter, winner, "The Scavenger Hunt ran out of time. Most items: " + winner + " (" + std::to_string(best) + ")");
    g.set("huntTime", elapsed);
}

} // namespace psycoop
