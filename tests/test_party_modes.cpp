// Game mode rules with a real four-player lobby on loopback: fair roles and ties, race courses,
// the Battle Royale storm, leaving the arena, Boss Rush without the host, and the party deck.
#include "adapter/engine_adapter.h"
#include "adapter/lua_bridge_script.h"
#include "core/coop_save_store.h"
#include "mods/gamemode_manager.h"
#include "mods/gamemode_helpers.h"
#include "net/network_manager.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace psycoop;
#define REQUIRE(x) do { if (!(x)) { std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {

struct Game final : EngineAdapter {
    std::string level = "CAMA";
    mutable std::string mode_next_level;
    mutable int mode_next_reads = 0;
    bool mode_reload_requested = false;
    std::string get_next_level_code() const override {
        if (mode_next_reads > 0) {
            --mode_next_reads;
            return mode_next_level;
        }
        return std::exchange(mode_next_level, {});
    }
    std::string spots;
    std::string highest;
    std::string boss;
    bool scenes = true;            // whether the game may play its scenes
    bool scenes_at_warp = true;
    std::string hit_by;
    std::vector<std::string> lava; // what was sent to draw the lava
    std::vector<std::string> zone;
    std::vector<std::string> objective_pings;
    std::string locked;            // the last map lock sent
    std::vector<std::string> frozen_calls;
    std::vector<std::string> bomb_calls;
    std::vector<std::string> hunt_seeker_calls;
    std::vector<std::string> carrier_calls;
    std::vector<std::string> ghosts; // who was sent as out
    std::string elim_rule;
    std::string push_only;
    int emotes = 0;
    bool ready = true;
    bool cutscene = false;
    std::string radio_status = "unavailable";
    int radio_queries = 0;
    PlayerState state{};
    std::function<float(const Vec3&)> ground;   // how high the floor is there

    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return level; }
    PlayerState read_local_player_state() const override { return state; }
    SavedProgression read_local_saved_progression() const override { return {}; }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return true; }
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression&) override {}
    void teleport_local_player(const Vec3& p) override {
        state.position = p;
        if (ground) state.position.y = ground(p);
    }
    void warp_to_level(const std::string& l) override {
        if (std::exchange(mode_reload_requested, false)) {
            mode_next_level = l;
            mode_next_reads = 1;
        }
        level = l;
        scenes_at_warp = scenes;
    }
    void set_cutscenes_enabled(bool on) override { scenes = on; }
    std::string read_koth_map_spots() const override { return spots; }
    std::string read_highest_collectible() const override { return highest; }
    bool execute_game_lua(const std::string& code) override {
        if (code == "__psycoop_fresh_story = 1") mode_reload_requested = true;
        if (code.find("__psycoop_locked_map = ") == 0) locked = code;
        if (code.find("__psycoop_set_frozen(") != std::string::npos) frozen_calls.push_back(code);
        if (code.find("__psycoop_set_local_bomb(") != std::string::npos) bomb_calls.push_back(code);
        if (code.find("__psycoop_set_local_hunt_seeker(") != std::string::npos) hunt_seeker_calls.push_back(code);
        if (code.find("__psycoop_set_local_carrier(") != std::string::npos) carrier_calls.push_back(code);
        if (code.find("_ghost(") != std::string::npos) ghosts.push_back(code);
        if (code.find("__psycoop_elim_rule = ") == 0) elim_rule = code;
        if (code.find("__psycoop_push_only = ") == 0) push_only = code;
        if (code.find("__psycoop_local_emote_fx(") != std::string::npos) ++emotes;
        if (code.find("_lava") != std::string::npos) lava.push_back(code);
        if (code.find("__psycoop_set_br_zone") != std::string::npos ||
            code.find("__psycoop_clear_br_zone") != std::string::npos) zone.push_back(code);
        if (code.find("__psycoop_show_ping(") != std::string::npos ||
            code.find("__psycoop_hide_ping(") != std::string::npos) objective_pings.push_back(code);
        return true;
    }
    std::string read_active_boss_status() const override { return ready ? boss : std::string(); }
    std::string read_last_hit_by() const override { return hit_by; }
    bool is_lua_ready() const override { return ready; }
    bool is_in_cutscene() const override { return cutscene; }
    std::string ask_game(const char* script, const char*) override {
        if (std::string(script).find("__psycoop_radio_status") != std::string::npos) {
            ++radio_queries;
            return radio_status;
        }
        return {};
    }
};

// Player 0 hosts, 1 to 3 join.
struct Lobby {
    std::array<CoopNetworkManager, 4> net;
    std::array<Game, 4> game;

    Lobby() {
        net[0].set_lan_broadcast_enabled(false);
        for (auto& g : game) g.state.health = 10;
        REQUIRE(net[0].start_host(0, "Player0"));
        for (std::size_t i = 1; i < net.size(); ++i) {
            REQUIRE(net[i].start_client("127.0.0.1", net[0].local_port(), "Player" + std::to_string(i)));
            run(12);
            REQUIRE(net[i].is_connected() && net[i].local_global_index() == i);
        }
        spread_out();
    }
    ~Lobby() { for (std::size_t i = net.size(); i-- > 0;) net[i].stop(); }

    void run(int ticks = 8, float dt = 0.04f) {
        for (int t = 0; t < ticks; ++t) {
            for (std::size_t i = 0; i < net.size(); ++i) {
                if (net[i].role() != NetworkRole::Disconnected) net[i].tick(game[i], dt);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    void spread_out() {
        for (std::size_t i = 0; i < game.size(); ++i) {
            game[i].level = "CAMA";
            game[i].state.health = 10;
            place(i, 5000.0f * static_cast<float>(i));
        }
        run();
    }
    // A round of Floor Is Lava, up to GO. Everyone waits there for the starting place and the countdown.
    void lava_go(GameModeManager& gm) {
        for (int t = 0; t < 400 && flag_of("raceHold"); ++t) {
            run(1);
            gm.tick(net[0], 0.1f, &game[0]);
        }
        REQUIRE(!flag_of("raceHold") && gm.round_state(net[0]) == RoundState::Active);
        run(20);
    }
    void start_lava(GameModeManager& gm, float seconds) {
        for (auto& g : game) if (!g.ground) g.ground = [](const Vec3&) { return 0.0f; };
        gm.start_floor_is_lava(net[0], &game[0], "", seconds);
        lava_go(gm);
    }
    void place(std::size_t i, float x, float z = 0.0f) { game[i].state.position = Vec3{x, 0.0f, z}; }

    bool flag(std::uint8_t i, const char* key) const {
        const auto v = net[0].session().player_sync_table(i).get(key);
        return v && std::holds_alternative<bool>(*v) && std::get<bool>(*v);
    }
    std::int64_t number(std::uint8_t i, const char* key) const {
        const auto v = net[0].session().player_sync_table(i).get(key);
        return v && std::holds_alternative<std::int64_t>(*v) ? std::get<std::int64_t>(*v) : 0;
    }
    std::string text(const char* key) const {
        const auto v = net[0].session().global_sync_table().get(key);
        return v && std::holds_alternative<std::string>(*v) ? std::get<std::string>(*v) : std::string();
    }
    bool flag_of(const char* key) const {
        const auto v = net[0].session().global_sync_table().get(key);
        return v && std::holds_alternative<bool>(*v) && std::get<bool>(*v);
    }
    std::int64_t global(const char* key) const {
        const auto v = net[0].session().global_sync_table().get(key);
        return v && std::holds_alternative<std::int64_t>(*v) ? std::get<std::int64_t>(*v) : 0;
    }
    float coordinate(const std::string& key) const {
        return static_cast<float>(std::get<double>(*net[0].session().global_sync_table().get(key)));
    }
};

void test_roles_and_ties(Lobby& lobby) {
    auto& host = lobby.net[0];
    std::set<int> first_it;
    for (int n = 0; n < 60; ++n) {
        GameModeManager gm;
        gm.start_hot_potato(host, nullptr, "", 60.0f);
        for (std::uint8_t i = 0; i < 4; ++i) if (lobby.flag(i, "isSeeker")) first_it.insert(i);
    }
    REQUIRE(first_it.size() > 1);   // the host isn't always first

    // Both are in reach, and the closer one gets the bomb, not the lower slot.
    GameModeManager gm;
    gm.set_random_roles(false);
    lobby.place(0, 0.0f);
    lobby.place(1, 100.0f);
    lobby.place(2, 0.0f, 40.0f);
    lobby.run();
    gm.start_hot_potato(host, nullptr, "", 60.0f);
    gm.tick(host, 2.1f);
    gm.tick(host, 0.1f);
    REQUIRE(lobby.flag(2, "isSeeker") && !lobby.flag(1, "isSeeker") && !lobby.flag(0, "isSeeker"));
    GameModeFxState fx{};
    auto& local = host.session().player_sync_table(0);
    local.set("isSeeker", true);
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    REQUIRE(fx.local_bomb_marker && lobby.game[0].bomb_calls.back().find("__psycoop_set_local_bomb(1)") != std::string::npos);
    local.set("isSeeker", false);
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    REQUIRE(!fx.local_bomb_marker && lobby.game[0].bomb_calls.back().find("__psycoop_set_local_bomb(0)") != std::string::npos);
    local.set("isSeeker", true);
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    CoopNetworkManager disconnected;
    Game disconnected_game;
    tick_gamemode_effects(disconnected, gm, disconnected_game, fx);
    REQUIRE(!fx.local_bomb_marker && disconnected_game.bomb_calls.size() == 1);
    local.set("isSeeker", false);

    gm.start_psychic_crown(host, nullptr, "", 60.0f, 500);
    const float x = lobby.coordinate("crownX"), z = lobby.coordinate("crownZ");
    lobby.place(0, x + 120.0f, z);
    lobby.place(1, x + 90.0f, z);
    lobby.place(3, x + 20.0f, z);
    lobby.place(2, x + 9000.0f, z);
    for (auto& g : lobby.game) g.state.position.y = lobby.coordinate("crownY");
    lobby.run();
    gm.tick(host, 0.1f);
    REQUIRE(lobby.text("crownHolder") == "Player3");
    gm.stop_round(host, nullptr);
    lobby.spread_out();
}

void test_local_hunt_seeker_marker(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    gm.start_hide_and_seek(host, &lobby.game[0], "CAMA", 5.0f, 120.0f);
    auto& local = host.session().player_sync_table(0);
    auto& globals = host.session().global_sync_table();
    auto& calls = lobby.game[0].hunt_seeker_calls;
    calls.clear();
    GameModeFxState fx{};
    globals.set("seekerCensors", false);
    local.set("isSeeker", true);
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    REQUIRE(fx.local_hunt_seeker_marker && calls.back().find("__psycoop_set_local_hunt_seeker(1)") != std::string::npos);
    globals.set("seekerCensors", true);
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    REQUIRE(!fx.local_hunt_seeker_marker && calls.back().find("__psycoop_set_local_hunt_seeker(0)") != std::string::npos);
    globals.set("seekerCensors", false);
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    REQUIRE(fx.local_hunt_seeker_marker);
    local.set("isSeeker", false);
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    REQUIRE(!fx.local_hunt_seeker_marker);
    local.set("isSeeker", true);
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    gm.stop_round(host, nullptr);
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    REQUIRE(!fx.local_hunt_seeker_marker);
    gm.start_hide_and_seek(host, &lobby.game[0], "CAMA", 5.0f, 120.0f);
    globals.set("seekerCensors", false);
    local.set("isSeeker", true);
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    REQUIRE(fx.local_hunt_seeker_marker);
    CoopNetworkManager disconnected;
    Game disconnected_game;
    tick_gamemode_effects(disconnected, gm, disconnected_game, fx);
    REQUIRE(!fx.local_hunt_seeker_marker && disconnected_game.hunt_seeker_calls.size() == 1);
    gm.stop_round(host, nullptr);
    lobby.spread_out();
}

void test_local_carrier_marker(Lobby& lobby) {
    auto& host = lobby.net[0];
    auto& globals = host.session().global_sync_table();
    auto& calls = lobby.game[0].carrier_calls;
    GameModeManager gm;
    GameModeFxState fx{};
    gm.start_psychic_crown(host, &lobby.game[0], "", 60.0f, 500);
    globals.set("crownHolderIdx", 0);
    calls.clear();
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    REQUIRE(fx.local_carrier_marker == 4 && calls.back().find("__psycoop_set_local_carrier(4)") != std::string::npos);
    globals.set("crownHolderIdx", 1);
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    REQUIRE(fx.local_carrier_marker == 0 && calls.back().find("__psycoop_set_local_carrier(0)") != std::string::npos);
    gm.stop_round(host, nullptr);
    gm.start_capture_brain(host, &lobby.game[0], "", 60.0f);
    globals.set("brain1Carrier", -1);
    globals.set("brain2Carrier", 0);
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    REQUIRE(fx.local_carrier_marker == 5 && calls.back().find("__psycoop_set_local_carrier(5)") != std::string::npos);
    CoopNetworkManager disconnected;
    Game disconnected_game;
    tick_gamemode_effects(disconnected, gm, disconnected_game, fx);
    REQUIRE(fx.local_carrier_marker == 0 && disconnected_game.carrier_calls.size() == 1);
    gm.stop_round(host, nullptr);
    lobby.spread_out();
}

void test_race_course(Lobby& lobby) {
    auto& host = lobby.net[0];
    {   // A map without known spots gets a loop, and its checkpoints (260 units around) don't overlap either
        GameModeManager loop;
        loop.start_mental_race(host, &lobby.game[0], "", 60.0f);
        std::vector<Vec3> stops{host.latest_player_state(host.anchor_slot()).position};
        for (int i = 0; i < GameModeManager::kRaceCheckpointCount; ++i) {
            const std::string p = "raceCp" + std::to_string(i);
            const Vec3 cp{lobby.coordinate(p + "X"), lobby.coordinate(p + "Y"), lobby.coordinate(p + "Z")};
            for (const auto& s : stops) REQUIRE(std::hypot(cp.x - s.x, cp.z - s.z) >= 520.0f);
            stops.push_back(cp);
        }
        loop.stop_round(host, nullptr);
    }
    std::vector<Vec3> spots;
    for (int i = 0; i < 10; ++i) {
        spots.push_back(Vec3{1000.0f * static_cast<float>(i + 1), 50.0f * static_cast<float>(i), 700.0f});
        lobby.game[0].spots += std::to_string(spots.back().x) + "," + std::to_string(spots.back().y) + "," +
                               std::to_string(spots.back().z) + ";";
    }
    GameModeManager gm;
    auto check = [&] {
        Vec3 last{};
        for (int i = 0; i < GameModeManager::kRaceCheckpointCount; ++i) {
            const std::string p = "raceCp" + std::to_string(i);
            const Vec3 cp{lobby.coordinate(p + "X"), lobby.coordinate(p + "Y"), lobby.coordinate(p + "Z")};
            bool on_spot = false;
            for (const auto& s : spots) on_spot = on_spot || (std::fabs(s.x - cp.x) < 1.0f && std::fabs(s.z - cp.z) < 1.0f);
            REQUIRE(on_spot);
            REQUIRE(cp.x > last.x);   // the spots are in a line, so the shortest run goes along it
            last = cp;
        }
    };
    gm.start_mental_race(host, &lobby.game[0], "", 60.0f);
    check();
    // Nobody scores before GO, and everyone starts from the same place.
    const auto distance = [&](std::size_t i) {
        return std::hypot(lobby.game[i].state.position.x, lobby.game[i].state.position.z);
    };
    REQUIRE(distance(1) > 1000.0f);
    lobby.game[3].level = "MMI1";
    lobby.run();
    gm.tick(host, 0.1f, &lobby.game[0]);
    lobby.run();
    REQUIRE(distance(1) < 60.0f && distance(2) < 60.0f && host.countdown_seconds_left() < 0);   // Player3 is loading
    GameModeFxState fx{};
    tick_gamemode_effects(lobby.net[1], gm, lobby.game[1], fx);
    REQUIRE(fx.controls_paused);
    lobby.game[3].level = "CAMA";
    lobby.run();
    gm.tick(host, 0.1f, &lobby.game[0]);
    REQUIRE(host.countdown_seconds_left() == 3);
    lobby.place(2, lobby.coordinate("raceCp0X"), lobby.coordinate("raceCp0Z"));   // a guest who can still move
    lobby.run();
    gm.tick(host, 1.0f, &lobby.game[0]);
    REQUIRE(lobby.number(2, "checkpoint") == 0 && lobby.global("timer") == 60);
    gm.tick(host, 2.1f, &lobby.game[0]);
    lobby.run();
    for (std::size_t i = 0; i < 4; ++i) REQUIRE(distance(i) < 60.0f);
    tick_gamemode_effects(lobby.net[1], gm, lobby.game[1], fx);
    REQUIRE(!fx.controls_paused);
    // The next round, which starts by itself, uses the map too.
    gm.tick(host, 61.0f, &lobby.game[0]);
    REQUIRE(gm.round_state(host) == RoundState::Ended);
    gm.tick(host, 31.0f, &lobby.game[0]);
    REQUIRE(gm.round_state(host) == RoundState::Active && lobby.global("roundNumber") == 2);
    check();
    gm.tick(host, 0.1f, &lobby.game[0]);
    gm.tick(host, 3.1f, &lobby.game[0]);
    lobby.run();

    // Standing on a slope above the checkpoint still counts.
    lobby.game[1].state.position = Vec3{lobby.coordinate("raceCp0X"), lobby.coordinate("raceCp0Y") + 350.0f,
                                        lobby.coordinate("raceCp0Z")};
    // The host may receive the guest's position after the first tick.
    for (int i = 0; i < 20 && lobby.number(1, "checkpoint") == 0; ++i) {
        lobby.run();
        gm.tick(host, 0.1f, &lobby.game[0]);
    }
    REQUIRE(lobby.number(1, "checkpoint") == 1);
    gm.stop_round(host, nullptr);
    lobby.game[0].spots.clear();
    lobby.spread_out();
}

void test_battle_royale(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    for (std::size_t i = 0; i < 4; ++i) lobby.place(i, 0.0f);
    lobby.run();
    gm.start_battle_royale(host, &lobby.game[0], "", 60.0f);
    const float x = lobby.coordinate("brZoneX"), z = lobby.coordinate("brZoneZ");
    for (std::size_t i = 0; i < 4; ++i) lobby.place(i, x, z);
    lobby.place(1, x + 6000.0f, z);   // far outside, but never at 0 health
    lobby.run();
    gm.tick(host, 30.5f, &lobby.game[0]);
    REQUIRE(gm.round_state(host) == RoundState::Active);
    const auto hits = lobby.global("brStormTick");
    gm.tick(host, 6.0f, &lobby.game[0]); // delayed update includes all three ticks
    REQUIRE(lobby.number(1, "brStormHits") == 3 && lobby.number(0, "brStormHits") == 0);
    for (int t = 0; t < 14; ++t) gm.tick(host, 1.0f, &lobby.game[0]);
    REQUIRE(lobby.global("brStormTick") - hits == 10);   // once every 2 seconds
    REQUIRE(lobby.number(1, "brStormHits") == 10 && lobby.number(0, "brStormHits") == 0);
    REQUIRE(!lobby.flag(1, "isCaught"));
    for (int t = 0; t < 12; ++t) gm.tick(host, 1.0f, &lobby.game[0]);
    REQUIRE(lobby.flag(1, "isCaught") && !lobby.flag(0, "isCaught") && !lobby.flag(2, "isCaught"));

    // Time runs out: a player who is already out can't win on points.
    host.session().player_sync_table(1).set("score", std::int64_t{900});
    host.session().player_sync_table(2).set("score", std::int64_t{500});
    gm.tick(host, 40.0f, &lobby.game[0]);
    REQUIRE(gm.round_state(host) == RoundState::Ended);
    REQUIRE(lobby.text("winner") == "Player2");
    gm.tick(host, 31.0f, &lobby.game[0]);
    REQUIRE(gm.round_state(host) == RoundState::Hiding);   // and the next round starts
    gm.stop_round(host, nullptr);
    lobby.spread_out();
}

void test_leaving_the_arena(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    gm.start_floor_is_lava(host, nullptr, "", 300.0f);
    for (auto& g : lobby.game) g.state.position.y = 2000.0f;
    lobby.game[0].level = "MMI1";   // the host walks out
    lobby.run();
    for (int t = 0; t < 40; ++t) gm.tick(host, 1.0f);
    REQUIRE(gm.round_state(host) == RoundState::Active);
    REQUIRE(lobby.number(1, "score") > 0 && lobby.number(0, "score") == 0);
    for (int t = 0; t < 10; ++t) gm.tick(host, 1.0f);
    REQUIRE(lobby.flag(0, "isCaught") && !lobby.flag(1, "isCaught"));
    REQUIRE(gm.round_state(host) == RoundState::Active);
    gm.stop_round(host, nullptr);
    for (auto& g : lobby.game) g.state.position.y = 0.0f;
    lobby.spread_out();
}

// The levels' own scenes bring in the bosses, so Boss Rush plays them for everyone, and other modes don't.
void test_boss_scenes() {
    Lobby lobby; // its own, because the host limits how often guests can change level
    auto& host = lobby.net[0];
    GameModeManager gm;
    const auto all = [&](bool on) {
        return std::all_of(lobby.game.begin(), lobby.game.end(), [&](const Game& g) { return g.scenes == on; });
    };
    gm.set_mode(host, GameMode::FreezeTag);
    host.set_keep_cutscenes(false);
    lobby.run(12);
    REQUIRE(all(false));
    gm.start_boss_rush(host, &lobby.game[0], 0);
    REQUIRE(lobby.game[0].level == "LLLL" && lobby.game[0].scenes_at_warp); // told before the level loads
    lobby.run(12);
    REQUIRE(all(true));
    for (const auto& g : lobby.game) REQUIRE(g.level == "LLLL" && g.scenes_at_warp);
    host.set_keep_cutscenes(false, &lobby.game[0]); // not even if the host turns them off
    lobby.run(12);
    REQUIRE(all(true));
    gm.stop_round(host, nullptr);
    gm.set_mode(host, GameMode::FreezeTag);
    lobby.run(12);
    REQUIRE(all(false));

    // Entering Linda's mind after the fight counts, though she never disappears. Going there without a fight doesn't.
    for (const bool fought : {false, true}) {
        gm.start_boss_rush(host, nullptr, 0);
        for (auto& g : lobby.game) g.level = "LLLL";
        lobby.game[0].boss = fought ? "Lungfish|100|Player1" : "";
        lobby.run(12);
        gm.tick(host, 3.0f);
        lobby.game[1].level = "LOMA"; // one player there doesn't end a fight that's still going
        lobby.run(12);
        gm.tick(host, 0.1f);
        gm.tick(host, 4.6f);
        REQUIRE(lobby.global("bossStage") == 1);
        lobby.game[0].boss.clear();
        lobby.run(12);
        gm.tick(host, 0.1f);
        gm.tick(host, 4.6f);
        REQUIRE(lobby.global("bossStage") == 1); // the others are still in the lair
        for (auto& g : lobby.game) g.level = "LOMA";
        lobby.run(12);
        gm.tick(host, 0.1f);
        gm.tick(host, 4.6f);
        REQUIRE(lobby.global("bossStage") == (fought ? 2 : 1) && lobby.global("bossesCleared") == (fought ? 1 : 0));
    }
}

void test_boss_without_host(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    gm.start_boss_rush(host, nullptr, 0);
    lobby.run();
    lobby.game[0].level = "CAMA";
    lobby.game[1].level = "LLLL";
    lobby.game[1].boss = "Linda|80|Player1";
    lobby.run(12);
    REQUIRE(lobby.text("bossName") == "Linda" && lobby.text("bossLevel") == "LLLL");
    REQUIRE(lobby.global("bossHpPct") == 80 && lobby.text("bossTarget") == "Player1");
    // A reload doesn't count as a win, even with the boss nearly beaten. The next player in the
    // arena takes over the boss bar, and if everyone reloads at once the stage just waits.
    gm.tick(host, 3.0f);
    for (int i = 1; i < 4; ++i) lobby.game[i].boss = "Linda|4|Player1";
    lobby.run(12);
    gm.tick(host, 0.1f);
    lobby.game[1].ready = false;
    lobby.run(12);
    REQUIRE(lobby.text("bossName") == "Linda");
    for (int t = 0; t < 20; ++t) gm.tick(host, 1.0f);
    REQUIRE(lobby.global("bossesCleared") == 0);
    lobby.game[2].ready = lobby.game[3].ready = false;
    lobby.run(12);
    REQUIRE(lobby.text("bossName").empty());
    for (int t = 0; t < 20; ++t) gm.tick(host, 1.0f);
    REQUIRE(lobby.global("bossesCleared") == 0);
    lobby.game[2].ready = lobby.game[3].ready = true;
    lobby.game[2].boss.clear();
    lobby.game[3].boss.clear();
    lobby.game[1].ready = true;
    lobby.game[1].boss = "Linda|80|Player1";
    lobby.run(12);
    gm.tick(host, 3.0f);
    lobby.game[1].boss.clear();
    lobby.run(12);
    REQUIRE(lobby.text("bossName").empty());
    gm.tick(host, 0.1f);
    // It vanished at 80%, which is more likely a phase change than a defeat.
    gm.tick(host, 4.6f);
    REQUIRE(lobby.global("bossStage") == 1);
    gm.tick(host, 8.0f);
    gm.tick(host, 4.6f);
    REQUIRE(lobby.global("bossStage") == 2 && lobby.global("bossesCleared") == 1);

    // In a playlist it is one boss, not all seven.
    gm.start_boss_rush(host, nullptr, 3, true);
    REQUIRE(gm.advance_boss_rush_stage(host, nullptr, false));
    REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.text("winner").rfind("TEAM", 0) == 0);
    gm.stop_round(host, nullptr);
    lobby.spread_out();
}

void test_party_deck(Lobby& lobby) {
    GameModeManager gm;
    std::set<GameMode> seen;
    GameMode last = GameMode::Coop;
    for (int i = 0; i < 12; ++i) {
        const GameMode m = gm.pick_random_party_mode(lobby.net[0], nullptr);
        REQUIRE(m != last);
        seen.insert(last = m);
    }
    REQUIRE(seen.size() == 12);   // every mode once before any repeats

    // The host can leave modes out of the playlist.
    auto& host = lobby.net[0];
    REQUIRE(gm.handle_chat_command(host, nullptr, "/playlist skip koth"));
    REQUIRE(gm.handle_chat_command(host, nullptr, "/playlist skip boss"));
    REQUIRE(gm.handle_chat_command(host, nullptr, "/playlist skip race"));
    REQUIRE(gm.handle_chat_command(host, nullptr, "/playlist skip race"));   // and put them back
    seen.clear();
    for (int i = 0; i < 30; ++i) seen.insert(gm.advance_playlist_mode(host, nullptr, false));
    REQUIRE(seen.size() == 10 && !seen.count(GameMode::KingOfTheMind) && !seen.count(GameMode::BossRush));
    for (const char* m : {"hideseek", "hunt", "race", "crown", "lava", "freeze", "potato", "br", "brain", "webs"}) {
        gm.handle_chat_command(host, nullptr, std::string("/playlist skip ") + m);
    }
    seen.clear();
    for (int i = 0; i < 8; ++i) seen.insert(gm.advance_playlist_mode(host, nullptr, false));
    REQUIRE(seen.size() == 2);   // never fewer than two

    // Mods' modes take a turn, unless they have no time limit or need more players than there are
    CustomMode mod;
    mod.name = "Dash";
    mod.run = [](CustomMode::Event, CoopNetworkManager&, EngineAdapter*, float) { return true; };
    mod.id = "mod_dash";
    REQUIRE(gm.add_custom_mode(mod));
    mod.id = "mod_endless";
    mod.round_sec = 0.0f;
    REQUIRE(gm.add_custom_mode(mod));
    mod.id = "mod_crowd";
    mod.round_sec = 60.0f;
    mod.min_players = 16;
    REQUIRE(gm.add_custom_mode(mod));
    // They don't count towards the two modes the playlist needs
    for (const GameMode kept : seen) {
        gm.handle_chat_command(host, nullptr, "/playlist skip " + GameModeManager::builtin_modes()[static_cast<std::size_t>(kept)].id);
    }
    std::set<std::string> ids;
    for (int i = 0; i < 12; ++i) {
        gm.advance_playlist_mode(host, nullptr, true);
        ids.insert(lobby.text("gamemode"));
    }
    REQUIRE(ids.size() == 3 && ids.count("mod_dash"));
    gm.handle_chat_command(host, nullptr, "/playlist skip dash");
    ids.clear();
    for (int i = 0; i < 8; ++i) {
        gm.advance_playlist_mode(host, nullptr, true);
        ids.insert(lobby.text("gamemode"));
    }
    REQUIRE(ids.size() == 2 && !ids.count("mod_dash"));
    gm.stop_round(host, nullptr);
    gm.set_mode(lobby.net[0], GameMode::Coop, nullptr);
}

void test_joining_mid_round(Lobby& lobby) {
    GameModeManager gm;
    lobby.net[3].stop();
    lobby.run(20);
    gm.start_floor_is_lava(lobby.net[0], nullptr, "", 300.0f);
    REQUIRE(lobby.net[3].start_client("127.0.0.1", lobby.net[0].local_port(), "Player3"));
    lobby.run(12);
    gm.tick(lobby.net[0], 0.1f);
    lobby.run();
    REQUIRE(lobby.flag(3, "isCaught") && lobby.flag(3, "joinedLate") && !lobby.flag(1, "joinedLate"));
    REQUIRE(build_mode_hud_panel(lobby.net[3], gm).role_banner.find("NEXT ROUND") != std::string::npos);
    gm.start_floor_is_lava(lobby.net[0], nullptr, "", 300.0f);
    REQUIRE(!lobby.flag(3, "isCaught") && !lobby.flag(3, "joinedLate"));
    gm.stop_round(lobby.net[0], nullptr);
    lobby.run();
}

// A roster update from someone joining used to undo a character switch made just before it.
void test_switch_while_joining(Lobby& lobby) {
    lobby.net[3].stop();
    lobby.run(20);
    lobby.net[1].set_local_character(CharacterId::SashaNein, &lobby.game[1]);
    REQUIRE(lobby.net[3].start_client("127.0.0.1", lobby.net[0].local_port(), "Player3"));
    lobby.run(20);
    REQUIRE(lobby.net[3].is_connected());
    REQUIRE(lobby.net[1].session().network_players()[1].character == CharacterId::SashaNein);
    REQUIRE(lobby.net[0].session().network_players()[1].character == CharacterId::SashaNein);
}

} // namespace

void test_matches_and_results(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    gm.set_random_roles(false);
    lobby.spread_out();
    gm.set_mode(host, GameMode::PsychicCrown);
    gm.tick(host, 0.04f);
    REQUIRE(gm.handle_chat_command(host, &lobby.game[0], "/firstto 2"));
    REQUIRE(gm.rules().match_wins == 2 && lobby.global("matchWins") == 2);
    for (int round = 1; round <= 2; ++round) {
        gm.start_psychic_crown(host, nullptr, "", 60.0f, 1000);
        for (std::size_t i = 0; i < 4; ++i) lobby.game[i].state.position = Vec3{lobby.coordinate("crownX") + 9000.0f, 0.0f, 3000.0f * static_cast<float>(i)};
        lobby.run(20);   // nobody goes near the crown
        gm.tick(host, 0.04f);
        REQUIRE(lobby.text("matchChampion").empty() && lobby.text("roundHighlights").empty());
        host.session().player_sync_table(1).set("score", std::int64_t{500});
        gm.tick(host, 61.0f);
        REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.number(1, "wins") == round);
        REQUIRE(lobby.text("roundHighlights").find("MVP: Player1 (500") != std::string::npos);
        REQUIRE(lobby.text("lastRound").find("Psychic Crown") == 0);
    }
    REQUIRE(lobby.text("matchChampion") == "Player1");
    REQUIRE(build_mode_hud_panel(host, gm).center_alert.find("WINS THE MATCH") != std::string::npos);
    gm.start_psychic_crown(host, nullptr, "", 60.0f, 1000);
    gm.tick(host, 0.04f);
    REQUIRE(lobby.number(1, "wins") == 0 && lobby.text("matchChampion").empty());
    gm.stop_round(host, nullptr);
    REQUIRE(gm.handle_chat_command(host, &lobby.game[0], "/firstto off") && gm.rules().match_wins == 0);
}

// A knockout goes to whoever landed the hit, and only when the host saw them attack.
void test_knockout_credit(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    const auto start = [&] {
        gm.start_battle_royale(host, &lobby.game[0], "", 200.0f);
        const float x = lobby.coordinate("brZoneX"), z = lobby.coordinate("brZoneZ");
        lobby.place(0, x, z);
        lobby.place(1, x, z);
        lobby.place(2, x + 40.0f, z);    // right next to the victim
        lobby.place(3, x + 200.0f, z);
        lobby.run();
        gm.tick(host, 30.5f, &lobby.game[0]);
        REQUIRE(gm.round_state(host) == RoundState::Active);
        gm.tick(host, 0.1f, &lobby.game[0]);
    };
    const auto knock_out = [&](int victim) {
        lobby.game[victim].state.health = 0;
        lobby.run();
        gm.tick(host, 0.1f, &lobby.game[0]);
        REQUIRE(lobby.flag(victim, "isCaught"));
        lobby.game[victim].state.health = 10;
        lobby.run();
        gm.stop_round(host, nullptr);
    };

    // Nobody said who did it
    start();
    knock_out(1);
    for (std::uint8_t i = 0; i < 4; ++i) REQUIRE(lobby.number(i, "tags") == 0);

    const auto claim = [&](int victim, const char* hit) {
        start();
        lobby.game[victim].hit_by = hit;
        lobby.run();
        gm.tick(host, 0.1f, &lobby.game[0]);
        knock_out(victim);
    };
    // The victim names player 3, but the host didn't see player 3 attack
    claim(1, "3:0");
    for (std::uint8_t i = 0; i < 4; ++i) REQUIRE(lobby.number(i, "tags") == 0);

    // It did this time. Player 2 stands closer and gets nothing.
    lobby.game[3].state.anim_name = "anims/dartnew/Chop_Right.jan#4";
    claim(1, "3:1");
    REQUIRE(lobby.number(3, "tags") == 1 && lobby.number(2, "tags") == 0);

    // Nor does a hit from across the map
    start();
    lobby.place(3, lobby.coordinate("brZoneX") + 2400.0f, lobby.coordinate("brZoneZ"));
    lobby.run();
    lobby.game[1].hit_by = "3:9";
    lobby.run();
    gm.tick(host, 0.1f, &lobby.game[0]);
    knock_out(1);
    REQUIRE(lobby.number(3, "tags") == 0);

    start();
    lobby.game[0].hit_by = "3:1";
    lobby.run();
    gm.tick(host, 0.1f, &lobby.game[0]);
    knock_out(0);
    REQUIRE(lobby.number(3, "tags") == 1 && lobby.number(2, "tags") == 0);

    // A hit from the last round, an invalid slot, and a self-hit earn no credit.
    for (const char* hit : {"3:1", "99:2", "0:3", "x"}) {
        start();
        lobby.game[0].hit_by = hit;
        lobby.run();
        gm.tick(host, 0.1f, &lobby.game[0]);
        knock_out(0);
        for (std::uint8_t i = 0; i < 4; ++i) REQUIRE(lobby.number(i, "tags") == 0);
    }

    // Downed and back up between two updates still counts as out.
    start();
    host.session().player_sync_table(1).set("isDowned", true);
    gm.tick(host, 0.1f, &lobby.game[0]);
    REQUIRE(lobby.flag(1, "isCaught") && !lobby.flag(2, "isCaught"));
    host.session().player_sync_table(1).set("isDowned", false);
    gm.stop_round(host, nullptr);

    // The same when both messages arrive before the host's next update.
    start();
    for (const char* what : {"DOWN", "UP"}) {
        WorldEvent ev;
        ev.kind = WorldEventKind::ReviveAction;
        ev.scope = lobby.game[2].level;
        ev.key = what;
        REQUIRE(lobby.net[2].publish_world_event(ev));
    }
    lobby.run();
    REQUIRE(!lobby.flag(2, "isDowned"));
    gm.tick(host, 0.1f, &lobby.game[0]);
    REQUIRE(lobby.flag(2, "isCaught") && !lobby.flag(1, "isCaught"));
    gm.stop_round(host, nullptr);

    lobby.game[0].hit_by.clear();
    lobby.game[1].hit_by.clear();
    lobby.game[3].state.anim_name.clear();
    lobby.spread_out();
}

void test_mode_settings(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    REQUIRE(gm.handle_chat_command(host, &lobby.game[0], "/modeset koth_move 9999"));
    REQUIRE(gm.setting(GameModeManager::KothMove) == 90.0f);
    REQUIRE(gm.handle_chat_command(host, &lobby.game[0], "/modeset koth_move nan"));
    REQUIRE(gm.handle_chat_command(host, &lobby.game[0], "/modeset koth_move 20x"));
    REQUIRE(gm.setting(GameModeManager::KothMove) == 90.0f);
    REQUIRE(gm.handle_chat_command(host, &lobby.game[0], "/modeset zone_start 4000"));
    gm.start_battle_royale(host, nullptr, "", 120.0f);
    REQUIRE(lobby.coordinate("brZoneStart") == 4000.0f);
    gm.stop_round(host, nullptr);
    REQUIRE(gm.handle_chat_command(host, &lobby.game[0], "/modeset reset"));
    REQUIRE(gm.setting(GameModeManager::KothMove) == 30.0f && gm.setting(GameModeManager::ZoneStart) == 2800.0f);
    GameModeManager guest;
    REQUIRE(guest.handle_chat_command(lobby.net[1], &lobby.game[1], "/modeset koth_move 20"));
    REQUIRE(guest.setting(GameModeManager::KothMove) == 30.0f);
}

void test_coming_back(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    lobby.spread_out();
    gm.start_floor_is_lava(host, nullptr, "", 300.0f);
    gm.tick(host, 0.04f);
    host.session().player_sync_table(3).set("wins", std::int64_t{4});
    host.session().player_sync_table(3).set("score", std::int64_t{70});
    gm.tick(host, 0.04f);
    lobby.net[3].stop();
    lobby.run(20);
    gm.tick(host, 0.04f);
    REQUIRE(lobby.net[3].start_client("127.0.0.1", host.local_port(), "Player3"));
    lobby.run(20);
    gm.tick(host, 0.04f);
    REQUIRE(lobby.number(3, "wins") == 4 && lobby.number(3, "score") == 70);
    REQUIRE(!lobby.flag(3, "isCaught") && !lobby.flag(3, "joinedLate"));   // still in the round
    gm.stop_round(host, nullptr);
}

// Walking out, dropping out or turning up late is not a way to win the chasing modes.
void test_chasing_modes(Lobby& lobby) {
    auto& host = lobby.net[0];
    const auto wait = [&](GameModeManager& gm, int seconds) {
        for (int t = 0; t < seconds; ++t) gm.tick(host, 1.0f, &lobby.game[0]);
    };
    const auto rejoin = [&](GameModeManager& gm, std::uint8_t i) {
        lobby.net[i].stop();
        lobby.run(20);
        gm.tick(host, 0.04f, &lobby.game[0]);
        REQUIRE(lobby.net[i].start_client("127.0.0.1", host.local_port(), "Player" + std::to_string(i)));
        lobby.run(20);
        gm.tick(host, 0.04f, &lobby.game[0]);
    };
    for (const bool join : {true, false}) {   // Hide & Seek, with and without caught hiders joining in
        GameModeManager gm;
        gm.set_random_roles(false);
        GameModeRules rules;
        rules.caught_join_seekers = join;
        rules.seeker_start_map = "CAMA";
        gm.configure_rules(rules);
        gm.start_hide_and_seek(host, &lobby.game[0], "CAMA", 5.0f, 300.0f);
        gm.tick(host, 5.1f, &lobby.game[0]);
        REQUIRE(gm.round_state(host) == RoundState::Active);
        lobby.game[1].level = "MMI1";
        lobby.run();
        wait(gm, 50);
        REQUIRE(lobby.flag(1, join ? "isSeeker" : "isCaught") && !lobby.flag(2, "isSeeker") && !lobby.flag(2, "isCaught"));
        // Someone who wasn't there at the start doesn't arrive as a hider who can win
        lobby.net[3].stop();
        lobby.run(20);
        gm.tick(host, 0.04f, &lobby.game[0]);
        lobby.net[3].forget_seat();
        REQUIRE(lobby.net[3].start_client("127.0.0.1", host.local_port(), "Newcomer"));
        lobby.run(20);
        gm.tick(host, 0.04f, &lobby.game[0]);
        REQUIRE(lobby.flag(3, join ? "isSeeker" : "isCaught") && lobby.flag(3, "joinedLate") == !join);
        // With the seekers gone, a caught player takes over before a hidden one does
        if (!join) {
            lobby.game[1].level = "CAMA";
            lobby.game[0].level = "MMI1";
            // The simulated countdown below does not pump the network. Wait until the
            // host has received the returning hider's level before advancing it.
            const auto& players = host.session().network_players();
            for (int t = 0; t < 200 && (players[0].level_code != "MMI1" || players[1].level_code != "CAMA"); ++t)
                lobby.run(1);
            REQUIRE(players[0].level_code == "MMI1" && players[1].level_code == "CAMA");
            wait(gm, 50);
            REQUIRE(lobby.flag(1, "isSeeker") && !lobby.flag(2, "isSeeker"));
        }
        gm.stop_round(host, nullptr);
        lobby.net[3].stop();
        lobby.run(20);
        REQUIRE(lobby.net[3].start_client("127.0.0.1", host.local_port(), "Player3"));
        lobby.run(20);
        lobby.spread_out();
    }
    {   // Freeze Tag: the Tagger can't stall the round from another map
        GameModeManager gm;
        gm.set_random_roles(false);
        gm.start_freeze_tag(host, &lobby.game[0], "", 300.0f);
        lobby.game[0].level = "MMI1";
        lobby.run();
        wait(gm, 40);
        REQUIRE(lobby.flag(0, "isSeeker"));
        wait(gm, 10);
        int taggers = 0;
        for (std::uint8_t i = 0; i < 4; ++i) taggers += lobby.flag(i, "isSeeker") ? 1 : 0;
        REQUIRE(taggers == 2);   // someone who is there becomes one too
        // The next round stays where the players are, and brings the host back
        gm.tick(host, 300.0f, &lobby.game[0]);
        REQUIRE(gm.round_state(host) == RoundState::Ended);
        gm.tick(host, 31.0f, &lobby.game[0]);
        lobby.run();
        REQUIRE(gm.round_state(host) == RoundState::Active && lobby.text("arenaLevel") == "CAMA");
        REQUIRE(lobby.game[0].level == "CAMA");
        gm.stop_round(host, nullptr);
        lobby.spread_out();
    }
    {   // Freeze Tag: someone who arrives near the end plays, but doesn't share the win
        GameModeManager gm;
        gm.set_random_roles(false);
        lobby.net[3].stop();
        lobby.run(20);
        gm.start_freeze_tag(host, &lobby.game[0], "", 60.0f);
        for (int s = 0; s < 47; ++s) gm.tick(host, 1.0f, &lobby.game[0]);   // 7 of them are the head start
        lobby.run();
        REQUIRE(lobby.global("timer") == 20 && lobby.global("phaseSec") == 60);
        const float bar = build_mode_hud_panel(lobby.net[1], gm).progress_fraction;
        REQUIRE(bar > 0.32f && bar < 0.34f);
        lobby.net[3].forget_seat();
        REQUIRE(lobby.net[3].start_client("127.0.0.1", host.local_port(), "Newcomer"));
        lobby.run(20);
        const auto wins = lobby.number(1, "wins"), late_wins = lobby.number(3, "wins");
        for (int s = 0; s < 30 && gm.round_state(host) == RoundState::Active; ++s) gm.tick(host, 1.0f, &lobby.game[0]);
        REQUIRE(lobby.text("winner") == "RUNNERS" && lobby.number(1, "wins") == wins + 1);
        REQUIRE(!lobby.flag(3, "isCaught") && lobby.number(3, "wins") == late_wins && lobby.number(3, "score") == 0);
        gm.stop_round(host, nullptr);
        lobby.net[3].stop();
        lobby.run(20);
        REQUIRE(lobby.net[3].start_client("127.0.0.1", host.local_port(), "Player3"));
        lobby.run(20);
        lobby.spread_out();
    }
    {   // Nor does someone who takes the name of a player who left. The one who really comes back does.
        for (const bool same_player : {false, true}) {
            GameModeManager gm;
            gm.set_random_roles(false);
            gm.start_freeze_tag(host, &lobby.game[0], "", 60.0f);
            for (int s = 0; s < 47; ++s) gm.tick(host, 1.0f, &lobby.game[0]);
            lobby.net[3].stop();
            lobby.run(20);
            gm.tick(host, 0.1f, &lobby.game[0]);
            if (!same_player) lobby.net[3].forget_seat();
            REQUIRE(lobby.net[3].start_client("127.0.0.1", host.local_port(), "Player3"));
            lobby.run(20);
            gm.tick(host, 0.1f, &lobby.game[0]);
            const auto wins = lobby.number(3, "wins");
            for (int s = 0; s < 30 && gm.round_state(host) == RoundState::Active; ++s) gm.tick(host, 1.0f, &lobby.game[0]);
            REQUIRE(lobby.text("winner") == "RUNNERS" && lobby.number(3, "wins") == wins + (same_player ? 1 : 0));
            gm.stop_round(host, nullptr);
            lobby.spread_out();
        }
    }
    {   // A guest's game can't give itself a place or a title. Merits only it can notice go through the host.
        GameModeManager gm;
        auto& mine = lobby.net[1].session().player_sync_table(1);
        for (const char* key : {"score", "wins", "tags", "items", "checkpoint", "streak", "racePlace", "hitsLeft", "huntMask",
                                "meritMask", "meritCount", "storySent", "somethingNew"}) {
            const auto before = host.session().player_sync_table(1).get(key);
            CoopNetworkManager& guest = lobby.net[1];
            guest.session().player_sync_table(1).set(key, std::int64_t{77});
            lobby.run(4);
            REQUIRE(host.session().player_sync_table(1).get(key) == before);
        }
        for (const char* key : {"team", "isSeeker", "isCaught", "joinedLate", "modeText", "meritTitle"}) {
            const auto before = host.session().player_sync_table(1).get(key);
            mine.set(key, std::string("mine"));
            lobby.run(4);
            REQUIRE(host.session().player_sync_table(1).get(key) == before);
        }
        const auto title = [&](std::uint8_t i) {
            const auto v = host.session().player_sync_table(i).get("meritTitle");
            return v && std::holds_alternative<std::string>(*v) ? std::get<std::string>(*v) : std::string();
        };
        auto settle = [&] { lobby.run(); gm.tick(host, 0.1f, &lobby.game[0]); lobby.run(); };
        const auto merits = lobby.number(2, "meritCount");
        REQUIRE(!GameModeManager::award_merit(lobby.net[2], 2, MeritId::MindDuelist, &lobby.game[2]));
        REQUIRE(GameModeManager::award_merit(lobby.net[2], 2, MeritId::CampLegend, &lobby.game[2]));
        REQUIRE(!GameModeManager::award_merit(lobby.net[2], 2, MeritId::CampLegend, &lobby.game[2]));
        settle();
        const std::string earned = title(2);
        REQUIRE(!earned.empty() && lobby.number(2, "meritCount") == merits + 1);
        lobby.net[2].session().player_sync_table(2).set("titlePick", std::string("Mind Duelist"));
        settle();
        REQUIRE(title(2) == earned);
        REQUIRE(gm.handle_chat_command(lobby.net[2], &lobby.game[2], "/title clear"));
        settle();
        REQUIRE(title(2).empty());
        REQUIRE(gm.handle_chat_command(lobby.net[2], &lobby.game[2], "/title next"));
        settle();
        REQUIRE(!title(2).empty());
        lobby.net[1].stop();   // forget the made-up values
        lobby.run(20);
        REQUIRE(lobby.net[1].start_client("127.0.0.1", host.local_port(), "Player1"));
        lobby.run(20);
        lobby.spread_out();
    }
    {   // Freeze Tag: a teammate standing right there can't undo a freeze at once
        GameModeManager gm;
        gm.set_random_roles(false);
        lobby.place(0, 0.0f);
        lobby.place(1, 100.0f);
        lobby.place(2, 250.0f);
        lobby.run();
        gm.start_freeze_tag(host, &lobby.game[0], "", 300.0f);
        gm.tick(host, 0.1f, &lobby.game[0]);
        lobby.run();
        // The Tagger waits while the Runners get away
        std::array<GameModeFxState, 2> fx{};
        const auto held = [&](std::size_t i) {
            tick_gamemode_effects(lobby.net[i], gm, lobby.game[i], fx[i]);
            return fx[i].controls_paused;
        };
        REQUIRE(!lobby.flag(1, "isCaught") && held(0) && !held(1) && lobby.global("timer") == 300);
        REQUIRE(build_mode_hud_panel(lobby.net[1], gm).center_alert.find("RUN!") == 0);
        auto& calls = lobby.game[0].frozen_calls;
        calls.clear();
        gm.tick(host, 8.0f, &lobby.game[0]);
        REQUIRE(!held(0));
        REQUIRE(calls.size() == 1 && calls.back().find("[1]=1,") != std::string::npos);
        held(0);
        REQUIRE(calls.size() == 1);
        REQUIRE(lobby.flag(1, "isCaught") && !lobby.flag(2, "isCaught"));
        lobby.place(0, 3000.0f);
        lobby.run();
        gm.tick(host, 1.0f, &lobby.game[0]);
        REQUIRE(lobby.flag(1, "isCaught"));
        gm.tick(host, 0.6f, &lobby.game[0]);
        REQUIRE(!lobby.flag(1, "isCaught") && lobby.number(2, "score") == 25);
        held(0);
        REQUIRE(calls.size() == 2 && calls.back().find("__psycoop_set_frozen({})") != std::string::npos);
        // Clearing the round and disconnecting both remove previously sent indicators.
        host.session().player_sync_table(1).set("isCaught", true);
        held(0);
        REQUIRE(fx[0].frozen_mask == (std::uint32_t{1} << 1));
        auto& local_state = host.session().player_sync_table(0);
        local_state.set("isSeeker", false);
        local_state.set("isCaught", true);
        held(0);
        REQUIRE(fx[0].local_frozen_marker && calls.back().find("[-1]=1,") != std::string::npos);
        GameModeFxState disconnected_fx = fx[0];
        CoopNetworkManager disconnected;
        Game disconnected_game;
        tick_gamemode_effects(disconnected, gm, disconnected_game, disconnected_fx);
        REQUIRE(disconnected_fx.frozen_mask == 0 && !disconnected_fx.local_frozen_marker && disconnected_game.frozen_calls.size() == 1);
        local_state.set("isSeeker", true);
        local_state.set("isCaught", false);
        REQUIRE(disconnected_game.frozen_calls.back().find("__psycoop_set_frozen({})") != std::string::npos);
        // Runners who all leave don't win
        for (int i = 1; i < 4; ++i) lobby.game[i].level = "MMI1";
        lobby.run();
        gm.tick(host, 300.0f, &lobby.game[0]);
        REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.text("winner") == "TAGGERS");
        held(0);
        REQUIRE(fx[0].frozen_mask == 0 && calls.back().find("__psycoop_set_frozen({})") != std::string::npos);
        gm.stop_round(host, nullptr);
        lobby.spread_out();
    }
}

// The safe zone is sent to each player in the arena and removed on leaving or stopping.
void test_royale_zone_surface() {
    Lobby lobby;
    GameModeManager gm;
    auto& host = lobby.net[0];
    std::array<GameModeFxState, 4> fx{};
    const auto draw = [&](std::size_t i) {
        lobby.game[i].zone.clear();
        tick_gamemode_effects(lobby.net[i], gm, lobby.game[i], fx[i]);
        return lobby.game[i].zone;
    };
    REQUIRE(draw(0).empty() && draw(1).empty());
    gm.start_battle_royale(host, &lobby.game[0], "", 60.0f);
    lobby.run();
    const auto has_zone_blip = [&](std::size_t i) {
        const auto panel = build_mode_hud_panel(lobby.net[i], gm);
        for (const auto& blip : panel.radar_blips) if (blip.label == "ZONE") return true;
        return false;
    };
    for (std::size_t i = 0; i < 2; ++i) {
        REQUIRE(draw(i).empty() && !fx[i].br_zone_active && !has_zone_blip(i));
    }
    gm.tick(host, 30.5f, &lobby.game[0]);
    lobby.run();
    // A previous hunt or capture used the same ping slots as the new beacon.
    fx[0].last_goals = "ITEM|";
    lobby.game[0].objective_pings.clear();
    for (std::size_t i = 0; i < 2; ++i) {
        auto calls = draw(i);
        REQUIRE(calls.size() == 1 && calls[0].find("__psycoop_set_br_zone") != std::string::npos);
        REQUIRE(fx[i].br_zone_active && draw(i).empty() && has_zone_blip(i));
    }
    const auto& pings = lobby.game[0].objective_pings;
    REQUIRE(pings.size() == 2);
    REQUIRE(pings[0].find("__psycoop_hide_ping(90)") != std::string::npos);
    REQUIRE(pings[1].find("__psycoop_show_ping(90") != std::string::npos);
    // The guest's warning must follow the actual zone boundary in both directions.
    const float zx = lobby.coordinate("brZoneX");
    const float zz = lobby.coordinate("brZoneZ");
    const float radius = lobby.coordinate("brZoneRadius");
    lobby.place(1, zx, zz);
    lobby.run(12);
    auto panel = build_mode_hud_panel(lobby.net[1], gm);
    REQUIRE(panel.role_banner.find("IN SAFE ZONE") == 0 && panel.center_alert.empty());
    const auto center_edge = std::to_string(static_cast<int>(std::ceil(radius / 100.0))) + "m TO EDGE";
    REQUIRE(panel.role_banner.find(center_edge) != std::string::npos);
    REQUIRE(panel.progress_label.find("IN FINAL ZONE") != std::string::npos);
    lobby.net[1].session().global_sync_table().set("brHits", std::int64_t{3});
    lobby.net[1].session().player_sync_table(1).set("hitsLeft", std::int64_t{3});
    panel = build_mode_hud_panel(lobby.net[1], gm);
    REQUIRE(panel.role_banner.find("3 HITS LEFT") == 0 && panel.role_banner.find(center_edge) != std::string::npos);
    lobby.net[1].session().global_sync_table().set("brHits", std::int64_t{0});
    lobby.place(1, zx + radius + 125.0f, zz);
    lobby.run(12);
    panel = build_mode_hud_panel(lobby.net[1], gm);
    REQUIRE(panel.role_banner.find("OUTSIDE SAFE ZONE") == 0);
    REQUIRE(panel.role_banner.find("2m TO EDGE") != std::string::npos);
    const double final_radius = lobby.coordinate("brZoneEnd");
    const auto final_distance = std::to_string(static_cast<int>(std::ceil((radius + 125.0 - final_radius) / 100.0)));
    REQUIRE(panel.progress_label.find(final_distance + "m TO FINAL ZONE") != std::string::npos);
    REQUIRE(panel.center_alert.find("PSYCHIC STORM") != std::string::npos);
    lobby.place(1, zx, zz);
    lobby.run(12);
    panel = build_mode_hud_panel(lobby.net[1], gm);
    REQUIRE(panel.role_banner.find("IN SAFE ZONE") == 0 && panel.center_alert.empty());
    gm.tick(host, 20.0f, &lobby.game[0]);
    gm.tick(host, 5.0f, &lobby.game[0]);
    lobby.run();
    for (std::size_t i = 0; i < 2; ++i) {
        auto calls = draw(i);
        REQUIRE(!calls.empty() && calls[0].find("__psycoop_set_br_zone") != std::string::npos);
    }
    lobby.game[1].level = "MMI1";
    lobby.run();
    fx[1].resync_tick_counter = 179;
    auto calls = draw(1);
    REQUIRE(calls.size() == 1 && calls[0].find("__psycoop_clear_br_zone") != std::string::npos);
    gm.stop_round(host, nullptr);
    lobby.run();
    fx[0].resync_tick_counter = 179;
    calls = draw(0);
    REQUIRE(calls.size() == 1 && calls[0].find("__psycoop_clear_br_zone") != std::string::npos);
    // Objective markers also need cleanup when leaving the session.
    fx[1].last_goals = "ITEM|";
    lobby.net[1].leave_at_main_menu(lobby.game[1]);
    lobby.game[1].objective_pings.clear();
    draw(1);
    REQUIRE(fx[1].last_goals.empty() && lobby.game[1].objective_pings.size() == 1);
    REQUIRE(lobby.game[1].objective_pings[0].find("__psycoop_hide_ping(90)") != std::string::npos);
    lobby.game[1].objective_pings.clear();
    draw(1);
    REQUIRE(lobby.game[1].objective_pings.empty());
}

// Everyone in the arena is told where to draw the lava, whether it can hurt yet, and when to remove it
void test_lava_surface() {
    Lobby lobby;   // its own, so its level changes don't use up test_hunt_maps's flood limit
    auto& host = lobby.net[0];
    GameModeManager gm;
    std::array<GameModeFxState, 4> fx;
    const auto draw = [&](std::size_t i) {
        lobby.game[i].lava.clear();
        tick_gamemode_effects(lobby.net[i], gm, lobby.game[i], fx[i]);
        return lobby.game[i].lava.empty() ? std::string() : lobby.game[i].lava.back();
    };
    const auto at = [&](int hot) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "__psycoop_set_lava(%.2f, %d, ',')", lobby.coordinate("lavaY"), hot);
        return std::string(buf);
    };
    for (std::size_t i = 0; i < 2; ++i) REQUIRE(draw(i).empty());
    lobby.start_lava(gm, 300.0f);
    lobby.run();
    for (std::size_t i = 0; i < 2; ++i) {
        REQUIRE(draw(i).find(at(0)) != std::string::npos);
        REQUIRE(draw(i).empty()); // nothing changed, so nothing is sent
    }
    for (auto& g : lobby.game) g.state.position.y = 900.0f;
    lobby.run(20);
    gm.tick(host, 6.1f, &lobby.game[0]);
    lobby.run();
    for (std::size_t i = 0; i < 2; ++i) REQUIRE(draw(i).find(at(1)) != std::string::npos);
    const float before = lobby.coordinate("lavaY");
    gm.tick(host, 5.1f, &lobby.game[0]);
    lobby.run();
    REQUIRE(lobby.coordinate("lavaY") > before);
    for (std::size_t i = 0; i < 2; ++i) REQUIRE(draw(i).find(at(0)) != std::string::npos);
    // Gone outside the arena, and when the round stops
    lobby.game[1].level = "MMI1";
    lobby.run();
    REQUIRE(draw(1).find("__psycoop_set_lava") == std::string::npos);
    gm.stop_round(host, nullptr);
    lobby.run();
    REQUIRE(draw(0).find("__psycoop_clear_lava()") != std::string::npos);
}

// The lava climbs to just under the highest place players can get to, and they can knock each other in
void test_lava_climb() {
    Lobby lobby;
    auto& host = lobby.net[0];
    const auto wave = [&](GameModeManager& gm, float rest = 6.1f, float hot = 5.1f) {
        gm.tick(host, rest, &lobby.game[0]);
        gm.tick(host, hot, &lobby.game[0]);
        return lobby.coordinate("lavaY");
    };
    const auto stand = [&](std::array<float, 4> y) {
        for (std::size_t i = 0; i < 4; ++i) lobby.game[i].state.position.y = y[i];
        lobby.run(20);
    };
    {   // Up to 1.5 m under the highest collectible, in even steps, with time left at the top
        GameModeManager gm;
        lobby.game[0].highest = "2150";
        lobby.start_lava(gm, 180.0f);
        REQUIRE(host.friendly_fire());
        stand({1990, 1990, 1990, 1990});
        const float first = wave(gm);
        const float step = first - 55.0f;
        REQUIRE(step > 150.0f && step < 250.0f);
        REQUIRE(std::fabs(wave(gm) - first - step) < 10.0f);
        for (int i = 0; i < 9; ++i) wave(gm);
        REQUIRE(std::fabs(lobby.coordinate("lavaY") - 2000.0f) < 1.0f && lobby.global("timer") >= 40);
        // Someone finds a higher place, so the lava follows, and the next round knows about it
        stand({2500, 2500, 2500, 2500});
        wave(gm);
        wave(gm);
        REQUIRE(std::fabs(wave(gm) - 2460.0f) < 1.0f);
        gm.stop_round(host, &lobby.game[0]);
        REQUIRE(!host.friendly_fire());   // the host's own setting is back
        // A place reached in low gravity, or in the last session, doesn't count
        const auto next_step = [&] {
            stand({0, 0, 0, 0});
            lobby.start_lava(gm, 180.0f);
            stand({1990, 1990, 1990, 1990});
            const float rise = wave(gm) - 55.0f;
            gm.stop_round(host, nullptr);
            return rise;
        };
        REQUIRE(next_step() > step + 30.0f);
        host.set_physics_modifiers(50, 100);
        REQUIRE(std::fabs(next_step() - step) < 10.0f);
        host.set_physics_modifiers(100, 100);
        gm.reset_session();
        REQUIRE(std::fabs(next_step() - step) < 10.0f);
    }
    {   // A set rise still works
        GameModeManager gm;
        lobby.game[0].highest.clear();
        gm.set_setting(host, GameModeManager::LavaRise, 65.0f);
        lobby.start_lava(gm, 180.0f);
        const float before = lobby.coordinate("lavaY");
        stand({9000, 9000, 9000, 9000});
        REQUIRE(std::fabs(wave(gm) - before - 65.0f) < 0.01f);
        gm.stop_round(host, nullptr);
    }
    {   // Knocked in: credit for the player who did it. The last two fall together, and the higher one wins.
        GameModeManager gm;
        stand({0, 0, 0, 0});
        lobby.spread_out();
        lobby.place(2, 5300.0f);   // in reach of Player1
        lobby.start_lava(gm, 180.0f);
        stand({500, 500, 500, 500});
        gm.tick(host, 6.1f, &lobby.game[0]);
        lobby.game[1].state.anim_name = "anims/raz_melee_punch.jan#1";
        lobby.game[2].hit_by = "1:1";
        lobby.game[2].state.position.y = -200.0f;
        lobby.run(20);
        gm.tick(host, 0.1f, &lobby.game[0]);
        REQUIRE(lobby.flag(2, "isCaught") && lobby.number(1, "score") == 40);
        lobby.game[1].state.anim_name.clear();
        stand({-200, -100, -200, -300});
        gm.tick(host, 0.1f, &lobby.game[0]);
        REQUIRE(gm.round_state(host) == RoundState::Ended && !host.friendly_fire());
        REQUIRE(lobby.text("winner") == "Player1" && lobby.flag(0, "isCaught") && !lobby.flag(1, "isCaught"));
        gm.stop_round(host, nullptr);
    }
}

// A round keeps its players on its map
void test_locked_map() {
    Lobby lobby;
    auto& host = lobby.net[0];
    GameModeManager gm;
    std::array<GameModeFxState, 4> fx;
    const auto lock = [&](std::size_t i) {
        tick_gamemode_effects(lobby.net[i], gm, lobby.game[i], fx[i]);
        return lobby.game[i].locked;
    };
    REQUIRE(host.locked_map().empty() && lock(1).empty());
    lobby.start_lava(gm, 300.0f);
    lobby.run();
    REQUIRE(lock(0) == "__psycoop_locked_map = 'CAMA'" && lock(1) == lock(0));
    REQUIRE(!lobby.net[1].return_to_main_hub(lobby.game[1]) && !lobby.net[1].goto_world("milkman", lobby.game[1]));
    REQUIRE(!host.drop_world_portal("", lobby.game[0]) && !lobby.net[1].drop_world_portal("", lobby.game[1]));
    // The host refuses a portal from a guest that hasn't heard about the round
    auto& stale = lobby.net[1].session().global_sync_table();
    stale.set("roundState", std::int64_t{0});
    REQUIRE(lobby.net[1].drop_world_portal("", lobby.game[1]));
    lobby.run();
    REQUIRE(!host.active_world_portal(1));
    stale.set("roundState", std::int64_t{2});
    gm.handle_chat_command(host, &lobby.game[0], "/warp milkman");
    REQUIRE(lobby.game[0].level == "CAMA");

    // Someone who gets out anyway is brought back, the host too
    gm.tick(host, 0.1f, &lobby.game[0]);
    lobby.game[2].level = "MMI1";
    lobby.run();
    gm.tick(host, 1.0f, &lobby.game[0]);
    lobby.run();
    REQUIRE(lobby.game[2].level == "MMI1");
    gm.tick(host, 1.1f, &lobby.game[0]);
    lobby.run();
    REQUIRE(lobby.game[2].level == "CAMA" && !lobby.flag(2, "isCaught"));
    lobby.game[0].level = "MMI1";
    lobby.run();
    gm.tick(host, 2.1f, &lobby.game[0]);
    REQUIRE(lobby.game[0].level == "CAMA");
    // The same map by night is not somewhere else, and the main menu is left alone
    lobby.game[2].level = "CAMA_NIGHT";
    lobby.game[3].level = "STMU";
    lobby.run();
    gm.tick(host, 2.1f, &lobby.game[0]);
    lobby.run();
    REQUIRE(lobby.game[2].level == "CAMA_NIGHT" && lobby.game[3].level == "STMU");

    gm.stop_round(host, nullptr);
    lobby.run();
    REQUIRE(host.locked_map().empty() && lock(1) == "__psycoop_locked_map = ''");
    // Modes that travel stay open
    gm.set_mode(host, GameMode::BossRush);
    gm.start_boss_rush(host, nullptr);
    REQUIRE(host.locked_map().empty());
    gm.stop_round(host, nullptr);
    // So do modes from mods: players can still go back to the hub
    auto& shared = host.session().global_sync_table();
    shared.set("gamemode", std::string("mod_dash"));
    shared.set("roundState", std::int64_t{2});
    lobby.game[0].level = "MMI1";
    lobby.run();
    REQUIRE(host.is_teleport_blocked_by_mode() && host.locked_map().empty());
    REQUIRE(host.drop_world_portal("", lobby.game[0]));
    REQUIRE(host.return_to_main_hub(lobby.game[0]) && lobby.game[0].level == "CAMA");
}

void test_round_starts(Lobby& lobby) {
    auto& host = lobby.net[0];
    {   // Lava: everyone finishes up high, and the next round still starts from the ground
        GameModeManager gm;
        lobby.start_lava(gm, 30.0f);
        const float ground = lobby.coordinate("lavaY");
        for (auto& g : lobby.game) g.state.position.y = 900.0f;
        lobby.run();
        gm.tick(host, 31.0f, &lobby.game[0]);
        REQUIRE(gm.round_state(host) == RoundState::Ended);
        gm.tick(host, 31.0f, &lobby.game[0]);
        lobby.lava_go(gm);
        REQUIRE(gm.round_state(host) == RoundState::Active && lobby.coordinate("lavaY") == ground);
        // Two players still loading are still in it
        lobby.start_lava(gm, 300.0f);
        lobby.game[2].level = lobby.game[3].level = "MMI1";
        lobby.game[1].state.position.y = -100.0f;
        lobby.run(20);   // the host smooths positions, so let the drop finish
        gm.tick(host, 6.1f, &lobby.game[0]);
        REQUIRE(lobby.flag(1, "isCaught") && gm.round_state(host) == RoundState::Active);
        gm.stop_round(host, nullptr);
        for (auto& g : lobby.game) g.state.position.y = 0.0f;
        lobby.spread_out();
    }
    {   // King of the Mind: nothing is scored, and no time passes, until the arena has loaded
        GameModeManager gm;
        gm.start_king_of_the_mind(host, nullptr, "MMI1", 60.0f, 500);
        for (int t = 0; t < 10; ++t) gm.tick(host, 1.0f);
        REQUIRE(lobby.number(0, "score") == 0 && lobby.global("timer") == 60);
        for (auto& g : lobby.game) g.level = "MMI1";
        lobby.run();
        gm.tick(host, 1.1f);
        REQUIRE(lobby.number(0, "score") == 10 && lobby.global("timer") == 59);
        gm.stop_round(host, nullptr);
        lobby.spread_out();
    }
}

// Collected items stay collected, so Figment Hunt moves on.
void test_hunt_maps(Lobby& lobby) {
    auto& host = lobby.net[0];
    std::this_thread::sleep_for(std::chrono::seconds(2));   // the host allows 12 level changes at once, and then 2 a second
    GameModeManager gm;
    const auto next_round = [&] {
        gm.tick(host, 1.0f);   // everyone has arrived
        lobby.run();
        REQUIRE(lobby.flag_of("raceHold"));
        gm.tick(host, 3.1f);   // GO
        REQUIRE(!lobby.flag_of("raceHold"));
        gm.tick(host, 61.0f);
        REQUIRE(gm.round_state(host) == RoundState::Ended);
        gm.tick(host, 31.0f, &lobby.game[0]);
        lobby.run();
        REQUIRE(gm.round_state(host) == RoundState::Active);
        for (std::size_t i = 0; i < 4; ++i) {
            REQUIRE(host.session().network_players()[i].level_code == lobby.text("arenaLevel"));
        }
    };
    // There are no figments at camp, so the first round is somewhere else
    REQUIRE(gm.handle_chat_command(host, &lobby.game[0], "/modeset hunt_maps 0"));   // even with this off
    gm.start_figment_hunt(host, &lobby.game[0], "", 60.0f, 200);
    const std::string first = lobby.text("arenaLevel");
    REQUIRE(first != "CAMA");
    REQUIRE(gm.handle_chat_command(host, &lobby.game[0], "/modeset hunt_maps 1"));
    lobby.run();
    // Only a few rounds here: the host drops level changes that come this fast for long
    next_round();
    REQUIRE(lobby.text("arenaLevel") != "CAMA" && lobby.text("arenaLevel") != first);
    const std::string last = lobby.text("arenaLevel");
    REQUIRE(gm.handle_chat_command(host, &lobby.game[0], "/modeset hunt_maps 0"));
    next_round();
    REQUIRE(lobby.text("arenaLevel") == last);
    gm.stop_round(host, nullptr);
    lobby.spread_out();
}

// Every map comes up once before any repeats
void test_hunt_deck() {
    CoopNetworkManager host, guest;   // rounds only follow on with two players
    host.set_lan_broadcast_enabled(false);
    REQUIRE(host.start_host(0, "Host") && guest.start_client("127.0.0.1", host.local_port(), "Guest"));
    Game game, guest_game;
    game.level = guest_game.level = "CAMA";
    game.state.health = guest_game.state.health = 10;
    for (int t = 0; t < 100 && !guest.is_connected(); ++t) {
        host.tick(game, 0.04f);
        guest.tick(guest_game, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    REQUIRE(guest.is_connected());
    GameModeManager gm;
    gm.start_figment_hunt(host, &game, "", 60.0f, 200);
    host.tick(game, 0.04f);
    std::set<std::string> seen{game.level};
    for (int i = 0; i < 16; ++i) {
        gm.tick(host, 31.0f);   // stops waiting for the guest, who never leaves the camp
        gm.tick(host, 3.1f);
        gm.tick(host, 61.0f);
        REQUIRE(gm.round_state(host) == RoundState::Ended);
        gm.tick(host, 31.0f, &game);
        host.tick(game, 0.04f);
        REQUIRE(gm.round_state(host) == RoundState::Active);
        seen.insert(game.level);
    }
    REQUIRE(seen.size() == 17 && !seen.count("CAMA"));
    guest.stop();
    host.stop();
}

// Knocking out whoever has the crown takes it. If nobody did, or they've gone, it's dropped.
void test_crown_knockout(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    int hits = 20;
    const auto start = [&] {
        lobby.game[0].state.health = 10;
        lobby.game[3].level = "CAMA";
        lobby.run();
        gm.start_psychic_crown(host, &lobby.game[0], "", 300.0f, 500);
        const Vec3 crown{lobby.coordinate("crownX"), lobby.coordinate("crownY"), lobby.coordinate("crownZ")};
        for (std::size_t i = 0; i < 4; ++i) lobby.game[i].state.position = crown;
        lobby.game[1].state.position.x += 9000.0f;
        lobby.game[2].state.position.x += 300.0f;   // closest, but not the one who hit
        lobby.game[3].state.position.x += 900.0f;
        lobby.run(20);
        gm.tick(host, 0.1f, &lobby.game[0]);
        REQUIRE(lobby.global("crownHolderIdx") == 0 && host.friendly_fire());
    };
    const auto hit = [&] {
        lobby.game[3].state.anim_name = "anims/dartnew/Chop_Right.jan#4";
        lobby.run();
        gm.tick(host, 0.1f, &lobby.game[0]);
        lobby.game[0].hit_by = "3:" + std::to_string(++hits);
        lobby.run();
        gm.tick(host, 0.1f, &lobby.game[0]);
    };
    const auto knock_out = [&] {
        lobby.game[0].state.health = 0;
        lobby.run();
        gm.tick(host, 0.1f, &lobby.game[0]);
    };
    start();
    hit();
    knock_out();
    REQUIRE(lobby.global("crownHolderIdx") == 3 && lobby.number(3, "score") == 25 && lobby.number(3, "tags") == 1);
    REQUIRE(lobby.number(2, "tags") == 0);

    start();
    hit();
    lobby.game[3].level = "BBA1";
    knock_out();
    REQUIRE(lobby.global("crownHolderIdx") != 3 && lobby.global("crownHolderIdx") != 0 && lobby.number(3, "score") == 0);

    // Nobody gets paid for a fall, and whoever fell can't pick it up again until they're back
    start();
    lobby.game[3].state.anim_name.clear();
    knock_out();
    REQUIRE(lobby.global("crownHolderIdx") == -1 && lobby.number(2, "score") == 0 && lobby.number(3, "score") == 0);
    gm.tick(host, 0.1f, &lobby.game[0]);
    REQUIRE(lobby.global("crownHolderIdx") == -1);
    gm.stop_round(host, &lobby.game[0]);
    REQUIRE(!host.friendly_fire());
    lobby.game[0].hit_by.clear();
    lobby.spread_out();
}

// Going from the Hangout to the story can't write over a story that was never loaded
void test_hangout_to_story() {
    const auto dir = std::filesystem::temp_directory_path() / "brain_tumbler_test_hangout_save";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    CoopSaveData story{};
    story.slot_id = "slot1";
    story.last_level = "MMI1";
    story.progression.psi_rank = 24;
    REQUIRE(CoopSaveStore::save(dir, story));
    const auto rank = [&](const char* slot) {
        CoopSaveData in{};
        return CoopSaveStore::load(dir, slot, in) ? in.progression.psi_rank : -1;
    };
    const auto broken = CoopSaveStore::slot_path(dir, "slot3");
    std::ofstream(broken) << "from a newer version\n";
    for (const char* slot : {"slot1", "slot2"}) {
        const bool taken = std::string(slot) == "slot1";
        CoopNetworkManager host;
        Game game;
        GameModeManager gm;
        host.set_lan_broadcast_enabled(false);
        host.configure_coop_options(false, false, slot, dir.string());
        host.set_gamemode("freeroam");
        REQUIRE(host.start_host(0, "Host"));
        host.tick(game, 0.04f);
        gm.set_mode(host, GameMode::FreeRoam, &game);
        REQUIRE(gm.list_modes(host).front().id == "freeroam" && gm.list_modes(host)[1].id == "coop");
        gm.set_mode(host, GameMode::Coop, &game);
        // By itself it leaves the other story alone. When the host asks, it goes in an empty slot.
        if (taken) REQUIRE(!host.save_coop_progress(&game, true) && !host.story_has_slot());
        REQUIRE(host.save_coop_progress(&game, false) && host.story_has_slot());
        REQUIRE(host.coop_save_slot() == "slot2" && host.story_saved_at() > 0);
        REQUIRE(host.save_coop_progress(&game, true));   // the slot it made is its own
        host.stop();
        REQUIRE(rank("slot1") == 24 && rank("slot2") >= 0);
        if (taken) REQUIRE(CoopSaveStore::remove(dir, "slot2"));
    }
    // With no empty slot, nothing is written over: a save that can't be read, or no slot chosen
    for (const char* slot : {"slot1", "slot3", ""}) {
        CoopNetworkManager host;
        Game game;
        host.set_lan_broadcast_enabled(false);
        host.configure_coop_options(false, false, slot, dir.string());
        host.set_gamemode("coop");
        REQUIRE(host.start_host(0, "Host"));
        REQUIRE(host.story_has_slot() == (std::string(slot) == "slot1") && (host.story_saved_at() > 0) == host.story_has_slot());
        REQUIRE(host.save_coop_progress(&game, false) == (std::string(slot) == "slot1"));
        host.stop();
    }
    std::string line;
    REQUIRE(std::getline(std::ifstream(broken), line) && line == "from a newer version");
    REQUIRE(rank("slot1") == 24);
    std::filesystem::remove_all(dir, ec);
}

void test_shared_options(Lobby& lobby) {
    auto& host = lobby.net[0];
    auto& guest = lobby.net[1];
    GameModeManager gm;
    REQUIRE(guest.shared_tweak_list() == host.shared_tweak_list());
    REQUIRE(gm.handle_chat_command(host, nullptr, "/fixbugs on") && gm.handle_chat_command(host, nullptr, "/ammo"));
    REQUIRE(gm.handle_chat_command(guest, nullptr, "/regen on"));   // only the host can
    REQUIRE(gm.handle_chat_command(host, nullptr, "/enemydmg 0") && host.enemy_damage_pct() == 0);
    lobby.run();
    REQUIRE(guest.shared_tweak_list().find(",unlimited_ammo,fix_all,") != std::string::npos);
    REQUIRE(guest.shared_tweak_list().find("regenerate_health") == std::string::npos);
    REQUIRE(guest.enemy_damage_pct() == 0);
    REQUIRE(gm.handle_chat_command(host, nullptr, "/noshake on"));
    lobby.run();
    REQUIRE(guest.shared_tweak_list().find(",disable_camera_shake,") != std::string::npos);
    REQUIRE(gm.handle_chat_command(host, nullptr, "/noshake off"));
    lobby.run();
    REQUIRE(guest.shared_tweak_list().find("disable_camera_shake") == std::string::npos);
    host.set_enemies_attack(false, nullptr);
    REQUIRE(host.shared_tweak_list().find(",calm_predators,") != std::string::npos);
    host.set_enemies_attack(true, nullptr);
    gm.handle_chat_command(host, nullptr, "/fixbugs off");
    gm.handle_chat_command(host, nullptr, "/ammo off");
    gm.handle_chat_command(host, nullptr, "/enemydmg 100");
    lobby.run();
    REQUIRE(guest.shared_tweak_list() == host.shared_tweak_list() && guest.enemy_damage_pct() == 100);
}

// Silly rules stack when they don't clash, and everyone can pick the next round's
void test_chaos(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    lobby.spread_out();
    REQUIRE(GameModeManager::chaos_can_stack(1, 6) && GameModeManager::chaos_can_stack(6, 1));
    REQUIRE(!GameModeManager::chaos_can_stack(2, 6) && !GameModeManager::chaos_can_stack(1, 1) && !GameModeManager::chaos_can_stack(1, 9));
    gm.handle_chat_command(host, &lobby.game[0], "/chaos 1 6");
    REQUIRE(host.gravity_pct() == 50 && host.player_speed_pct() == 150 && host.player_scale_pct() == 160);
    REQUIRE(lobby.text("chaosMutator").rfind("MOON GIANTS + TURBO (", 0) == 0);
    gm.handle_chat_command(host, &lobby.game[0], "/chaos 2 6");   // two speeds: nothing changes
    REQUIRE(host.player_scale_pct() == 160);
    gm.handle_chat_command(host, &lobby.game[0], "/chaos off");
    REQUIRE(host.gravity_pct() == 100 && host.player_speed_pct() == 100 && host.player_scale_pct() == 100);

    const auto end_round = [&] {
        gm.tick(host, 0.04f);
        gm.tick(host, 61.0f);
        REQUIRE(gm.round_state(host) == RoundState::Ended);
        gm.tick(host, 0.04f);
        lobby.run();
    };
    gm.set_mode(host, GameMode::FreezeTag);
    gm.handle_chat_command(host, &lobby.game[0], "/chaos vote on");
    gm.start_freeze_tag(host, nullptr, "", 60.0f);
    REQUIRE(GameModeManager::chaos_choices(host).empty());
    end_round();
    auto choices = GameModeManager::chaos_choices(lobby.net[2]);
    REQUIRE(choices.size() == 4 && choices[0].name == "NORMAL RULES" && choices[3].name.find(" + ") != std::string::npos);
    GameModeManager guest_modes;
    guest_modes.handle_chat_command(lobby.net[1], &lobby.game[1], "/pick 3");
    guest_modes.handle_chat_command(lobby.net[2], &lobby.game[2], "/pick 3");
    guest_modes.handle_chat_command(lobby.net[3], &lobby.game[3], "/pick 9");   // no such choice
    gm.handle_chat_command(host, &lobby.game[0], "/pick 1");
    lobby.run();
    choices = GameModeManager::chaos_choices(host);
    REQUIRE(choices[1].votes == 1 && choices[3].votes == 2 && choices[0].votes == 0);
    const auto panel = build_mode_hud_panel(lobby.net[1], guest_modes);
    REQUIRE(std::any_of(panel.scoreboard_lines.begin(), panel.scoreboard_lines.end(),
                        [](const std::string& l) { return l.rfind("/pick 3", 0) == 0 && l.find("(2)") != std::string::npos; }));
    for (int i = 0; i < 70 && gm.round_state(host) == RoundState::Ended; ++i) gm.tick(host, 0.5f);
    REQUIRE(gm.round_state(host) == RoundState::Active && lobby.text("chaosMutator").rfind(choices[3].name + " (", 0) == 0);
    REQUIRE(GameModeManager::chaos_choices(host).empty());

    // Nobody picks, so it stays as it is. Everyone being ready starts the next round at once.
    const std::string kept = lobby.text("chaosMutator");
    end_round();
    REQUIRE(GameModeManager::chaos_choices(host).size() == 4);
    for (std::size_t i = 0; i < 3; ++i) lobby.net[i].toggle_local_ready(lobby.game[i]);
    lobby.run();
    gm.tick(host, 0.1f);
    REQUIRE(gm.round_state(host) == RoundState::Ended);
    lobby.net[3].toggle_local_ready(lobby.game[3]);
    lobby.run();
    gm.tick(host, 0.1f);
    REQUIRE(gm.round_state(host) == RoundState::Active && lobby.text("chaosMutator") == kept && !lobby.flag(1, "ready"));

    // Changing the mode calls the vote off
    end_round();
    gm.set_mode(host, GameMode::Coop);
    gm.tick(host, 0.1f);
    REQUIRE(GameModeManager::chaos_choices(host).empty());
    gm.handle_chat_command(host, &lobby.game[0], "/chaos vote off");
    gm.handle_chat_command(host, &lobby.game[0], "/chaos off");

    // A mode can come up twice as often
    gm.handle_chat_command(host, nullptr, "/playlist twice potato");
    REQUIRE(gm.playlist_share("hot_potato") == 2 && gm.playlist_share("keep_away") == 1);
    int bombs = 0;
    for (int i = 0; i < 26; ++i) if (gm.advance_playlist_mode(host, nullptr, false) == GameMode::HotPotato) ++bombs;
    REQUIRE(bombs == 4);
    gm.handle_chat_command(host, nullptr, "/playlist twice potato");
    REQUIRE(gm.playlist_share("hot_potato") == 1);
    gm.set_mode(host, GameMode::Coop);
}

void test_boss_rush_options(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    const auto file = std::filesystem::temp_directory_path() / "psycoop_boss_test" / "boss-rush-times.txt";
    std::filesystem::remove_all(file.parent_path());
    gm.set_boss_times_file(file.string());
    lobby.spread_out();
    for (const char* off : {"linda", "tank", "kochamara", "den_mother", "odio"}) {
        gm.handle_chat_command(host, nullptr, std::string("/modeset boss_") + off + " 0");
    }
    gm.set_mode(host, GameMode::BossRush);
    const auto run = [&](float per_boss) {
        gm.start_boss_rush(host, nullptr);
        REQUIRE(lobby.global("bossStageTotal") == 2 && lobby.text("arenaLevel") == "THFB");
        gm.tick(host, per_boss);
        REQUIRE(gm.advance_boss_rush_stage(host, nullptr, false));
        REQUIRE(lobby.text("arenaLevel") == "MCBB" && gm.round_state(host) == RoundState::Active);
        gm.tick(host, per_boss);
        REQUIRE(gm.advance_boss_rush_stage(host, nullptr, false));
        REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.text("winner").rfind("TEAM", 0) == 0);
        gm.tick(host, 0.1f);
    };
    run(65.0f);
    REQUIRE(lobby.text("roundHighlights").find("Jasper Rolls 01:05, The Butcher 01:05") != std::string::npos);
    REQUIRE(lobby.text("roundHighlights").find("Best time: 02:10 by Player0 & Player1") != std::string::npos);
    run(50.0f);
    REQUIRE(lobby.text("roundHighlights").find("Best time: 01:40") != std::string::npos);
    run(90.0f);
    REQUIRE(lobby.text("roundHighlights").find("Best time: 01:40") != std::string::npos);

    // One of the two, at random
    std::set<std::string> first;
    gm.handle_chat_command(host, nullptr, "/modeset boss_count 1");
    for (int i = 0; i < 40; ++i) {
        gm.start_boss_rush(host, nullptr);
        REQUIRE(lobby.global("bossStageTotal") == 1);
        first.insert(lobby.text("arenaLevel"));
    }
    REQUIRE(first == (std::set<std::string>{"THFB", "MCBB"}));

    // Two lives between them. Staying down costs one, not one each tick.
    gm.handle_chat_command(host, nullptr, "/modeset boss_lives 2");
    gm.start_boss_rush(host, nullptr);
    gm.tick(host, 0.1f);
    REQUIRE(lobby.global("bossLives") == 2);
    host.session().player_sync_table(1).set("isDowned", true);
    for (int i = 0; i < 5; ++i) gm.tick(host, 0.1f);
    REQUIRE(lobby.global("bossLives") == 1 && gm.round_state(host) == RoundState::Active);
    host.session().player_sync_table(1).set("isDowned", false);
    host.session().player_sync_table(2).set("isDowned", true);
    gm.tick(host, 0.1f);
    REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.text("winner") == "NO ONE");
    REQUIRE(build_mode_hud_panel(host, gm).center_alert.find("RUN OVER: 0 OF ") == 0);
    host.session().global_sync_table().set("winner", std::string("TEAM (1:00)"));
    REQUIRE(build_mode_hud_panel(host, gm).center_alert == "BOSS RUSH CLEARED! TEAM (1:00)");
    host.session().player_sync_table(2).set("isDowned", false);
    gm.set_mode(host, GameMode::Coop);
    std::filesystem::remove_all(file.parent_path());
    lobby.spread_out();
}

// Everyone at a mode's own spot, or far away from everything
void put(Lobby& lobby, std::size_t i, const Vec3& at) { lobby.game[i].state.position = at; }

void test_marked_spots(Lobby& lobby) {
    auto& host = lobby.net[0];
    auto& game = lobby.game[0];
    GameModeManager gm;
    const auto file = std::filesystem::temp_directory_path() / "psycoop_spots_test" / "arena-spots.txt";
    std::filesystem::remove_all(file.parent_path());
    lobby.spread_out();
    const std::string level = game.level;
    const std::string scanned = game.spots;
    game.spots = "1,2,3;4000,5,6;8000,8,9";
    const auto mark_at = [&](float x, const char* command = "/markspot") {
        game.state.position = Vec3{x, 20.0f, -30.0f};
        lobby.run(3);
        gm.handle_chat_command(host, &game, command);
    };
    mark_at(500.0f);                                    // nowhere to save it
    REQUIRE(gm.map_spots(&game, level).size() == 3);
    gm.set_arena_spots_file(file.string());
    mark_at(500.0f);
    REQUIRE(gm.map_spots(&game, level).size() == 3);    // one isn't enough to play with
    mark_at(600.0f);                                    // too close to the first
    REQUIRE(gm.map_spots(&game, level).size() == 3);
    mark_at(2500.0f);
    REQUIRE(gm.map_spots(&game, level).size() == 2);
    REQUIRE(gm.map_spots(&game, level)[1].x == 2500.0f && gm.map_spots(&game, level)[1].z == -30.0f);
    REQUIRE(gm.map_spots(&game, "ELSE").size() == 3);   // other maps keep the scan
    GameModeManager later;                              // kept for the next session
    later.set_arena_spots_file(file.string());
    REQUIRE(later.map_spots(&game, level).size() == 2);
    gm.handle_chat_command(lobby.net[1], &lobby.game[1], "/markspot clear");   // guests can't
    REQUIRE(gm.map_spots(&game, level).size() == 2);
    mark_at(0.0f, "/markspot undo");
    REQUIRE(gm.map_spots(&game, level).size() == 3);
    mark_at(5000.0f);
    REQUIRE(gm.map_spots(&game, level).size() == 2);
    mark_at(0.0f, "/markspot clear");
    REQUIRE(gm.map_spots(&game, level).size() == 3);
    game.spots = scanned;
    std::filesystem::remove_all(file.parent_path());
    lobby.spread_out();
}

void test_capture_brain(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    lobby.spread_out();
    const auto team = [&](std::uint8_t i) { return GameModeManager::team_of(host, i); };
    const auto spot = [&](int side, const std::string& what) {
        const std::string key = "brain" + std::to_string(side) + what;
        return Vec3{lobby.coordinate((key + "X").c_str()), lobby.coordinate((key + "Y").c_str()), lobby.coordinate((key + "Z").c_str())};
    };
    const auto carrier = [&](int side) { return lobby.global(("brain" + std::to_string(side) + "Carrier").c_str()); };
    const auto settle = [&] { lobby.run(20); gm.tick(host, 0.1f); };

    host.set_friendly_fire(false);
    gm.handle_chat_command(host, nullptr, "/mode brain");
    gm.handle_chat_command(host, nullptr, "/modeset brain_goal 2");
    gm.start_capture_brain(host, &lobby.game[0], "", 120.0f);
    gm.tick(host, 0.1f);
    REQUIRE(GameModeManager::teams_on(host) && host.friendly_fire() && lobby.global("scoreGoal") == 2);
    lobby.run(20);
    gm.tick(host, 0.1f, &lobby.game[0]);
    lobby.run(20);
    // Everyone was moved to their own jar
    for (std::uint8_t i = 0; i < 4; ++i) {
        const Vec3 jar = spot(team(i), "Jar");
        REQUIRE(std::hypot(lobby.game[i].state.position.x - jar.x, lobby.game[i].state.position.z - jar.z) < 120.0f);
    }
    for (int i = 0; i < 35; ++i) gm.tick(host, 0.1f);   // the first three seconds are safe
    REQUIRE(carrier(1) == -1 && carrier(2) == -1);

    std::uint8_t red = 0xFF, blue = 0xFF;
    for (std::uint8_t i = 0; i < 4; ++i) (team(i) == 1 ? red : blue) = i;
    const Vec3 away{90000.0f, 0.0f, 90000.0f};
    for (std::uint8_t i = 0; i < 4; ++i) put(lobby, i, Vec3{away.x + 3000.0f * i, 0.0f, away.z});
    settle();

    // Red takes blue's brain, is caught by blue after the head start, and it goes home
    put(lobby, red, spot(2, "Jar"));
    settle();
    REQUIRE(carrier(2) == red && carrier(1) == -1);
    REQUIRE(mode_objectives(host, gm).size() <= 2);
    put(lobby, blue, spot(2, "Jar"));
    settle();
    REQUIRE(carrier(2) == red);
    for (int i = 0; i < 25; ++i) gm.tick(host, 0.1f);
    REQUIRE(carrier(2) != red && lobby.number(blue, "tags") == 1);

    // Knocked out on the way: the brain lies there, and goes back by itself
    put(lobby, blue, away);
    lobby.run(20);
    for (int i = 0; i < 25 && carrier(2) != red; ++i) gm.tick(host, 0.1f);
    REQUIRE(carrier(2) == red);
    const Vec3 halfway{away.x - 5000.0f, 0.0f, away.z};
    put(lobby, red, halfway);
    settle();
    host.session().player_sync_table(red).set("isDowned", true);
    gm.tick(host, 0.1f);
    REQUIRE(carrier(2) == -1 && !lobby.flag_of("brain2Home") && std::fabs(spot(2, "").x - halfway.x) < 5.0f);
    put(lobby, red, away);
    lobby.run(20);
    host.session().player_sync_table(red).set("isDowned", false);
    for (int i = 0; i < 160; ++i) gm.tick(host, 0.1f);
    REQUIRE(lobby.flag_of("brain2Home"));

    // Two captures win it for the team
    for (int round = 1; round <= 2; ++round) {
        if (round == 2) lobby.game[red].level = "CAMA_NIGHT";   // the same map at night
        put(lobby, red, spot(2, "Jar"));
        lobby.run(20);
        for (int i = 0; i < 25 && carrier(2) != red; ++i) gm.tick(host, 0.1f);
        REQUIRE(carrier(2) == red);
        lobby.run(12);
        const auto goals = mode_objectives(lobby.net[red], gm);
        REQUIRE(!goals.empty());
        REQUIRE(goals[0].label == "YOUR JAR");
        const int local_team = GameModeManager::team_of(lobby.net[red], lobby.net[red].local_global_index());
        REQUIRE(local_team == 1 || local_team == 2);
        REQUIRE(std::fabs(goals[0].r - (local_team == 1 ? 1.0f : 0.30f)) < 0.0001f);
        REQUIRE(std::fabs(goals[0].g - (local_team == 1 ? 0.35f : 0.60f)) < 0.0001f);
        REQUIRE(std::fabs(goals[0].b - (local_team == 1 ? 0.30f : 1.0f)) < 0.0001f);
        const ModeHudPanel panel = build_mode_hud_panel(host, gm);
        REQUIRE(panel.title.find("CAPTURE THE BRAIN") != std::string::npos);
        put(lobby, red, spot(1, "Jar"));
        settle();
        REQUIRE(lobby.number(red, "score") == round && carrier(2) == -1);
    }
    REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.text("winner") == "RED TEAM" && !host.friendly_fire());

    // A tie goes on for a minute, and the next brain wins
    lobby.spread_out();
    for (std::uint8_t i = 0; i < 4; ++i) host.session().player_sync_table(i).set("wins", std::int64_t{0});
    gm.start_capture_brain(host, &lobby.game[0], "", 60.0f);
    gm.tick(host, 0.1f);
    lobby.run(20);
    gm.tick(host, 0.1f, &lobby.game[0]);
    lobby.run(20);
    for (std::uint8_t i = 0; i < 4; ++i) (team(i) == 1 ? red : blue) = i;
    for (std::uint8_t i = 0; i < 4; ++i) put(lobby, i, Vec3{away.x + 3000.0f * i, 0.0f, away.z});
    settle();
    gm.tick(host, 60.0f);
    REQUIRE(gm.round_state(host) == RoundState::Active && lobby.flag_of("overtime") && lobby.global("timer") == 60);
    for (int i = 0; i < 35; ++i) gm.tick(host, 0.1f);   // the first three seconds are safe
    put(lobby, blue, spot(1, "Jar"));
    settle();
    REQUIRE(carrier(1) == blue);
    put(lobby, blue, spot(2, "Jar"));
    settle();
    REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.text("winner") == "BLUE TEAM" && lobby.number(blue, "wins") == 1);
}

// Second and third place count, and a checkpoint nobody can get to moves
void test_race_places(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    lobby.spread_out();
    for (std::uint8_t i = 0; i < 4; ++i) host.session().player_sync_table(i).set("wins", std::int64_t{0});
    gm.start_mental_race(host, &lobby.game[0], "", 300.0f);
    lobby.run();
    for (int i = 0; i < 12; ++i) gm.tick(host, 1.0f, &lobby.game[0]);
    lobby.run();
    const auto checkpoint = [&](int cp) {
        const std::string at = "raceCp" + std::to_string(cp);
        return Vec3{lobby.coordinate(at + "X"), lobby.coordinate(at + "Y"), lobby.coordinate(at + "Z")};
    };
    const auto clear = [&](std::uint8_t who, int cp) {
        put(lobby, who, checkpoint(cp));
        for (int i = 0; i < 20 && lobby.number(who, "checkpoint") == cp; ++i) {
            lobby.run();
            gm.tick(host, 0.1f, &lobby.game[0]);
        }
        REQUIRE(lobby.number(who, "checkpoint") == cp + 1);
    };
    clear(1, 0);
    const Vec3 before = checkpoint(1);
    put(lobby, 1, Vec3{40000.0f, 0.0f, 0.0f});
    lobby.run();
    for (int i = 0; i < 59; ++i) gm.tick(host, 1.0f, &lobby.game[0]);
    REQUIRE(checkpoint(1).x == before.x && checkpoint(1).z == before.z);
    for (int i = 0; i < 2; ++i) gm.tick(host, 1.0f, &lobby.game[0]);
    REQUIRE(std::hypot(checkpoint(1).x, checkpoint(1).z) < 60.0f);   // the start line
    for (int cp = 1; cp < 5; ++cp) clear(1, cp);
    REQUIRE(gm.round_state(host) == RoundState::Active && lobby.text("raceFirst") == "Player1" && lobby.global("timer") <= 20);
    REQUIRE(lobby.number(1, "score") == 225 && lobby.number(1, "wins") == 0);
    for (int cp = 0; cp < 5; ++cp) clear(2, cp);
    REQUIRE(lobby.number(2, "racePlace") == 2 && lobby.number(2, "score") == 185);
    lobby.run();
    REQUIRE(build_mode_hud_panel(lobby.net[2], gm).role_banner == "YOU FINISHED IN PLACE 2!");
    gm.tick(host, 20.0f, &lobby.game[0]);
    REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.text("winner") == "Player1");
    REQUIRE(lobby.number(1, "wins") == 1 && lobby.number(2, "wins") == 0 && lobby.text("winnerSlots") == ",1,");
    gm.stop_round(host, nullptr);

    // If the first to finish leaves, the best of the rest wins
    lobby.spread_out();
    gm.start_mental_race(host, &lobby.game[0], "", 300.0f);
    lobby.run();
    for (int i = 0; i < 12; ++i) gm.tick(host, 1.0f, &lobby.game[0]);
    lobby.run();
    for (int cp = 0; cp < 4; ++cp) clear(3, cp);
    gm.tick(host, static_cast<float>(lobby.global("timer")) - 5.0f, &lobby.game[0]);   // almost out of time
    clear(3, 4);
    REQUIRE(lobby.text("raceFirst") == "Player3" && lobby.global("timer") >= 19);   // the others still get 20 seconds
    clear(2, 0);
    lobby.net[3].stop();
    lobby.run(20);
    gm.tick(host, 0.1f, &lobby.game[0]);
    REQUIRE(lobby.text("raceFirst").empty());
    gm.tick(host, 20.0f, &lobby.game[0]);
    REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.text("winner") == "Player2");
    gm.stop_round(host, nullptr);
    REQUIRE(lobby.net[3].start_client("127.0.0.1", host.local_port(), "Player3"));
    lobby.run(20);
    lobby.spread_out();
}

// Battle Royale can count hits instead of health, and be played in teams.
void test_royale_hits_and_teams(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    lobby.spread_out();
    for (auto& g : lobby.game) g.hit_by = "-";
    lobby.run(20);
    gm.handle_chat_command(host, nullptr, "/mode br");
    const auto start = [&](const char* hits, const char* teams) {
        gm.handle_chat_command(host, nullptr, std::string("/modeset br_hits ") + hits);
        gm.handle_chat_command(host, nullptr, std::string("/modeset br_teams ") + teams);
        gm.start_battle_royale(host, &lobby.game[0], "", 60.0f);
        for (std::size_t i = 0; i < 4; ++i) lobby.place(i, lobby.coordinate("brZoneX") + 50.0f * static_cast<float>(i), lobby.coordinate("brZoneZ"));
        lobby.run(20);
        gm.tick(host, 30.5f, &lobby.game[0]);
        gm.tick(host, 0.1f, &lobby.game[0]);
        REQUIRE(gm.round_state(host) == RoundState::Active);
    };
    int count = 100;
    const auto hit = [&](std::uint8_t by, std::uint8_t who, bool attacks = true) {
        lobby.game[by].state.anim_name = attacks ? "PsiBlast" : "Idle";
        lobby.run(12);
        gm.tick(host, 0.1f, &lobby.game[0]);
        lobby.game[who].hit_by = std::to_string(by) + ":" + std::to_string(++count);
        lobby.run(20);
        gm.tick(host, 0.1f, &lobby.game[0]);
        lobby.game[by].state.anim_name = "Idle";
        lobby.run(12);
    };
    const auto wait = [&](int ticks) { for (int i = 0; i < ticks; ++i) gm.tick(host, 0.1f, &lobby.game[0]); };
    GameModeFxState fx;
    start("2", "0");
    REQUIRE(lobby.number(2, "hitsLeft") == 2 && lobby.global("brHits") == 2 && lobby.global("scoreGoal") == 0);
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    REQUIRE(lobby.game[0].push_only == "__psycoop_push_only = 1");
    gm.handle_chat_command(host, nullptr, "/modeset br_hits 0");   // counts from the next round
    hit(1, 2, false);   // nobody saw 1 attack
    REQUIRE(lobby.number(2, "hitsLeft") == 2);
    wait(35);           // attacks are remembered for a moment
    hit(1, 2);
    REQUIRE(lobby.number(2, "hitsLeft") == 1 && lobby.number(1, "score") == 10);
    REQUIRE(build_mode_hud_panel(lobby.net[2], gm).role_banner.rfind("1 HIT LEFT", 0) == 0);
    hit(1, 2);          // too soon after the last one
    REQUIRE(lobby.number(2, "hitsLeft") == 1);
    lobby.net[2].session().player_sync_table(2).set("hitsLeft", std::int64_t{9});   // a guest can't change its own
    wait(20);
    lobby.run(12);
    hit(1, 2);
    REQUIRE(lobby.flag(2, "isCaught") && lobby.number(1, "tags") == 1 && gm.round_state(host) == RoundState::Active);
    gm.stop_round(host, &lobby.game[0]);

    // In teams, the round is over once one side is out, and everyone on the other side wins
    start("1", "1");
    std::vector<std::uint8_t> red, blue;
    const auto read_teams = [&] {   // the sides can change each round
        red.clear();
        blue.clear();
        for (std::uint8_t i = 0; i < 4; ++i) (GameModeManager::team_of(host, i) == 1 ? red : blue).push_back(i);
        REQUIRE(red.size() == 2 && blue.size() == 2);
    };
    read_teams();
    const std::int64_t won = lobby.number(red[1], "wins"), lost = lobby.number(blue[1], "wins");
    hit(red[0], red[1]);
    REQUIRE(!lobby.flag(red[1], "isCaught"));
    hit(red[0], blue[0]);
    REQUIRE(lobby.flag(blue[0], "isCaught") && gm.round_state(host) == RoundState::Active);
    REQUIRE(build_mode_hud_panel(host, gm).subtitle.find("RED 2, BLUE 1") != std::string::npos);
    hit(red[0], blue[1]);
    REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.text("winner") == "RED TEAM");
    REQUIRE(lobby.number(red[1], "wins") == won + 1 && lobby.number(blue[1], "wins") == lost);

    // Time runs out: the side with more players left wins
    start("1", "1");
    read_teams();
    hit(blue[0], red[0]);
    REQUIRE(lobby.flag(red[0], "isCaught"));
    host.session().player_sync_table(red[1]).set("score", std::int64_t{900});
    for (int i = 0; i < 700 && gm.round_state(host) == RoundState::Active; ++i) gm.tick(host, 0.1f, &lobby.game[0]);
    REQUIRE(lobby.text("winner") == "BLUE TEAM");
    gm.stop_round(host, &lobby.game[0]);

    // Without the setting it's played with health, and hits hurt
    start("0", "0");
    hit(1, 2);
    REQUIRE(!lobby.flag(2, "isCaught") && lobby.number(1, "score") == 0);
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    REQUIRE(lobby.game[0].push_only == "__psycoop_push_only = 0");
    gm.stop_round(host, &lobby.game[0]);
    for (auto& g : lobby.game) g.hit_by = "";
    lobby.spread_out();
}

void test_web_busters(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    lobby.spread_out();
    gm.handle_chat_command(host, nullptr, "/mode webs");
    gm.handle_chat_command(host, nullptr, "/modeset web_count 4");
    const auto tick = [&](float dt = 0.1f) {
        lobby.run(12);
        gm.tick(host, dt, &lobby.game[0]);
    };
    // The Campgrounds have no cobwebs, so it's on a map that does
    gm.start_web_busters(host, &lobby.game[0], "", 60.0f);
    REQUIRE(GameModeManager::is_web_map(lobby.text("arenaLevel")) && !GameModeManager::is_web_map("CAMA"));
    for (int i = 0; i < 200 && !std::all_of(lobby.game.begin(), lobby.game.end(), [&](const Game& g) { return g.level == lobby.text("arenaLevel"); }); ++i) tick();
    const std::string level = lobby.text("arenaLevel");
    lobby.run(20);

    // A player's game says where webs can be. Lists nobody could play with are left out.
    const auto offer = [&](const std::string& list) {
        lobby.net[2].session().player_sync_table(2).set("webOffer", std::to_string(lobby.global("roundNumber")) + " " + level + " " + list);
        tick();
        return GameModeManager::web_spots(host).size();
    };
    REQUIRE(offer("nan,0,0;0,0,0;5,5,5") == 0 && offer("1,2,3;4,5") == 0 && offer("900000,0,0;0,0,0;1,1,1") == 0 && offer("1,1") == 0);
    std::vector<WebSpot> spots;
    const Vec3 at = lobby.game[2].state.position;
    for (int i = 0; i < 40; ++i) spots.push_back({Vec3{at.x + 1000.0f * static_cast<float>(i + 1), at.y, at.z}, Vec3{0.0f, 90.0f, 0.0f}, i % 2 == 0});
    REQUIRE(GameModeManager::web_spots_text(spots).size() <= 960);
    GameModeManager::offer_web_spots(lobby.net[2], spots);
    for (int i = 0; i < 200 && (GameModeManager::web_spots(host).empty() || lobby.flag_of("raceHold")); ++i) tick();
    spots = GameModeManager::web_spots(lobby.net[1]);
    REQUIRE(spots.size() == GameModeManager::kMaxWebSpots && spots[0].on_wall && spots[0].turn.y == 90.0f && !spots[1].on_wall);
    const auto up = [&] {
        std::vector<int> out;
        for (int i = 0; i < 32; ++i) if (GameModeManager::webs_up(host) >> i & 1u) out.push_back(i);
        return out;
    };
    REQUIRE(up().size() == 4 && GameModeManager::webs_up(lobby.net[3]) == GameModeManager::webs_up(host));

    // Two players dust the same web. It counts once, it's gone for everyone, and another comes up elsewhere.
    const int web = up()[0];
    for (std::uint8_t i = 1; i <= 2; ++i) put(lobby, i, spots[static_cast<std::size_t>(web)].pos);
    lobby.run(20);
    for (std::uint8_t i = 1; i <= 2; ++i) GameModeManager::claim_web(lobby.net[i], web);
    tick();
    tick();
    REQUIRE(lobby.number(1, "score") + lobby.number(2, "score") == 1 && up().size() == 3);
    lobby.run(12);
    REQUIRE((GameModeManager::webs_up(lobby.net[3]) >> web & 1u) == 0);
    for (int i = 0; i < 20; ++i) tick();
    REQUIRE(up().size() == 4 && (GameModeManager::webs_up(host) >> web & 1u) == 0);
    REQUIRE(lobby.number(1, "score") + lobby.number(2, "score") == 1);

    // Not one that's far away, gone, or made up
    host.session().player_sync_table(1).set("score", std::int64_t{0});
    host.session().player_sync_table(2).set("score", std::int64_t{0});
    put(lobby, 3, Vec3{-90000.0f, 0.0f, 0.0f});
    lobby.run(20);
    for (const int bad : {up()[0], web, 31, -5, 4000}) {
        GameModeManager::claim_web(lobby.net[3], bad);
        for (int i = 0; i < 4; ++i) tick();
    }
    REQUIRE(lobby.number(3, "score") == 0 && up().size() == 4);

    // Three quick ones between two of the host's looks all count, one after the other
    const auto three = up();
    for (int i = 0; i < 3; ++i) {
        put(lobby, 3, spots[static_cast<std::size_t>(three[static_cast<std::size_t>(i)])].pos);
        GameModeManager::claim_web(lobby.net[3], three[static_cast<std::size_t>(i)]);
    }
    lobby.run(20);
    for (int i = 0; i < 3; ++i) {
        put(lobby, 3, spots[static_cast<std::size_t>(three[static_cast<std::size_t>(i)])].pos);
        lobby.run(20);
        gm.tick(host, 0.3f, &lobby.game[0]);
    }
    REQUIRE(lobby.number(3, "score") == 3);

    // On a tie, whoever got there first
    for (int i = 0; i < 20; ++i) tick();
    host.session().player_sync_table(1).set("score", std::int64_t{2});
    const int last = up()[0];
    put(lobby, 1, spots[static_cast<std::size_t>(last)].pos);
    lobby.run(20);
    GameModeManager::claim_web(lobby.net[1], last);
    tick();
    REQUIRE(lobby.number(1, "score") == 3 && lobby.number(3, "score") == 3);
    lobby.run(12);
    const ModeHudPanel panel = build_mode_hud_panel(lobby.net[1], gm);
    REQUIRE(panel.title.rfind("WEB BUSTERS", 0) == 0 && panel.subtitle.find("YOUR WEBS: 3") != std::string::npos);
    for (int i = 0; i < 90 && gm.round_state(host) == RoundState::Active; ++i) gm.tick(host, 1.0f, &lobby.game[0]);
    REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.text("winner") == "Player3" && lobby.number(3, "wins") == 1);
    REQUIRE(GameModeManager::web_spots(host).empty() && GameModeManager::webs_up(host) == 0);

    // A small room can have just one reachable spot. It must return after
    // being collected, so the round remains playable.
    gm.start_web_busters(host, &lobby.game[0], level, 60.0f);
    lobby.run(20);
    const Vec3 sole = lobby.game[2].state.position;
    GameModeManager::offer_web_spots(lobby.net[2], {{sole, Vec3{}, false}});
    for (int i = 0; i < 200 && (GameModeManager::web_spots(host).empty() || lobby.flag_of("raceHold")); ++i) tick();
    REQUIRE(GameModeManager::web_spots(host).size() == 1 && GameModeManager::webs_up(host) == 1u);
    put(lobby, 2, sole);
    lobby.run(20);
    GameModeManager::claim_web(lobby.net[2], 0);
    tick();
    REQUIRE(GameModeManager::webs_up(host) == 0 && lobby.number(2, "score") == 1);
    for (int i = 0; i < 20; ++i) tick();
    REQUIRE(GameModeManager::webs_up(host) == 1u);
    gm.stop_round(host, nullptr);

    // A sparse scan must not lock the round to one spot before another
    // player's game has had time to report its larger set.
    gm.start_web_busters(host, &lobby.game[0], level, 60.0f);
    lobby.run(20);
    std::vector<WebSpot> initial;
    for (int i = 0; i < 4; ++i)
        initial.push_back({Vec3{sole.x + 250.0f * i, sole.y, sole.z}, Vec3{}, false});
    GameModeManager::offer_web_spots(lobby.net[1], initial);
    lobby.run(20);
    for (int i = 0; i < 5; ++i) tick();
    REQUIRE(GameModeManager::web_spots(host).empty());
    std::vector<WebSpot> richer;
    for (int i = 0; i < 6; ++i)
        richer.push_back({Vec3{sole.x + 250.0f * i, sole.y, sole.z}, Vec3{}, false});
    GameModeManager::offer_web_spots(lobby.net[2], richer);
    for (int i = 0; i < 50 && GameModeManager::web_spots(host).empty(); ++i) tick();
    REQUIRE(GameModeManager::web_spots(host).size() == 6);
    gm.stop_round(host, nullptr);

    // Explicit trials can use other registered maps, but only with enough
    // distinct floor spots. The normal rotation still uses authored maps.
    REQUIRE(GameModeManager::is_web_trial_map("CAMA"));
    REQUIRE(!GameModeManager::is_web_trial_map("BBLT") && !GameModeManager::is_web_trial_map("UNKNOWN"));
    REQUIRE(!GameModeManager::valid_web_trial_spots({{sole, Vec3{}, false}}));
    auto invalid = initial;
    invalid[1].pos = invalid[0].pos;
    REQUIRE(!GameModeManager::valid_web_trial_spots(invalid));
    invalid = initial;
    invalid[0].on_wall = true;
    REQUIRE(!GameModeManager::valid_web_trial_spots(invalid));
    REQUIRE(GameModeManager::valid_web_trial_spots(initial));
    gm.start_web_busters(host, &lobby.game[0], "CAMA", 60.0f);
    for (int i = 0; i < 200 && lobby.text("arenaLevel") != lobby.game[2].level; ++i) tick();
    lobby.run(20);
    REQUIRE(lobby.text("arenaLevel") == "CAMA");
    GameModeManager::offer_web_spots(lobby.net[2], {{sole, Vec3{}, false}});
    for (int i = 0; i < 45; ++i) tick();
    REQUIRE(GameModeManager::web_spots(host).empty());
    // Guest coordinates cannot establish trial geometry for the host.
    GameModeManager::offer_web_spots(lobby.net[2], initial);
    for (int i = 0; i < 5; ++i) tick();
    REQUIRE(GameModeManager::web_spots(host).empty());
    GameModeManager::offer_web_spots(host, initial);
    for (int i = 0; i < 60 && GameModeManager::web_spots(host).empty(); ++i) tick();
    REQUIRE(GameModeManager::web_spots(host).size() == 4);

    REQUIRE(gm.handle_chat_command(host, nullptr, "/roundbreak 10"));

    const auto finish_and_restart = [&] {
        const auto round = lobby.global("roundNumber");
        // Advance the countdown and round clocks without polling sockets on each simulated second.
        for (int i = 0; i < 3 && lobby.flag_of("raceHold"); ++i) gm.tick(host, 20.0f, &lobby.game[0]);
        REQUIRE(!lobby.flag_of("raceHold"));
        gm.tick(host, 61.0f, &lobby.game[0]);
        REQUIRE(gm.round_state(host) == RoundState::Ended);
        gm.tick(host, 11.0f, &lobby.game[0]);
        REQUIRE(gm.round_state(host) == RoundState::Active && lobby.global("roundNumber") == round + 1);
    };

    REQUIRE(gm.handle_chat_command(host, nullptr, "/modeset web_maps 0"));
    finish_and_restart();
    REQUIRE(lobby.text("arenaLevel") == "CAMA");
    REQUIRE(GameModeManager::web_spots(host).empty());

    // Revalidate the trial geometry in the rematch, then turn rotation on.
    GameModeManager::offer_web_spots(host, initial);
    for (int i = 0; i < 60 && GameModeManager::web_spots(host).empty(); ++i) tick();
    REQUIRE(GameModeManager::web_spots(host).size() == 4);
    REQUIRE(gm.handle_chat_command(host, nullptr, "/modeset web_maps 1"));
    finish_and_restart();
    REQUIRE(GameModeManager::is_web_map(lobby.text("arenaLevel")));

    // A failed trial still falls back to an established map even with rotation disabled.
    REQUIRE(gm.handle_chat_command(host, nullptr, "/modeset web_maps 0"));
    gm.start_web_busters(host, &lobby.game[0], "CAJA", 60.0f);
    for (int i = 0; i < 180 && lobby.text("arenaLevel") == "CAJA"; ++i) tick();
    REQUIRE(GameModeManager::is_web_map(lobby.text("arenaLevel")));
    gm.stop_round(host, nullptr);
}

void test_scavenger_hunt(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    lobby.spread_out();
    gm.handle_chat_command(host, nullptr, "/mode scavenger");
    gm.handle_chat_command(host, nullptr, "/modeset scav_items 4");
    for (auto& g : lobby.game) g.spots = "1000,0,0;9000,0,0;1200,0,300";
    gm.start_scavenger_hunt(host, &lobby.game[0]);
    gm.tick(host, 0.1f);
    lobby.run(20);
    // Everyone starts at the same place, and at the same time
    REQUIRE(lobby.flag_of("raceHold") && std::hypot(lobby.game[3].state.position.x, lobby.game[3].state.position.z) < 60.0f);
    gm.tick(host, 3.1f);
    REQUIRE(!lobby.flag_of("raceHold") && lobby.global("timer") == 0);
    lobby.run(20);
    // The maps around camp are open, and nothing else is
    REQUIRE(lobby.net[1].locked_map() == "CAMA" && lobby.net[1].round_maps().size() == 8);
    REQUIRE(!lobby.net[1].goto_world("BBA1", lobby.game[1]) && lobby.game[1].level == "CAMA");
    for (std::uint8_t i = 1; i <= 2; ++i) put(lobby, i, Vec3{50000.0f, 0.0f, 0.0f});
    lobby.run(20);

    // Player 1 says where the items are, in two places that are well apart.
    GameModeManager::offer_hunt_spots(lobby.net[1], lobby.game[1], 1.0f);
    lobby.run(20);
    gm.tick(host, 3.0f);
    REQUIRE(GameModeManager::hunt_spots(host, 1).empty());
    // Nobody can put them where nobody can get to
    lobby.net[2].session().player_sync_table(2).set("huntOffer", std::to_string(lobby.global("roundNumber")) + " 1 900000.0,0.0,0.0;0.0,0.0,0.0");
    lobby.run(20);
    gm.tick(host, 0.1f);
    REQUIRE(GameModeManager::hunt_spots(host, 1).empty());
    GameModeManager::offer_hunt_spots(lobby.net[1], lobby.game[1], 5.0f);
    lobby.run(20);
    gm.tick(host, 0.1f);
    const auto spots = GameModeManager::hunt_spots(host, 1);
    REQUIRE(spots.size() == 2 && spots[0].x != spots[1].x && (spots[0].x == 9000.0f || spots[1].x == 9000.0f));
    // Marker visibility is shared with guests and never affects collection.
    host.session().global_sync_table().set("huntMarkers", std::int64_t{2});
    lobby.run(20);
    REQUIRE(mode_objectives(lobby.net[1], gm).empty());
    host.session().global_sync_table().set("huntMarkers", std::int64_t{1});
    host.session().global_sync_table().set("huntShown1", false);
    lobby.run(20);
    REQUIRE(mode_objectives(lobby.net[1], gm).empty());
    // Time on the map reveals markers; movement toward an item changes the hint.
    put(lobby, 1, Vec3{spots[0].x + 900.0f, spots[0].y, spots[0].z});
    lobby.run(20);
    gm.tick(host, 1.1f);
    put(lobby, 1, Vec3{spots[0].x + 500.0f, spots[0].y, spots[0].z});
    lobby.run(20);
    gm.tick(host, 1.1f);
    REQUIRE(read_sync_str(host.session().player_sync_table(1), "huntHint").find("WARMER") != std::string::npos);
    gm.tick(host, 61.0f);
    lobby.run(20);
    REQUIRE(mode_objectives(lobby.net[1], gm).size() == 2);
    host.session().global_sync_table().set("huntMarkers", std::int64_t{0});

    // Both players can have the same item, once each
    put(lobby, 1, spots[0]);
    put(lobby, 2, spots[0]);
    lobby.run(20);
    for (int i = 0; i < 3; ++i) gm.tick(host, 0.1f);
    REQUIRE(lobby.number(1, "score") == 1 && lobby.number(2, "score") == 1 && lobby.number(3, "score") == 0);
    lobby.run(12);
    REQUIRE(mode_objectives(lobby.net[1], gm).size() == 1);
    lobby.net[2].session().player_sync_table(2).set("huntMask", std::int64_t{0xFFFF});   // a guest can't claim the rest
    put(lobby, 1, spots[1]);
    lobby.run(20);
    gm.tick(host, 0.1f);
    REQUIRE(lobby.number(1, "score") == 2 && lobby.number(2, "huntMask") == 4);

    // On to the next map, where the first to four wins. Only one does, even on the same tick.
    REQUIRE(lobby.net[1].goto_world("campnight", lobby.game[1]) && lobby.game[1].level == "CAMA_NIGHT");   // at night too
    REQUIRE(lobby.net[1].goto_world("CAKC", lobby.game[1]) && lobby.game[1].level == "CAKC");
    lobby.run(20);
    put(lobby, 1, Vec3{50000.0f, 0.0f, 0.0f});
    lobby.run(20);
    GameModeManager::offer_hunt_spots(lobby.net[1], lobby.game[1], 5.0f);
    lobby.run(20);
    gm.tick(host, 0.1f);
    const auto cabins = GameModeManager::hunt_spots(host, 0);
    REQUIRE(cabins.size() == 2);
    put(lobby, 1, cabins[0]);
    lobby.run(20);
    gm.tick(host, 0.1f);
    REQUIRE(lobby.number(1, "score") == 3 && gm.round_state(host) == RoundState::Active);
    lobby.run(12);
    const ModeHudPanel panel = build_mode_hud_panel(lobby.net[1], gm);
    REQUIRE(panel.progress_label == "ITEMS 3/4");
    for (std::uint8_t i = 0; i < 4; ++i) host.session().player_sync_table(i).set("wins", std::int64_t{0});
    host.session().player_sync_table(2).set("score", std::int64_t{3});
    put(lobby, 2, cabins[1]);
    put(lobby, 1, cabins[1]);
    lobby.run(20);
    gm.tick(host, 0.1f);
    REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.text("winner") == "Player1");
    REQUIRE(lobby.number(1, "wins") + lobby.number(2, "wins") == 1 && lobby.global("huntTime") >= 3);

    // The next round starts with an empty list
    gm.start_scavenger_hunt(host, &lobby.game[0]);
    gm.tick(host, 0.1f);
    REQUIRE(lobby.number(1, "huntMask") == 0 && lobby.number(1, "score") == 0 && GameModeManager::hunt_spots(host, 1).empty());

    // On a map with 10 places, none of the last hunt's come up again in the next
    const auto next_hunt = [&] {
        lobby.game[1].level = "CAMA";
        for (int i = 0; i < 20 && (i == 0 || lobby.flag_of("raceHold")); ++i) {   // everyone arrives, then the countdown
            lobby.run(20);
            gm.tick(host, 3.1f);
        }
        GameModeManager::offer_hunt_spots(lobby.net[1], lobby.game[1], 5.0f);
        lobby.run(20);
        gm.tick(host, 0.1f);
        const auto now = GameModeManager::hunt_spots(host, 1);
        REQUIRE(now.size() == 2);
        gm.start_scavenger_hunt(host, &lobby.game[0]);
        gm.tick(host, 0.1f);
        lobby.run(20);
        return now;
    };
    const auto same = [](const Vec3& a, const Vec3& b) { return a.x == b.x && a.z == b.z; };
    const std::string ten = "1000,0,0;9000,0,0;1200,0,3000;1000,0,8000;9000,0,9000;5000,0,16000;0,0,12000;12000,0,4000;4000,0,1000;8000,0,14000";
    for (auto& g : lobby.game) g.spots = ten;
    lobby.game[1].spots = ten + ";15000,0,0;19000,0,0";
    REQUIRE(read_map_spots(&lobby.game[1]).size() == 10);
    REQUIRE(read_map_spots(&lobby.game[1], 24).size() == 12);
    lobby.game[1].spots = ten;
    std::vector<Vec3> before = spots;
    std::set<std::string> seen;
    for (int hunt = 0; hunt < 8; ++hunt) {
        const auto now = next_hunt();
        for (const Vec3& p : now) REQUIRE(!same(p, before[0]) && !same(p, before[1]));
        REQUIRE(std::hypot(now[0].x - now[1].x, now[0].z - now[1].z) > 9000.0f);
        seen.insert(std::to_string(now[0].x) + " " + std::to_string(now[0].z) + " " + std::to_string(now[1].x) + " " + std::to_string(now[1].z));
        before = now;
    }
    REQUIRE(seen.size() >= 3);
    // With only two there's still a pair
    for (auto& g : lobby.game) g.spots = "1000,0,0;9000,0,0";
    for (int hunt = 0; hunt < 2; ++hunt) REQUIRE(next_hunt()[0].x == 1000.0f);
    // The places the host marked come before the ones the game reports
    const auto marks = std::filesystem::temp_directory_path() / "psycoop_hunt_marks_test.txt";
    std::ofstream(marks) << "CAMA 100 0 100\nCAMA 7000 0 7000\n";
    gm.set_arena_spots_file(marks.string());
    REQUIRE(same(next_hunt()[0], Vec3{100.0f, 0.0f, 100.0f}));
    std::filesystem::remove(marks);
    gm.set_setting(host, GameModeManager::ScavSamePlaces, 1.0f);
    gm.set_setting(host, GameModeManager::ScavMarkers, 1.0f);
    gm.start_scavenger_hunt(host, &lobby.game[0]);
    const auto fixed = next_hunt();
    const auto repeated = next_hunt();
    REQUIRE(same(fixed[0], repeated[0]) && same(fixed[1], repeated[1]));
    REQUIRE(lobby.global("huntMarkers") == 1);
    gm.set_mode(host, GameMode::FreeRoam, &lobby.game[0]);
    lobby.run(20);
    REQUIRE(lobby.net[1].locked_map().empty() && lobby.net[1].round_maps().empty());
    for (auto& g : lobby.game) g.spots.clear();
}

void test_sight_and_floating_race(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    gm.set_random_roles(false);
    lobby.spread_out();
    gm.handle_chat_command(host, nullptr, "/mode hideseek");
    gm.handle_chat_command(host, nullptr, "/modeset hide_sight 10");
    gm.start_hide_and_seek(host, &lobby.game[0], "CAMA", 5.0f, 120.0f);
    gm.tick(host, 0.1f);
    for (int i = 0; i < 52; ++i) gm.tick(host, 0.1f);
    REQUIRE(gm.round_state(host) == RoundState::Active && lobby.global("sightId") == 0);
    for (int i = 0; i < 101; ++i) gm.tick(host, 0.1f);
    const std::int64_t target = lobby.global("sightTarget");
    REQUIRE(lobby.global("sightId") == 1 && target >= 0 && !lobby.flag(static_cast<std::uint8_t>(target), "isSeeker"));
    std::uint8_t seeker = 0;
    while (!lobby.flag(seeker, "isSeeker")) ++seeker;
    // The Seeker looks, and nobody can be caught that way
    lobby.run(8);
    const Vec3 before = lobby.game[seeker].state.position;
    REQUIRE(lobby.net[seeker].glimpse(lobby.game[seeker], static_cast<std::uint8_t>(target)) && lobby.net[seeker].is_glimpsing());
    lobby.game[seeker].state.position = lobby.game[static_cast<std::size_t>(target)].state.position;
    lobby.run(12);
    gm.tick(host, 0.1f);
    REQUIRE(!lobby.flag(static_cast<std::uint8_t>(target), "isSeeker") && !lobby.flag(static_cast<std::uint8_t>(target), "isCaught"));
    lobby.run(80);   // over 3 seconds
    REQUIRE(!lobby.net[seeker].is_spectating() && std::fabs(lobby.game[seeker].state.position.x - before.x) < 1.0f);

    // Checkpoints in the air can't be reached from the ground
    lobby.spread_out();
    gm.handle_chat_command(host, nullptr, "/mode race");
    gm.handle_chat_command(host, nullptr, "/modeset race_air 300");
    gm.start_mental_race(host, &lobby.game[0], "", 60.0f);
    lobby.run(20);
    for (int i = 0; i < 40; ++i) { gm.tick(host, 0.1f); lobby.run(1); }
    const Vec3 cp{lobby.coordinate("raceCp0X"), lobby.coordinate("raceCp0Y"), lobby.coordinate("raceCp0Z")};
    put(lobby, 1, Vec3{cp.x, cp.y - 300.0f, cp.z});
    lobby.run(20);
    gm.tick(host, 0.1f);
    REQUIRE(gm.round_state(host) == RoundState::Active && lobby.number(1, "checkpoint") == 0);
    put(lobby, 1, Vec3{cp.x, cp.y - 50.0f, cp.z});
    lobby.run(20);
    gm.tick(host, 0.1f);
    REQUIRE(lobby.number(1, "checkpoint") == 1);
    gm.set_mode(host, GameMode::FreeRoam, &lobby.game[0]);
}

void test_teams(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    lobby.spread_out();
    const auto team = [&](std::uint8_t i) { return GameModeManager::team_of(host, i); };
    gm.handle_chat_command(host, nullptr, "/mode crown");
    gm.start_psychic_crown(host, nullptr, "", 60.0f, 100);
    gm.tick(host, 0.1f);
    REQUIRE(!GameModeManager::teams_on(host));

    // 1 and 2 ask to be red. The sides are even, and what a guest says about its own team doesn't count.
    gm.handle_chat_command(host, nullptr, "/modeset crown_teams 1");
    gm.handle_chat_command(lobby.net[1], nullptr, "/team red");
    gm.handle_chat_command(lobby.net[2], nullptr, "/team red");
    lobby.run();
    gm.start_psychic_crown(host, nullptr, "", 60.0f, 100);
    gm.tick(host, 0.1f);
    REQUIRE(GameModeManager::teams_on(host) && team(1) == 1 && team(2) == 1 && team(0) == 2 && team(3) == 2);
    lobby.net[1].session().player_sync_table(1).set("team", std::int64_t{2});
    lobby.run();
    REQUIRE(team(1) == 1);
    lobby.net[1].session().player_sync_table(1).set("team", std::int64_t{1});

    // A teammate can't take the crown, and the other team can. Their points add up.
    const Vec3 at{lobby.coordinate("crownX"), lobby.coordinate("crownY"), lobby.coordinate("crownZ")};
    const auto stand = [&](std::uint8_t i, bool here) {
        lobby.game[i].state.position = here ? at : Vec3{at.x + 5000.0f + 1000.0f * i, at.y, at.z};
    };
    for (std::uint8_t i = 0; i < 4; ++i) stand(i, i == 1);
    lobby.run(20);
    gm.tick(host, 0.1f);
    REQUIRE(lobby.global("crownHolderIdx") == 1);
    stand(2, true);
    lobby.run(20);
    for (int i = 0; i < 40; ++i) gm.tick(host, 0.1f);
    REQUIRE(lobby.global("crownHolderIdx") == 1);
    const std::int64_t red = lobby.global("redScore");
    REQUIRE(red >= 15 && lobby.global("blueScore") == 0);
    stand(3, true);
    lobby.run(20);
    gm.tick(host, 0.1f);
    REQUIRE(lobby.global("crownHolderIdx") == 3);
    const ModeHudPanel panel = build_mode_hud_panel(host, gm);
    REQUIRE(panel.title.find("BLUE TEAM") != std::string::npos && panel.subtitle.find("RED ") != std::string::npos);

    // 0 and 3 reach the goal together, not alone, and both get the win.
    host.session().player_sync_table(0).set("wins", std::int64_t{0});
    host.session().player_sync_table(3).set("wins", std::int64_t{0});
    host.session().player_sync_table(1).set("wins", std::int64_t{0});
    host.session().player_sync_table(0).set("score", std::int64_t{60});
    host.session().player_sync_table(3).set("score", std::int64_t{60});
    gm.tick(host, 0.1f);
    REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.text("winner") == "BLUE TEAM");
    REQUIRE(lobby.number(0, "wins") == 1 && lobby.number(3, "wins") == 1 && lobby.number(1, "wins") == 0);

    // Points from the very last tick decide the round too
    host.session().player_sync_table(0).set("wins", std::int64_t{0});
    gm.start_psychic_crown(host, nullptr, "", 20.0f, 500);
    for (std::uint8_t i = 0; i < 4; ++i) stand(i, false);
    lobby.run(20);
    for (int i = 0; i < 195; ++i) gm.tick(host, 0.1f);
    REQUIRE(gm.round_state(host) == RoundState::Active);
    const std::uint8_t holder = 0;
    lobby.game[holder].state.position = Vec3{lobby.coordinate("crownX"), lobby.coordinate("crownY"), lobby.coordinate("crownZ")};
    lobby.run(20);
    gm.tick(host, 0.01f);
    REQUIRE(lobby.global("crownHolderIdx") == holder);
    gm.tick(host, 1.1f);
    REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.number(holder, "score") == 5);
    REQUIRE(lobby.text("winner") == (team(holder) == 1 ? "RED TEAM" : "BLUE TEAM"));

    // King of the Mind: teammates in the beacon score as one, and the other team contests it.
    gm.handle_chat_command(host, nullptr, "/modeset koth_teams 1");
    gm.handle_chat_command(host, nullptr, "/modeset koth_move 90");
    gm.start_king_of_the_mind(host, nullptr, "", 60.0f, 500);
    gm.tick(host, 0.1f);
    const Vec3 hill{lobby.coordinate("kothX"), lobby.coordinate("kothY"), lobby.coordinate("kothZ")};
    for (std::uint8_t i = 0; i < 4; ++i) {
        lobby.game[i].state.position = team(i) == 1 ? hill : Vec3{hill.x + 5000.0f + 1000.0f * i, hill.y, hill.z};
    }
    lobby.run(20);
    for (int i = 0; i < 41; ++i) gm.tick(host, 0.1f);
    REQUIRE(lobby.global("kothRing") == 3 && lobby.coordinate("kothRadius") == 280.0f);
    REQUIRE(lobby.text("kothHolder") == "RED TEAM" && lobby.global("redScore") >= 30 && lobby.global("redScore") <= 40);
    for (std::uint8_t i = 0; i < 4; ++i) lobby.game[i].state.position = hill;
    lobby.run(20);
    gm.tick(host, 0.1f);
    REQUIRE(lobby.text("kothHolder") == "CONTESTED" && lobby.global("kothRing") == 2);
    const std::int64_t red_had = lobby.global("redScore");
    for (int i = 0; i < 30; ++i) gm.tick(host, 0.1f);
    REQUIRE(lobby.global("redScore") <= red_had + 10 && lobby.global("blueScore") == 0);   // nobody scores while it's shared

    // Everyone can be hit, and hits only push
    REQUIRE(host.friendly_fire());
    GameModeFxState fx;
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    REQUIRE(lobby.game[0].push_only == "__psycoop_push_only = 1");
    gm.stop_round(host, &lobby.game[0]);
    tick_gamemode_effects(host, gm, lobby.game[0], fx);
    REQUIRE(!host.friendly_fire() && lobby.game[0].push_only == "__psycoop_push_only = 0");

    gm.set_mode(host, GameMode::FreezeTag);
    gm.tick(host, 0.1f);
    REQUIRE(!GameModeManager::teams_on(host) && team(1) == 0);
    gm.handle_chat_command(lobby.net[1], nullptr, "/team auto");
    gm.handle_chat_command(lobby.net[2], nullptr, "/team auto");
    gm.set_mode(host, GameMode::Coop);
    lobby.spread_out();
}

void test_laps_and_late_joiners(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    lobby.spread_out();
    gm.handle_chat_command(host, nullptr, "/modeset race_laps 2");
    gm.start_mental_race(host, &lobby.game[0], "", 60.0f);
    REQUIRE(lobby.global("raceCount") == 10 && lobby.global("timer") == 120);
    lobby.run();
    for (int i = 0; i < 12; ++i) gm.tick(host, 1.0f, &lobby.game[0]);   // the map settles, then 3, 2, 1, GO
    lobby.run();   // everyone hears where the start line is
    for (int cp = 0; cp < 10; ++cp) {
        REQUIRE(gm.round_state(host) == RoundState::Active && lobby.number(1, "checkpoint") == cp);
        const std::string at = "raceCp" + std::to_string(cp % 5);
        lobby.game[1].state.position = Vec3{lobby.coordinate(at + "X"), lobby.coordinate(at + "Y"), lobby.coordinate(at + "Z")};
        // Positions are sent once, so give a lost one time to be sent again.
        for (int i = 0; i < 20 && lobby.number(1, "checkpoint") == cp && gm.round_state(host) == RoundState::Active; ++i) {
            lobby.run();
            gm.tick(host, 0.1f, &lobby.game[0]);
        }
    }
    gm.tick(host, 20.1f, &lobby.game[0]);   // the others had their chance to finish
    REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.text("winner") == "Player1");
    gm.stop_round(host, nullptr);

    gm.set_mode(host, GameMode::Coop);
    lobby.spread_out();
}

// Rounds wait for the host, or for as many players as the host picked. The break between them is the host's choice.
void test_starts_and_breaks(Lobby& lobby) {
    auto& host = lobby.net[0];
    lobby.spread_out();
    const auto wait = [&](GameModeManager& gm, int seconds) { for (int t = 0; t < seconds; ++t) gm.tick(host, 1.0f, &lobby.game[0]); };
    const auto say = [&](GameModeManager& gm, const char* command) { REQUIRE(gm.handle_chat_command(host, &lobby.game[0], command)); };
    const auto state = [&](GameModeManager& gm) { return gm.round_state(host); };
    {
        GameModeManager gm;
        gm.set_mode(host, GameMode::FreezeTag);
        wait(gm, 60);
        REQUIRE(state(gm) == RoundState::Waiting);   // four players are here, and it's still up to the host
        say(gm, "/autostart 5");
        wait(gm, 60);
        REQUIRE(state(gm) == RoundState::Waiting);
        say(gm, "/autostart 4");
        wait(gm, 9);
        REQUIRE(state(gm) == RoundState::Waiting);   // ten seconds for the last one to look around
        lobby.game[3].level = "STMU";
        lobby.run();
        wait(gm, 5);
        REQUIRE(state(gm) == RoundState::Waiting);   // someone in the menu isn't here yet
        lobby.spread_out();
        wait(gm, 12);
        REQUIRE(state(gm) == RoundState::Active);
        gm.stop_round(host, &lobby.game[0]);
        wait(gm, 60);
        REQUIRE(state(gm) == RoundState::Waiting);   // the host stopped it, so it stays stopped
        say(gm, "/autostart off");
        REQUIRE(gm.rules().auto_start_players == 0);
        say(gm, "/roundbreak 5");
        say(gm, "/autostart 17");
        REQUIRE(gm.rules().round_break_sec == 30 && gm.rules().auto_start_players == 0);

        // Between rounds
        gm.start_freeze_tag(host, &lobby.game[0], "", 30.0f);
        gm.tick(host, 31.0f, &lobby.game[0]);
        REQUIRE(state(gm) == RoundState::Ended && lobby.global("timer") == 30 && lobby.global("ghostsBack") == 23);
        wait(gm, 29);
        REQUIRE(state(gm) == RoundState::Ended);
        wait(gm, 1);
        REQUIRE(state(gm) == RoundState::Active);
        say(gm, "/roundbreak off");
        gm.tick(host, 31.0f, &lobby.game[0]);
        REQUIRE(state(gm) == RoundState::Ended && lobby.global("timer") == 10 && lobby.flag_of("hostStarts"));
        REQUIRE(build_mode_hud_panel(host, gm).subtitle.find("THE HOST STARTS THE NEXT") != std::string::npos);
        wait(gm, 60);
        REQUIRE(state(gm) == RoundState::Waiting);
        gm.start_freeze_tag(host, &lobby.game[0], "", 30.0f);
        gm.tick(host, 31.0f, &lobby.game[0]);
        for (std::uint8_t i = 0; i < 4; ++i) host.session().player_sync_table(i).set("ready", true);
        gm.tick(host, 0.1f, &lobby.game[0]);
        REQUIRE(state(gm) == RoundState::Active);    // everyone's ready
        gm.stop_round(host, nullptr);
    }
    lobby.spread_out();
}

// The Party Playlist gets going from Hangout, leaves a story alone, and doesn't get stuck on a boss
void test_playlist_flow() {
    Lobby lobby;
    auto& host = lobby.net[0];
    lobby.run(12);
    const auto wait = [&](GameModeManager& gm, int sec) { for (int i = 0; i < sec; ++i) gm.tick(host, 1.0f, nullptr); };
    {
        GameModeManager gm;
        gm.set_mode(host, GameMode::Coop);
        gm.handle_chat_command(host, nullptr, "/playlist on");
        wait(gm, 30);
        REQUIRE(gm.current_mode(host) == GameMode::Coop);
        gm.handle_chat_command(host, nullptr, "/mode hangout");
        wait(gm, 30);
        REQUIRE(gm.current_mode(host) == GameMode::FreeRoam);   // the host went back there to take a break
        gm.handle_chat_command(host, nullptr, "/playlist off");
        gm.handle_chat_command(host, nullptr, "/playlist on");
        wait(gm, 5);
        REQUIRE(gm.current_mode(host) == GameMode::FreeRoam);
        gm.handle_chat_command(host, nullptr, "/playlist off");
        wait(gm, 30);
        REQUIRE(gm.current_mode(host) == GameMode::FreeRoam);
        gm.handle_chat_command(host, nullptr, "/playlist on");
        wait(gm, 12);
        REQUIRE(gm.current_mode(host) != GameMode::FreeRoam && gm.round_in_progress(host));
        gm.stop_round(host, nullptr);
    }
    {
        GameModeManager gm;
        gm.set_mode(host, GameMode::BossRush);
        gm.handle_chat_command(host, nullptr, "/playlist on");
        wait(gm, 12);
        REQUIRE(gm.round_in_progress(host) && lobby.text("gamemode") == "boss_rush");
        REQUIRE(lobby.global("bossStage") == 1 && lobby.global("bossStageTotal") == 1);
        wait(gm, 580);
        REQUIRE(gm.round_in_progress(host));
        wait(gm, 20);
        REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.text("winner") == "NO ONE");
        wait(gm, 60);
        REQUIRE(gm.current_mode(host) != GameMode::BossRush && gm.round_in_progress(host));
        gm.stop_round(host, nullptr);
    }
}

// Modes with a shared start count down once, when everyone has loaded, however the round was started
void test_one_countdown() {
    Lobby lobby;
    auto& host = lobby.net[0];
    for (const char* mode : {"scavenger", "hunt", "race", "lava"}) {
        for (const int way : {0, 1, 2}) {
            GameModeManager gm;
            gm.handle_chat_command(host, nullptr, std::string("/mode ") + mode);
            host.session().global_sync_table().set("countdownSec", std::int64_t{-1});
            lobby.game[3].level = "MMI1";   // still loading
            lobby.run(12);
            if (way == 1) gm.handle_chat_command(host, nullptr, "/readycheck 15");
            if (way == 2) {
                gm.handle_chat_command(host, nullptr, "/autostart 4");
                for (int i = 0; i < 11 && gm.round_state(host) != RoundState::Active; ++i) gm.tick(host, 1.0f, nullptr);
            } else {
                for (std::uint8_t i = 0; i < 4; ++i) host.session().player_sync_table(i).set("ready", true);
                gm.tick(host, 0.1f, nullptr);
            }
            REQUIRE(gm.round_state(host) == RoundState::Active);
            REQUIRE(host.countdown_seconds_left() < 0);
            gm.stop_round(host, nullptr);
            lobby.game[3].level = "CAMA";
            lobby.run(12);
        }
    }
}

// Floor Is Lava starts everyone together at the lowest place that turns out to have a floor
void test_lava_start(Lobby& lobby) {
    auto& host = lobby.net[0];
    lobby.spread_out();
    for (std::size_t i = 0; i < 4; ++i) {
        auto& g = lobby.game[i];
        g.state.position.y = 1000.0f + 100.0f * static_cast<float>(i);
        // A pit at x 2000, and lower ground at x 3000
        g.ground = [](const Vec3& p) { return std::fabs(p.x - 2000.0f) < 200.0f ? -9000.0f : std::fabs(p.x - 3000.0f) < 200.0f ? 200.0f : 1000.0f; };
    }
    lobby.run(20);
    lobby.game[0].highest = "2500;2000,300,0;3000,360,0;4000,900,0";
    GameModeManager gm;
    lobby.start_lava(gm, 60.0f);
    REQUIRE(std::fabs(lobby.coordinate("lavaY") - 255.0f) < 1.0f);
    for (auto& g : lobby.game) {
        REQUIRE(std::hypot(g.state.position.x - 3000.0f, g.state.position.z) < 120.0f && g.state.position.y == 200.0f);
    }
    REQUIRE(lobby.global("timer") == 60);   // the clock starts at GO
    // The next round starts there again, from wherever everyone is
    for (std::size_t i = 0; i < 4; ++i) lobby.game[i].state.position = Vec3{0.0f, 2200.0f, 0.0f};
    lobby.run(20);
    gm.tick(host, 61.0f, &lobby.game[0]);
    REQUIRE(gm.round_state(host) == RoundState::Ended);
    gm.tick(host, 31.0f, &lobby.game[0]);
    lobby.lava_go(gm);
    REQUIRE(std::fabs(lobby.coordinate("lavaY") - 255.0f) < 1.0f && std::fabs(lobby.game[2].state.position.x - 3000.0f) < 120.0f);
    gm.stop_round(host, nullptr);

    // With no floor anywhere, everyone starts beside the host
    GameModeManager lost;
    for (auto& g : lobby.game) g.ground = [](const Vec3& p) { return std::fabs(p.x) < 200.0f ? 700.0f : -9000.0f; };
    lobby.spread_out();
    lobby.game[0].highest = "2500;2000,300,0;3000,360,0";
    lobby.start_lava(lost, 60.0f);
    REQUIRE(std::fabs(lobby.game[3].state.position.x) < 120.0f && lobby.game[3].state.position.y == 700.0f);
    lost.stop_round(host, nullptr);
    for (auto& g : lobby.game) { g.ground = nullptr; g.highest.clear(); }
    lobby.spread_out();
}

// Someone who ran out of health can't tag, hold a beacon or keep the crown until they're back
void test_knocked_down(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    gm.set_random_roles(false);
    lobby.spread_out();
    gm.start_freeze_tag(host, nullptr, "", 60.0f);
    gm.tick(host, 8.1f);   // the Runners' head start
    lobby.place(1, 50.0f);
    lobby.game[0].state.health = 0;
    lobby.run(20);
    for (int t = 0; t < 30; ++t) gm.tick(host, 0.1f);
    REQUIRE(lobby.flag(0, "isSeeker") && !lobby.flag(1, "isCaught"));
    std::array<GameModeFxState, 4> fx;
    const auto told = [&](std::size_t i, const std::string& what) {
        lobby.game[i].ghosts.clear();
        tick_gamemode_effects(lobby.net[i], gm, lobby.game[i], fx[i]);
        for (const auto& g : lobby.game[i].ghosts) if (g.find(what) != std::string::npos) return true;
        return false;
    };
    REQUIRE(!told(1, "set_puppet_ghost(0") && lobby.game[1].elim_rule == "__psycoop_elim_rule = 3");
    for (auto& t : fx[1].out_since) if (t != std::chrono::steady_clock::time_point{}) t -= std::chrono::milliseconds(2100);
    REQUIRE(told(1, "set_puppet_ghost(0, 1)"));   // the others see a figment too
    lobby.game[0].state.health = 10;
    lobby.run(20);
    REQUIRE(told(1, "set_puppet_ghost(0, 0)"));
    gm.tick(host, 0.1f);
    gm.tick(host, 0.1f);
    REQUIRE(lobby.flag(1, "isCaught"));
    gm.stop_round(host, nullptr);
    lobby.spread_out();
}

// Players who are out die, become ghosts, and come back 7 seconds after the round.
void test_ghosts_and_winner(Lobby& lobby) {
    auto& host = lobby.net[0];
    GameModeManager gm;
    std::array<GameModeFxState, 4> fx;
    lobby.spread_out();
    for (std::size_t i = 0; i < 4; ++i) lobby.game[i].state.position.y = i == 0 ? 2000.0f : 0.0f;
    lobby.run();
    const auto effects = [&] {
        lobby.run();
        for (std::size_t i = 0; i < 4; ++i) {
            lobby.game[i].ghosts.clear();
            tick_gamemode_effects(lobby.net[i], gm, lobby.game[i], fx[i]);
        }
    };
    const auto sent = [&](std::size_t i, const std::string& call) {
        for (const auto& g : lobby.game[i].ghosts) {
            if (g.find(call) != std::string::npos) return true;
        }
        return false;
    };
    const auto later = [&](std::chrono::milliseconds by) {
        for (auto& f : fx) {
            for (auto& t : f.out_since) if (t != std::chrono::steady_clock::time_point{}) t -= by;
            f.cheer_since -= by;
        }
    };

    gm.start_floor_is_lava(host, nullptr, "", 300.0f);
    gm.tick(host, 0.04f);
    effects();
    for (std::size_t i = 0; i < 4; ++i) REQUIRE(lobby.game[i].ghosts.empty());

    // Player 1 is out: they die first, and the others see the ghost once that has played
    host.session().player_sync_table(1).set("isCaught", true);
    effects();
    REQUIRE(sent(1, "set_ghost(1, 0)") && fx[1].controls_paused == false);
    REQUIRE(!sent(0, "set_puppet_ghost(1") && !sent(2, "set_ghost(1"));
    effects();
    REQUIRE(lobby.game[1].ghosts.empty() && fx[1].controls_paused);
    later(std::chrono::milliseconds(2100));
    effects();
    REQUIRE(sent(0, "set_puppet_ghost(1, 1)") && sent(2, "set_puppet_ghost(1, 1)") && !fx[1].controls_paused);
    // A level change wipes the game's scripts. They're a ghost again, without dying again.
    fx[1].last_synced_level = "MMI1";
    effects();
    REQUIRE(sent(1, "set_ghost(1, 1)"));

    // The others go too. Player 0 wins, celebrates, and the rest count down.
    host.session().player_sync_table(2).set("isCaught", true);
    host.session().player_sync_table(3).set("isCaught", true);
    gm.tick(host, 0.04f);
    REQUIRE(gm.round_state(host) == RoundState::Ended && lobby.text("winnerSlots") == ",0,");
    effects();
    REQUIRE(!sent(1, "set_ghost(0)") && sent(2, "set_ghost(1, 0)") && !sent(0, "set_ghost("));
    REQUIRE(lobby.game[0].elim_rule == "__psycoop_elim_rule = 2");
    REQUIRE(build_mode_hud_panel(lobby.net[1], gm).role_banner == "BACK IN 7");
    REQUIRE(build_mode_hud_panel(host, gm).role_banner.find("YOU WON") == 0);
    lobby.game[0].emotes = lobby.game[1].emotes = 0;
    later(std::chrono::milliseconds(800));
    effects();
    REQUIRE(lobby.game[0].emotes == 1);
    later(std::chrono::milliseconds(3000));
    effects();
    REQUIRE(lobby.game[0].emotes == 2);
    effects();
    REQUIRE(lobby.game[0].emotes == 2 && lobby.game[1].emotes == 0);
    while (lobby.global("timer") > 24) gm.tick(host, 0.5f);
    effects();
    REQUIRE(!sent(1, "set_ghost(0)"));
    while (lobby.global("timer") > 23) gm.tick(host, 0.5f);
    effects();
    REQUIRE(gm.round_state(host) == RoundState::Ended);
    REQUIRE(sent(1, "set_ghost(0)") && sent(2, "set_ghost(0)") && sent(0, "set_puppet_ghost(1, 0)"));

    // The next round clears it all
    for (auto& g : lobby.game) g.state.position.y = 2000.0f;
    lobby.run();
    while (gm.round_state(host) == RoundState::Ended) gm.tick(host, 0.5f);
    effects();
    REQUIRE(lobby.text("winnerSlots").empty() && lobby.game[0].elim_rule == "__psycoop_elim_rule = 3");
    REQUIRE(!sent(1, "set_ghost(1"));

    // Stopping the round, or being frozen in Freeze Tag, isn't being out
    host.session().player_sync_table(1).set("isCaught", true);
    effects();
    REQUIRE(sent(1, "set_ghost(1, 0)"));
    gm.stop_round(host, nullptr);
    effects();
    REQUIRE(sent(1, "set_ghost(0)"));
    gm.start_freeze_tag(host, nullptr, "", 60.0f);
    host.session().player_sync_table(1).set("isCaught", true);
    effects();
    REQUIRE(!sent(1, "set_ghost(1"));
    gm.stop_round(host, nullptr);

    // Only in Battle Royale does losing all health put you out
    gm.start_battle_royale(host, nullptr, "", 300.0f);
    for (int t = 0; t < 70 && gm.round_state(host) != RoundState::Active; ++t) gm.tick(host, 0.5f);
    effects();
    REQUIRE(gm.round_state(host) == RoundState::Active && lobby.game[1].elim_rule == "__psycoop_elim_rule = 1");
    gm.stop_round(host, nullptr);

    // A Seeker doesn't see ghosts, because one over a hiding place would give it away
    gm.set_random_roles(false);
    gm.start_hide_and_seek(host, nullptr);
    for (int t = 0; t < 200 && gm.round_state(host) != RoundState::Active; ++t) gm.tick(host, 0.5f);
    REQUIRE(lobby.flag(0, "isSeeker") && !lobby.flag(2, "isSeeker"));
    host.session().player_sync_table(1).set("isCaught", true);
    effects();
    later(std::chrono::milliseconds(2100));
    effects();
    REQUIRE(sent(0, "set_puppet_ghost(1, 2)") && sent(2, "set_puppet_ghost(1, 1)"));
    gm.stop_round(host, nullptr);
    for (auto& g : lobby.game) g.state.position.y = 0.0f;
    lobby.spread_out();
    effects();
}

// Auto-advance must follow a real playing-to-ended transition on the host only.
void test_radio_auto_tick(Lobby& lobby) {
    auto& host = lobby.net[0];
    auto& guest = lobby.net[1];
    auto& game = lobby.game[0];
    auto& table = host.session().global_sync_table();
    GameModeManager gm;
    GameModeFxState host_fx, guest_fx;
    table.set("hostRadio", next_radio_state(0, 1));
    table.set("hostRadioAuto", true);
    lobby.run(20);
    const auto original = radio_state(table);
    const auto tick = [&] { tick_gamemode_effects(host, gm, game, host_fx); };
    game.radio_status = "ended";
    host_fx.resync_tick_counter = 12; // polling is independent of the resync counter
    tick();
    REQUIRE(radio_state(table) == original && game.radio_queries == 1);
    game.radio_status = "playing";
    tick(); // dedicated timer prevents excessive queries
    REQUIRE(game.radio_queries == 1);
    host_fx.radio_next_poll = {};
    tick();
    REQUIRE(host_fx.radio_seen_playing && game.radio_queries == 2);
    game.radio_status = "unavailable";
    host_fx.radio_next_poll = {};
    tick();
    REQUIRE(host_fx.radio_seen_playing && radio_state(table) == original);
    game.radio_status = "ended";
    host_fx.radio_next_poll = {};
    tick();
    REQUIRE(radio_track(radio_state(table)) == 2 && !host_fx.radio_seen_playing);
    table.set("hostRadio", original);
    game.radio_status = "playing";
    host_fx.radio_next_poll = {};
    tick();
    game.cutscene = true;
    tick();
    REQUIRE(!host_fx.radio_seen_playing);
    game.cutscene = false;
    game.level = "ST00";
    lobby.run(20);
    tick();
    REQUIRE(!host_fx.radio_seen_playing);
    game.level = "CAMA";
    lobby.run(20);
    game.radio_status = "ended";
    tick();
    REQUIRE(radio_state(table) == original);
    game.radio_status = "playing";
    host_fx.radio_next_poll = {};
    tick();
    game.radio_status = "ended";
    host_fx.radio_next_poll = {};
    tick();
    REQUIRE(radio_track(radio_state(table)) == 2);
    REQUIRE(gm.handle_chat_command(host, &game, "/radio repeat on"));
    REQUIRE(gm.handle_chat_command(host, &game, "/radio shuffle on"));
    REQUIRE(radio_repeat_enabled(table) && radio_shuffle_enabled(table));
    const auto before_repeat = radio_state(table);
    game.radio_status = "playing";
    host_fx.radio_next_poll = {};
    tick();
    game.radio_status = "ended";
    host_fx.radio_next_poll = {};
    tick();
    REQUIRE(radio_track(radio_state(table)) == 2 && radio_state(table) != before_repeat);
    REQUIRE(gm.handle_chat_command(host, &game, "/radio next"));
    REQUIRE(radio_track(radio_state(table)) != 2);
    REQUIRE(gm.handle_chat_command(host, &game, "/radio repeat off"));
    REQUIRE(gm.handle_chat_command(host, &game, "/radio shuffle off"));
    REQUIRE(!radio_repeat_enabled(table) && !radio_shuffle_enabled(table));
    table.set("hostRadioAuto", true);
    REQUIRE(gm.handle_chat_command(host, &game, "/radio queue 5"));
    REQUIRE(gm.handle_chat_command(host, &game, "/radio queue 6"));
    REQUIRE(gm.handle_chat_command(host, &game, "/radio next"));
    REQUIRE(radio_track(radio_state(table)) == 5 && radio_queue(table).size() == 1);
    game.radio_status = "playing";
    host_fx.radio_next_poll = {};
    tick();
    game.radio_status = "ended";
    host_fx.radio_next_poll = {};
    tick();
    REQUIRE(radio_track(radio_state(table)) == 6 && radio_queue(table).empty());
    REQUIRE(gm.handle_chat_command(host, &game, "/radio queue 8"));
    REQUIRE(gm.handle_chat_command(host, &game, "/radio queue 3"));
    REQUIRE(gm.handle_chat_command(host, &game, "/radio queue remove 1"));
    REQUIRE(radio_queue(table) == std::vector<int>{3});
    REQUIRE(gm.handle_chat_command(host, &game, "/radio queue remove 99"));
    REQUIRE(radio_queue(table) == std::vector<int>{3});
    REQUIRE(gm.handle_chat_command(lobby.net[1], &lobby.game[1], "/radio queue list"));
    REQUIRE(gm.handle_chat_command(lobby.net[1], &lobby.game[1], "/radio queue remove 1"));
    REQUIRE(radio_queue(table) == std::vector<int>{3});
    REQUIRE(gm.handle_chat_command(host, &game, "/radio stop"));
    REQUIRE(radio_queue(table).empty());
    lobby.run(20);
    lobby.game[1].radio_status = "playing";
    tick_gamemode_effects(guest, gm, lobby.game[1], guest_fx);
    REQUIRE(lobby.game[1].radio_queries == 0);
    table.set("hostRadio", next_radio_state(radio_state(table), 0));
    table.set("hostRadioAuto", false);
    tick();
}

int main() {
    test_hangout_to_story();
    test_lava_surface();
    test_royale_zone_surface();
    test_lava_climb();
    test_locked_map();
    Lobby lobby;
    test_radio_auto_tick(lobby);
    test_roles_and_ties(lobby);
    test_local_hunt_seeker_marker(lobby);
    test_local_carrier_marker(lobby);
    test_race_course(lobby);
    test_battle_royale(lobby);
    test_knockout_credit(lobby);
    test_leaving_the_arena(lobby);
    test_starts_and_breaks(lobby);
    test_playlist_flow();
    test_one_countdown();
    test_lava_start(lobby);
    test_knocked_down(lobby);
    test_ghosts_and_winner(lobby);
    test_boss_scenes();
    test_boss_without_host(lobby);
    test_party_deck(lobby);
    test_matches_and_results(lobby);
    test_mode_settings(lobby);
    test_coming_back(lobby);
    // Earlier rounds can exhaust the per-peer map change allowance before the
    // caught hider returns. Keep this scenario independent of wall-clock speed.
    {
        Lobby chasing;
        test_chasing_modes(chasing);
    }
    test_round_starts(lobby);
    test_hunt_maps(lobby);
    test_hunt_deck();
    test_crown_knockout(lobby);
    test_joining_mid_round(lobby);
    test_switch_while_joining(lobby);
    test_shared_options(lobby);
    test_chaos(lobby);
    test_teams(lobby);
    test_capture_brain(lobby);
    test_royale_hits_and_teams(lobby);
    test_sight_and_floating_race(lobby);
    test_laps_and_late_joiners(lobby);
    test_scavenger_hunt(lobby);
    test_web_busters(lobby);
    test_race_places(lobby);
    test_marked_spots(lobby);
    test_boss_rush_options(lobby);   // last: its many warps use up the host's limit on level changes
    std::puts("party modes ok");
    return 0;
}
