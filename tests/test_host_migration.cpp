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
#include <filesystem>
#include <functional>
#include <set>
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
    void show_hud_message(const std::string& text) override { hud += text + "\n"; }
    std::string hud;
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
    // A co-op story, with everyone's saves in their own folder. Player 1 has some of their own already.
    void play_story(int own_stories) {
        std::filesystem::remove_all(saves());
        for (std::size_t i = 0; i < net.size(); ++i) net[i].configure_coop_options(false, false, "", saves(i));
        for (int i = 0; i < own_stories; ++i) {
            CoopSaveData own;
            own.slot_id = CoopSaveStore::kSlots[i];
            own.last_level = "MMI1";
            own.saved_at_epoch = 1000 + i;
            REQUIRE(CoopSaveStore::save(saves(1), own));
        }
        for (Game& g : game) g.level = "CAKC";
        run(60);
        publish(0, "bBeforeTheMove");
        WAIT_FOR(*this, net[1].world_event_count() == 1);
    }
    void publish(std::size_t i, const char* key) {
        WorldEvent seen;
        seen.scope = "CA";
        seen.key = key;
        seen.value = "1";
        seen.is_number = true;
        net[i].publish_world_event(seen);
    }
    static std::filesystem::path saves() { return std::filesystem::temp_directory_path() / "brain_tumbler_test_new_host"; }
    static std::filesystem::path saves(std::size_t i) { return saves() / std::to_string(i); }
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

// It was the next host's own connection that failed. They host alone for a while, then go back.
void test_cut_off() {
    Room room(false);
    room.play_freeze_tag();
    room.crashed[1] = true;
    room.run_until([&] { return !room.net[0].session().network_players()[1].connected; });
    REQUIRE(room.net[0].role() == NetworkRole::Host && room.net[2].is_connected() && room.net[3].is_connected());
    for (int i = 0; i < 200 && room.net[1].role() != NetworkRole::Host; ++i) room.net[1].tick(room.game[1], 1.0f);
    REQUIRE(room.net[1].role() == NetworkRole::Host);
    room.crashed[1] = false;
    WAIT_FOR(room, room.net[1].role() == NetworkRole::Client && room.net[1].is_connected());
    REQUIRE(room.game[1].hud.find("Your connection is back") != std::string::npos);
    room.run(40);
    REQUIRE(room.net[0].role() == NetworkRole::Host && room.net[0].session().network_players()[1].connected);
    WAIT_FOR(room, room.wins(0, "Player1") == 2 && room.net[2].is_connected() && room.net[3].is_connected());
}

// With no network at all they don't take over. They wait, and get back in when there is one.
void test_no_network() {
    Room room(false);
    bool network = false;
    room.net[1].set_network_check([&] { return network; });
    room.crashed[1] = true;
    room.run_until([&] { return !room.net[0].session().network_players()[1].connected; });
    for (int i = 0; i < 200; ++i) {
        room.net[1].tick(room.game[1], 1.0f);
        REQUIRE(room.net[1].role() == NetworkRole::Client);
    }
    REQUIRE(room.net[1].has_no_network() && !room.net[1].is_connected());
    network = true;
    room.crashed[1] = false;
    WAIT_FOR(room, room.net[1].is_connected());
    REQUIRE(room.net[1].role() == NetworkRole::Client && room.net[0].session().network_players()[1].connected);
}

// The story goes on in a free slot of the new host's, and what they have stays as it is
void test_story_kept(bool online, int own_stories, bool crash) {
    Room room(online);
    room.play_story(own_stories);
    if (crash) room.crashed[0] = true;
    else room.net[0].leave_multiplayer(room.game[0]);
    WAIT_FOR(room, room.moved());
    const std::string slot = own_stories < 3 ? CoopSaveStore::kSlots[own_stories] : CoopSaveStore::kExtraSlots[0];
    WAIT_FOR(room, room.net[1].coop_save_slot() == slot && CoopSaveStore::exists(room.saves(1), slot));
    REQUIRE(room.game[1].hud.find("Saving this story in " + CoopSaveStore::slot_name(slot)) != std::string::npos);
    room.publish(1, "bAfterTheMove");
    room.run(5);
    room.net[1].leave_multiplayer(room.game[1]);
    CoopSaveData kept;
    REQUIRE(CoopSaveStore::load(room.saves(1), slot, kept) && kept.world_events.size() == 2 && kept.last_level == "CAKC");
    for (int i = 0; i < own_stories; ++i) {
        CoopSaveData own;
        REQUIRE(CoopSaveStore::load(room.saves(1), CoopSaveStore::kSlots[i], own) && own.saved_at_epoch == 1000 + i && own.last_level == "MMI1");
    }
    REQUIRE(!std::filesystem::exists(room.saves(2)) && !std::filesystem::exists(room.saves(3)));   // only who hosts
    std::filesystem::remove_all(room.saves());
}

// Alone after losing the host: it may be back in a moment, so a slot is used only after a minute. Going back to the
// host leaves that story where it is.
void test_story_alone() {
    Room room(false);
    room.play_story(1);
    room.crashed[1] = true;
    room.run_until([&] { return !room.net[0].session().network_players()[1].connected; });
    auto& net = room.net[1];
    for (int i = 0; i < 200 && net.role() != NetworkRole::Host; ++i) net.tick(room.game[1], 1.0f);
    REQUIRE(net.role() == NetworkRole::Host);
    for (int i = 0; i < 50; ++i) net.tick(room.game[1], 0.01f);
    REQUIRE(net.coop_save_slot().empty() && !CoopSaveStore::exists(room.saves(1), "slot2"));
    room.publish(1, "bAlone");
    for (int i = 0; i < 70; ++i) net.tick(room.game[1], 1.0f);   // the others stand still, so nobody answers
    REQUIRE(net.coop_save_slot() == "slot2" && CoopSaveStore::exists(room.saves(1), "slot2"));
    room.publish(1, "bRightBeforeGoingBack");   // going back doesn't write to the slot again
    room.crashed[1] = false;
    WAIT_FOR(room, net.role() == NetworkRole::Client && net.is_connected());
    CoopSaveData kept;
    REQUIRE(net.coop_save_slot().empty() && CoopSaveStore::load(room.saves(1), "slot2", kept) && kept.world_events.size() == 2);
    WAIT_FOR(room, net.world_event_count() == 1);   // the group's story is the host's
    std::filesystem::remove_all(room.saves());
}

std::multiset<std::string> content(const CoopSaveData& d) {
    std::multiset<std::string> out{d.last_level, std::to_string(d.progression.psi_rank), std::to_string(d.progression.unlocked_powers),
                                   std::to_string(d.progression.arrowheads), std::to_string(d.progression.psi_cards)};
    for (const auto& [level, name] : d.collected_entities) out.insert(level + "/" + name);
    for (const WorldEvent& ev : d.world_events) out.insert(ev.scope + "." + ev.key + "=" + ev.value);
    return out;
}

// Three evenings of one story. The first host leaves early, joins the next evening and brings their save up to date.
// The other keeps it in the same slot every time, and nothing else changes on either computer.
void test_story_goes_around() {
    const auto dir = [](int i) { return Room::saves(static_cast<std::size_t>(i)); };
    std::filesystem::remove_all(Room::saves());
    const auto put = [&](int who, const char* slot, const char* level, std::int64_t when) {
        CoopSaveData own;
        own.slot_id = slot;
        own.story_id = CoopSaveStore::new_story_id();
        own.last_level = level;
        own.saved_at_epoch = when;
        REQUIRE(CoopSaveStore::save(dir(who), own));
    };
    const auto read = [&](int who, const char* slot) {
        CoopSaveData d;
        REQUIRE(CoopSaveStore::load(dir(who), slot, d));
        return d;
    };
    const auto age = [&](int who, const char* slot, std::int64_t sec) {   // as if it was saved some time ago
        CoopSaveData d = read(who, slot);
        d.saved_at_epoch -= sec;
        REQUIRE(CoopSaveStore::save(dir(who), d));
        return d;
    };
    const auto event = [](const char* key) {
        WorldEvent ev;
        ev.scope = "CA";
        ev.key = key;
        ev.value = "1";
        ev.is_number = true;
        return ev;
    };
    struct Two {
        std::array<CoopNetworkManager, 2> net;
        std::array<Game, 2> game;
        Two(int host, const char* slot, const char* level) {
            const int guest = 1 - host;
            for (int i = 0; i < 2; ++i) {
                net[i].set_lan_broadcast_enabled(false);
                game[i].state.health = 10;
                game[i].level = level;
                net[i].configure_coop_options(false, false, i == host ? slot : "", Room::saves(static_cast<std::size_t>(i)));
            }
            REQUIRE(net[host].start_host(0, host == 0 ? "Raz" : "Lili"));
            run(20);
            REQUIRE(net[guest].start_client("127.0.0.1", net[host].local_port(), guest == 0 ? "Raz" : "Lili"));
            REQUIRE(until([&] { return net[guest].can_keep_story(); }));
            run(60);   // the host picks who's next once a second
        }
        void run(int ticks) {
            for (int t = 0; t < ticks; ++t) {
                for (int i = 0; i < 2; ++i) net[i].tick(game[i], 0.04f);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        bool until(const std::function<bool()>& done) {
            for (int t = 0; t < 4000 && !done(); ++t) run(1);
            return done();
        }
        bool heard(int i, const char* text) const { return game[i].hud.find(text) != std::string::npos; }
    };

    put(0, "slot1", "MMI1", 1000);
    put(1, "slot1", "MMI1", 1001);
    std::string id;
    {   // The first evening: Raz hosts a new story and leaves
        Two t(0, "slot2", "CAKC");
        REQUIRE(!t.heard(1, "You have this story"));   // not the one Lili has
        REQUIRE(t.net[0].publish_collected_entity("CAKC", "Arrowhead1") && t.net[0].publish_collected_entity("CAMA", "Figment9"));
        t.net[0].publish_world_event(event("bOne"));
        REQUIRE(t.until([&] { return t.net[1].world_event_count() == 1; }));
        t.net[0].leave_multiplayer(t.game[0]);
        REQUIRE(t.until([&] { return t.net[1].coop_save_slot() == "slot2"; }));
        t.net[1].publish_world_event(event("bTwo"));
        t.run(5);
        t.net[1].leave_multiplayer(t.game[1]);
        id = read(0, "slot2").story_id;
        REQUIRE(CoopSaveStore::is_story_id(id) && read(1, "slot2").story_id == id);
        REQUIRE(read(1, "slot2").with == "Raz" && read(0, "slot2").with.empty());
        REQUIRE(read(1, "slot2").world_events.size() == 2 && read(1, "slot2").collected_entities.size() == 2);
    }
    age(0, "slot2", 90000);
    age(1, "slot2", 80000);
    {   // The second: Raz hosts the older save, and both hear that Lili's is newer. Picking it once replaces nothing.
        Two t(0, "slot2", "CAKC");
        REQUIRE(t.until([&] { return t.heard(1, "in Slot 2 is newer") && t.heard(0, "Lili has a newer save of this story"); }));
        const auto before = content(read(1, "slot2"));
        t.net[1].toggle_keep_story(t.game[1]);
        REQUIRE(!t.net[1].keeping_story() && t.heard(1, "newer than this game") && content(read(1, "slot2")) == before);
        t.net[1].leave_multiplayer(t.game[1]);
        t.net[0].leave_multiplayer(t.game[0]);
    }
    age(0, "slot2", 90000);   // Raz played on for a moment, but Lili's is the one they go on from
    {   // So Lili hosts, and Raz brings the older save up to date and goes on keeping it
        Two t(1, "slot2", "MMI1");
        REQUIRE(t.until([&] { return t.heard(0, "You have this story in Slot 2"); }) && !t.heard(1, "newer save"));
        REQUIRE(read(0, "slot2").world_events.size() == 1);   // not without being asked
        t.net[0].toggle_keep_story(t.game[0]);
        REQUIRE(t.net[0].keeping_story() && read(0, "slot2").world_events.size() == 2);
        t.net[1].publish_collected_entity("CALI", "Brain3");
        t.net[0].publish_world_event(event("bThree"));
        REQUIRE(t.until([&] { return t.net[1].world_event_count() == 3 && t.net[0].entity_store().list_all_collected().size() == 3; }));
        t.run(20);
        t.net[0].leave_multiplayer(t.game[0]);
        t.run(5);
        t.net[1].leave_multiplayer(t.game[1]);
        REQUIRE(content(read(0, "slot2")) == content(read(1, "slot2")) && read(0, "slot2").collected_entities.size() == 3);
        REQUIRE(read(0, "slot2").with.empty() && read(1, "slot2").with == "Raz" && read(0, "slot2").last_level == "MMI1");
        REQUIRE(!CoopSaveStore::copies(dir(0), "slot2").empty());   // the older one is still there
    }
    {   // Raz can host it from that copy, and leaves again. Lili still has it in one slot.
        Two t(0, "slot2", "MMI1");
        REQUIRE(t.net[0].world_event_count() == 3 && !t.heard(0, "newer save"));
        t.net[0].leave_multiplayer(t.game[0]);
        REQUIRE(t.until([&] { return t.net[1].coop_save_slot() == "slot2"; }));
        t.net[1].leave_multiplayer(t.game[1]);
    }
    for (int i = 0; i < 2; ++i) {
        REQUIRE(CoopSaveStore::stories(dir(i)).size() == 3 && !CoopSaveStore::exists(dir(i), "slot3"));
        REQUIRE(read(i, "slot1").saved_at_epoch == 1000 + i && read(i, "slot1").last_level == "MMI1" && read(i, "slot2").story_id == id);
    }
    std::filesystem::remove_all(Room::saves());
}

// A guest who has nothing of the story keeps a copy in an empty slot, and it stops when a party mode starts
void test_guest_keeps_copy() {
    Room room(false);
    room.play_story(1);
    auto& net = room.net[1];
    // Someone who joins late gets everything the group has collected, in every level
    room.net[3].leave_multiplayer(room.game[3]);
    for (int i = 0; i < 7000; ++i) {
        REQUIRE(room.net[0].publish_collected_entity(i % 2 ? "BBA1" : "SACU", "LongNameOfAFigmentInThisLevel" + std::to_string(i)));
        if (i % 100 == 0) room.run(4);
    }
    REQUIRE(room.net[3].start_client("127.0.0.1", room.net[0].local_port(), "Late"));
    WAIT_FOR(room, room.net[3].can_keep_story());
    REQUIRE(room.net[3].entity_store().list_all_collected().size() == 7000);
    WAIT_FOR(room, net.can_keep_story() && net.entity_store().list_all_collected().size() == 7000);
    REQUIRE(net.my_copy().slot.empty() && !CoopSaveStore::exists(room.saves(1), "slot2"));
    net.toggle_keep_story(room.game[1]);
    CoopSaveData kept;
    REQUIRE(CoopSaveStore::load(room.saves(1), "slot2", kept) && kept.with == "Player0" && kept.last_level == "CAKC");
    room.modes[0].set_mode(room.net[0], GameMode::FreezeTag, &room.game[0]);
    WAIT_FOR(room, !net.keeping_story() && !net.can_keep_story());
    room.run(20);
    net.leave_multiplayer(room.game[1]);
    REQUIRE(CoopSaveStore::load(room.saves(1), "slot2", kept) && kept.progression.unlocked_powers == 0);
    REQUIRE(!std::filesystem::exists(room.saves(2)));
    std::filesystem::remove_all(room.saves());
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
    test_cut_off();
    test_no_network();
    test_story_kept(false, 1, false);
    test_story_kept(false, 3, false);
    test_story_kept(false, 0, true);
    test_story_kept(true, 1, false);
    test_story_alone();
    test_story_goes_around();
    test_guest_keeps_copy();
    test_host_leaves(false);
    test_host_crashes(false);
    test_host_leaves(true);
    test_host_crashes(true);
    std::puts("host migration ok");
    return 0;
}
