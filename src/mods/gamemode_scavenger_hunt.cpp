// Scavenger Hunt: a race through camp and Asylum Grounds to find two items on every map.
//
// The items are this mode's own markers, not the game's. The game's items belong to the story save, so
// a player who has already found one wouldn't see it again.
#include "mods/gamemode_helpers.h"

namespace psycoop {

namespace {

constexpr float kMapReach = 60000.0f;   // further than any camp map is wide
constexpr float kItemRadius = 170.0f;
constexpr float kHuntLimitSec = 30.0f * 60.0f;   // so an abandoned hunt can't hold up a playlist

std::string spots_key(int map) { return "huntSpots" + std::to_string(map); }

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
    const std::vector<Vec3> found = read_map_spots(&adapter);
    if (found.size() < 2 && seconds_on_map < 10.0f) return;   // the map's objects can take a moment to appear
    // The two spots furthest from each other
    const Vec3 here = net.latest_player_state(me).position;
    Vec3 a = here, b{here.x + 600.0f, here.y, here.z};
    float best = -1.0f;
    for (std::size_t i = 0; i < found.size(); ++i) {
        for (std::size_t j = i + 1; j < found.size(); ++j) {
            const float d = distance_3d(found[i], found[j]);
            if (d <= best) continue;
            best = d;
            a = found[i];
            b = found[j];
        }
    }
    const auto v = net.session().global_sync_table().get("roundNumber");
    const std::int64_t round = v && std::holds_alternative<std::int64_t>(*v) ? std::get<std::int64_t>(*v) : 0;
    char out[160];
    std::snprintf(out, sizeof(out), "%lld %d %.1f,%.1f,%.1f;%.1f,%.1f,%.1f", static_cast<long long>(round), map,
                  a.x, a.y, a.z, b.x, b.y, b.z);
    auto& mine = net.session().player_sync_table(me);
    if (text_of(mine, "huntOffer") != out) mine.set("huntOffer", std::string(out));
}

void GameModeManager::clear_hunt(CoopNetworkManager& net) {
    auto& g = net.session().global_sync_table();
    if (text_of(g, "huntMaps").empty()) return;
    g.set("huntMaps", std::string());
    for (int map = 0; map < kHuntMapCount; ++map) g.set(spots_key(map), std::string());
}

void GameModeManager::start_scavenger_hunt(CoopNetworkManager& net, EngineAdapter* adapter) {
    if (net.role() != NetworkRole::Host || nobody_to_play(net, adapter)) return;
    const auto goal = static_cast<std::int64_t>(settings_[ScavItems]);
    begin_round(net, GameMode::ScavengerHunt, "", 0.0f, goal);
    hunt_elapsed_sec_ = 0.0f;
    auto& g = net.session().global_sync_table();
    std::string maps;
    for (const auto& map : hunt_map_list()) maps += (maps.empty() ? "" : ",") + std::string(map.code);
    clear_hunt(net);
    g.set("huntMaps", maps);
    const auto& players = net.session().network_players();
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (!mode_player(net, i)) continue;
        net.session().player_sync_table(i).set("huntMask", std::int64_t{0});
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

    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (!mode_player(net, i) || !net.has_player_state(i)) continue;
        const int map = hunt_map_of(players[i].level_code);
        if (map < 0) continue;
        std::vector<Vec3> spots = hunt_spots(net, map);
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
        for (int item = 0; item < kHuntItemsPerMap; ++item) {
            const std::int64_t bit = std::int64_t{1} << (map * kHuntItemsPerMap + item);
            const std::int64_t mask = read_player_int(net, i, "huntMask");
            if ((mask & bit) || !inside_marker(net.latest_player_state(i).position, spots[static_cast<std::size_t>(item)], kItemRadius)) continue;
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
    if (hunt_elapsed_sec_ < kHuntLimitSec) return;
    std::int64_t best = 0;
    const std::string winner = find_top_scorer_and_award_win(net, best);
    end_round(net, adapter, winner, "The Scavenger Hunt ran out of time. Most items: " + winner + " (" + std::to_string(best) + ")");
    g.set("huntTime", elapsed);
}

} // namespace psycoop
