// The host leaves or disappears, and another player takes over: on a LAN and through PsyNet, with
// the scores and rules kept, and only when the host allowed it.
#include "adapter/engine_adapter.h"
#include "mods/gamemode_manager.h"
#include "net/network_manager.h"
#include "net/relay_server.h"

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

using namespace psycoop;
#define REQUIRE(x) do { if (!(x)) { std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
// Packets can take a while on a busy machine, so what comes from another player is waited for.
#define WAIT_FOR(room, x) do { (room).run_until([&] { return (x); }); REQUIRE(x); } while (0)

namespace {

struct Game final : EngineAdapter {
    std::string level = "CAMA";
    PlayerState state{};

    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return level; }
    PlayerState read_local_player_state() const override { return state; }
    SavedProgression read_local_saved_progression() const override { return {}; }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return true; }
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression&) override {}
    void teleport_local_player(const Vec3& p) override { state.position = p; }
    void warp_to_level(const std::string& l) override { level = l; }
    bool execute_game_lua(const std::string&) override { return true; }
    bool is_lua_ready() const override { return true; }
};

struct Room {
    RelayServer relay;
    std::array<CoopNetworkManager, 4> net;
    std::array<Game, 4> game;
    std::array<GameModeManager, 4> modes;
    std::array<bool, 4> crashed{};
    bool online;

    explicit Room(bool through_relay, bool allow = true) : online(through_relay) {
        if (online) {
            REQUIRE(relay.start(0));
            // Four players share one address here, and their time runs 20 times faster than the relay's
            relay.set_relay_rate_limit(100000);
            relay.set_control_rate_limit(10000);
        }
        for (std::size_t i = 0; i < game.size(); ++i) {
            game[i].state.health = 10;
            game[i].state.position = Vec3{5000.0f * static_cast<float>(i), 0.0f, 0.0f};
        }
        net[0].set_lan_broadcast_enabled(false);
        net[0].configure_lobby_options("Camp Night", "secret", false);
        net[0].configure_host_migration(allow);
        if (online) net[0].configure_relay("127.0.0.1", relay.local_port(), "MOVE-1");
        REQUIRE(net[0].start_host(0, "Player0"));
        for (std::size_t i = 1; i < net.size(); ++i) {
            net[i].set_lan_broadcast_enabled(false);
            net[i].configure_lobby_options("", "secret", true);
            const std::string name = "Player" + std::to_string(i);
            REQUIRE(online ? net[i].start_client_via_relay("127.0.0.1", relay.local_port(), "MOVE-1", name)
                           : net[i].start_client("127.0.0.1", net[0].local_port(), name));
            run_until([&] { return net[i].is_connected(); });
            REQUIRE(net[i].is_connected() && net[i].local_global_index() == i);
        }
        run(60);
    }
    ~Room() { for (std::size_t i = net.size(); i-- > 0;) net[i].stop(); }

    void run(int ticks, float dt = 0.04f) {
        for (int t = 0; t < ticks; ++t) {
            if (online) relay.poll_once();
            for (std::size_t i = 0; i < net.size(); ++i) {
                if (crashed[i] || net[i].role() == NetworkRole::Disconnected) continue;
                net[i].tick(game[i], dt);
                modes[i].tick(net[i], dt, &game[i]);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    template <typename Done>
    void run_until(Done done, int limit = 2000, float dt = 0.04f) {
        for (int t = 0; t < limit && !done(); ++t) run(1, dt);
    }
    // Player 1 hosts, and 2 and 3 are with them.
    bool moved() const {
        return net[1].role() == NetworkRole::Host && net[2].is_connected() && net[3].is_connected() &&
               net[1].session().network_players()[1].connected && net[1].session().network_players()[2].connected &&
               !net[1].session().network_players()[3].connected;
    }
    std::string text(std::size_t i, const char* key) const {
        const auto v = net[i].session().global_sync_table().get(key);
        return v && std::holds_alternative<std::string>(*v) ? std::get<std::string>(*v) : std::string();
    }
    std::int64_t wins(std::size_t viewer, const std::string& name) const {
        const auto& s = net[viewer].session();
        for (std::size_t i = 0; i < kMaxPlayers; ++i) {
            if (!s.network_players()[i].connected || s.network_players()[i].display_name != name) continue;
            const auto v = s.player_sync_table(i).get("wins");
            return v && std::holds_alternative<std::int64_t>(*v) ? std::get<std::int64_t>(*v) : 0;
        }
        return -1;
    }
    void play_freeze_tag() {
        GameModeRules rules{};
        rules.round_time_sec = 240.0f;
        rules.hide_time_sec = 45.0f;
        modes[0].configure_rules(rules);
        modes[0].set_setting(net[0], GameModeManager::RaceLaps, 3);
        net[0].set_physics_modifiers(75, 100);
        modes[0].set_mode(net[0], GameMode::FreezeTag, &game[0]);
        net[0].session().player_sync_table(0).set("wins", std::int64_t{4});
        net[0].session().player_sync_table(1).set("wins", std::int64_t{2});
        net[0].session().player_sync_table(3).set("wins", std::int64_t{1});
        modes[0].set_party_playlist(net[0], &game[0], true, false);
        REQUIRE(modes[0].start_active_mode_round(net[0], &game[0]));
        run(60);
        WAIT_FOR(*this, modes[1].round_state(net[1]) == RoundState::Active);
        // Players 1 to 3 have to know these before the host goes
        for (std::size_t i = 1; i < net.size(); ++i)
            WAIT_FOR(*this, net[i].gravity_pct() == 75 && text(i, "playlistMode") == "ON" && wins(i, "Player0") == 4 && wins(i, "Player1") == 2 && wins(i, "Player3") == 1);
    }
    void check_kept() {
        REQUIRE(net[1].local_global_index() == 0 && net[1].took_over());
        // The others hear the rules from the new host, which can be just after connecting
        WAIT_FOR(*this, text(1, "gamemode") == "freeze_tag" && text(3, "gamemode") == "freeze_tag");
        WAIT_FOR(*this, net[1].gravity_pct() == 75 && net[2].gravity_pct() == 75);
        REQUIRE(modes[1].rules().round_time_sec == 240.0f && modes[1].rules().hide_time_sec == 45.0f);
        REQUIRE(modes[1].setting(GameModeManager::RaceLaps) == 3);
        REQUIRE(!modes[1].is_party_playlist_enabled() && text(1, "playlistMode").empty());   // it doesn't move, and the menu says so
        run(60);
        WAIT_FOR(*this, wins(2, "Player1") == 2 && wins(2, "Player3") == 1 && wins(2, "Player2") == 0);
        WAIT_FOR(*this, wins(2, "Player0") == -1);
        // The round starts again once everyone's back.
        WAIT_FOR(*this, modes[1].round_state(net[1]) == RoundState::Active);
        WAIT_FOR(*this, modes[2].round_state(net[2]) == RoundState::Active);
    }
};

void test_host_leaves(bool online) {
    Room room(online);
    room.play_freeze_tag();
    const std::string old_key = room.net[0].host_fingerprint();
    room.net[0].leave_multiplayer(room.game[0]);
    // Those who follow see who they're joining, and how long it can really take
    bool told = false;
    room.run_until([&] {
        const auto& net = room.net[2];
        if (net.is_reconnecting_to_host() && !net.next_host_name().empty()) {
            told = net.next_host_name() == "Player1" && net.host_reconnect_seconds_left() > 40.0f && net.host_reconnect_limit_sec() == 50.0f;
        }
        return room.moved();
    });
    REQUIRE(room.moved());
    REQUIRE(told && room.net[2].next_host_name().empty());
    room.check_kept();
    if (online) {
        // The same code still works, and the new host's own key is the one the others hold it to.
        REQUIRE(room.net[1].online_invite().rfind("MOVE-1@", 0) == 0);
        REQUIRE(room.net[1].host_fingerprint() != old_key);
        REQUIRE(room.net[2].host_fingerprint() == room.net[1].host_fingerprint());
        REQUIRE(room.net[0].start_client_via_relay("127.0.0.1", room.relay.local_port(), "MOVE-1", "Player0"));
    } else {
        REQUIRE(room.net[0].start_client("127.0.0.1", room.net[1].local_port(), "Player0"));
    }
    WAIT_FOR(room, room.net[0].is_connected());
    room.run(40);
    WAIT_FOR(room, room.net[0].is_connected() && room.wins(1, "Player0") == 4);   // back as a guest, wins and all

    WAIT_FOR(room, room.wins(2, "Player0") == 4 && room.wins(3, "Player0") == 4);

    // It can move again, to whoever is first in the room now.
    const std::size_t next = room.net[2].local_global_index() < room.net[3].local_global_index() ? 2 : 3;
    const std::size_t last = next == 2 ? 3 : 2;
    room.net[1].leave_multiplayer(room.game[1]);
    WAIT_FOR(room, room.net[next].role() == NetworkRole::Host && room.net[last].is_connected() && room.net[0].is_connected());
    WAIT_FOR(room, room.text(last, "roomName") == "Camp Night");
    room.run(60);
    WAIT_FOR(room, room.wins(last, "Player0") == 4 && room.wins(0, "Player3") == 1);
}

void test_host_crashes(bool online) {
    Room room(online);
    if (online) room.relay.set_room_ttl_seconds(1.0f);
    room.play_freeze_tag();
    room.crashed[0] = true;   // no goodbye, and its room code stays taken for a while
    room.run_until([&] { return room.moved(); }, 4000);
    REQUIRE(room.moved());
    room.check_kept();
}

void test_turned_off() {
    Room room(false, false);
    room.net[0].leave_multiplayer(room.game[0]);
    room.run(60);
    for (std::size_t i = 1; i < 4; ++i) REQUIRE(room.net[i].role() == NetworkRole::Disconnected);

    Room other(false);
    REQUIRE(other.net[2].host_migration());
    other.net[0].set_host_migration(false, &other.game[0]);
    other.run(20);
    WAIT_FOR(other, !other.net[1].host_migration() && !other.net[2].host_migration() && !other.net[3].host_migration());
    other.net[0].leave_multiplayer(other.game[0]);
    other.run(60);
    REQUIRE(other.net[1].role() == NetworkRole::Disconnected);
}

// A player the host removed goes to the menu, not off to host a game alone.
void test_kicked() {
    Room room(false);
    room.net[0].kick_player("Player1", "", room.game[0]);
    room.run(40);
    WAIT_FOR(room, room.net[1].role() == NetworkRole::Disconnected);
    REQUIRE(room.net[2].is_connected());
    room.run(40);
    room.net[0].leave_multiplayer(room.game[0]);
    WAIT_FOR(room, room.net[2].role() == NetworkRole::Host && room.net[3].is_connected());
}

} // namespace

int main() {
    test_turned_off();
    test_kicked();
    test_host_leaves(false);
    test_host_crashes(false);
    test_host_leaves(true);
    test_host_crashes(true);
    std::puts("host migration ok");
    return 0;
}
