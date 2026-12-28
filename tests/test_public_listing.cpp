// A build that isn't an official release stays out of the home server's public list. Its rooms still open,
// and friends still join them by code. See src/net/public_listing.h.
#include "adapter/engine_adapter.h"
#include "core/product.h"
#include "mods/world_registry.h"
#include "net/network_manager.h"
#include "net/online_lobbies.h"
#include "net/public_listing.h"
#include "net/relay_server.h"

#include "psynet/game_registry.h"
#include "psynet/room_signature.h"

#include <atomic>
#include <chrono>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#define PSY_CHECK(cond)                                                                      \
    do {                                                                                     \
        if (!(cond)) {                                                                       \
            std::cerr << "CHECK FAILED (" << __FILE__ << ":" << __LINE__ << "): " #cond "\n"; \
            std::exit(1);                                                                    \
        }                                                                                    \
    } while (0)

using namespace psycoop;

namespace {

class QuietGame final : public EngineAdapter {
public:
    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return "CAMA"; }
    PlayerState read_local_player_state() const override { return {}; }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return true; }
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression&) override {}
    bool execute_game_lua(const std::string&) override { return true; }
    void show_hud_message(const std::string& message) override { hud.push_back(message); }
    int told(const std::string& text) const {
        int n = 0;
        for (const auto& line : hud) n += line.find(text) != std::string::npos;
        return n;
    }
    std::vector<std::string> hud;
};

void test_rules() {
    PublicListing r;
    r.game = "psychonauts";
    PSY_CHECK(!r.allows("2.31.227.157", 27779));
    PSY_CHECK(r.allows("play.example.org", 27779) && r.allows("2.31.227.157", 27780)); // someone else's server
    PublicListing other = r;
    other.game = "my-game"; // a copy with an ID of its own
    PSY_CHECK(other.allows("2.31.227.157", 27779));
    PublicListing release = r;
    release.official = true;
    PSY_CHECK(release.allows("2.31.227.157", 27779));
    PublicListing trying = r;
    trying.wanted_anyway = true;
    PSY_CHECK(trying.allows("2.31.227.157", 27779));
}

void test_levels() {
    for (const auto& world : WorldRegistry::builtins()) PSY_CHECK(WorldRegistry::is_level(world.code));
    for (const char* level : {"CALE", "LOBA", "STMU", "MENU", "ST00", "cama"}) PSY_CHECK(WorldRegistry::is_level(level));
    for (const char* level : {"", "01_HOUSE", "1234", "CAM", "CAMAX", "CAMA_DAY", "CAMA_NIGHT2", "_NIGHT", "dm_dust"}) {
        PSY_CHECK(!WorldRegistry::is_level(level));
    }
}

// Hosts a public room on the home server and returns whether it's listed
bool hosts_in_list(RelayServer& relay, QuietGame& game, bool friend_joins) {
    CoopNetworkManager host;
    host.set_lan_broadcast_enabled(false);
    host.configure_lobby_options("Camp", "", true);
    host.configure_relay("127.0.0.1", relay.local_port(), "CAMP-1");
    PSY_CHECK(host.start_host(0, "Raz"));
    for (int i = 0; i < 100 && !game.told("online room ready"); ++i) {
        relay.poll_once();
        host.tick(game, 0.02f);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    PSY_CHECK(game.told("online room ready") == 1 && relay.active_room_count() == 1);
    const bool listed = relay.build_status_json().find("\"public_rooms\": 1") != std::string::npos;
    if (friend_joins) {
        QuietGame friend_game;
        CoopNetworkManager guest;
        PSY_CHECK(guest.start_client_via_relay("127.0.0.1", relay.local_port(), "CAMP-1", "Lili"));
        for (int i = 0; i < 1000 && !guest.is_connected(); ++i) {
            relay.poll_once();
            host.tick(game, 0.02f);
            guest.tick(friend_game, 0.02f);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        PSY_CHECK(guest.is_connected());
        guest.stop();
    }
    host.stop();
    relay.poll_once();
    return listed;
}

void test_hosting() {
    RelayServer relay;
    PSY_CHECK(relay.start(0));
    PublicListing& rules = public_listing_rules();
    const PublicListing before = rules;
    PSY_CHECK(rules.game == kGameId);
    rules.official = false; // it's on when the Release workflow runs the tests
    rules.key.reset();
    rules.home_game = std::string(kGameId);
    rules.home_server = "127.0.0.1";
    rules.home_port = relay.local_port();

    QuietGame copy;
    PSY_CHECK(!hosts_in_list(relay, copy, true));
    PSY_CHECK(copy.told(kNotOfficial) == 1);

    rules.official = true;
    QuietGame release;
    PSY_CHECK(hosts_in_list(relay, release, false));
    PSY_CHECK(release.told(kNotOfficial) == 0);

    rules.official = false;
    rules.wanted_anyway = true;
    QuietGame trying;
    PSY_CHECK(hosts_in_list(relay, trying, false) && trying.told(kNotOfficial) == 0);

    rules.wanted_anyway = false;
    rules.home_port = 1; // this server is now the copy's own
    QuietGame own_server;
    PSY_CHECK(hosts_in_list(relay, own_server, false) && own_server.told(kNotOfficial) == 0);
    rules = before;
}

psynet::ReleaseSigner made_up_key(unsigned number) {
    psynet::ReleaseSigner signer{number, {}};
    for (std::size_t i = 0; i < signer.key.size(); ++i) signer.key[i] = static_cast<std::uint8_t>(number * 31 + i);
    return signer;
}

std::string hex(const psynet::PublicKey& key) {
    std::string out;
    for (const std::uint8_t b : key) {
        out.push_back("0123456789abcdef"[b >> 4]);
        out.push_back("0123456789abcdef"[b & 15]);
    }
    return out;
}

// A server that lists only releases that have the key
void test_signing() {
    PublicListing& rules = public_listing_rules();
    const PublicListing before = rules;
    rules.official = true;
    const auto release = made_up_key(65001), replaced = made_up_key(65002);
    const std::string game(kGameId);
    const auto set_up = [&](RelayServer& relay, bool required) {
        std::string error;
        PSY_CHECK(relay.set_keys(game + ":65001:" + hex(psynet::public_key_of(release.key)), error));
        PSY_CHECK(relay.set_official_only(required ? game : "", error) && relay.start(0));
    };
    const auto listed = [](const RelayServer& relay) { return relay.build_status_json().find("\"public_rooms\": 1") != std::string::npos; };
    const auto pump = [](RelayServer& relay, CoopNetworkManager& net, QuietGame& game_of_host, int steps) {
        for (int i = 0; i < steps; ++i) {
            relay.poll_once();
            net.tick(game_of_host, 0.1f);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    };
    const auto open_room = [](CoopNetworkManager& net, std::uint16_t port, bool is_public = true) {
        net.set_lan_broadcast_enabled(false);
        net.configure_lobby_options("Camp", "", is_public);
        net.configure_relay("127.0.0.1", port, "CAMP-1");
        PSY_CHECK(net.start_host(0, "Raz"));
    };

    // Every room is listed: a release signs all the same, and a copy hears nothing about it
    for (const bool with_key : {true, false}) {
        rules.key.reset();
        if (with_key) rules.key = release;
        RelayServer relay;
        set_up(relay, false);
        CoopNetworkManager net;
        QuietGame game_of_host;
        open_room(net, relay.local_port());
        pump(relay, net, game_of_host, 40);
        PSY_CHECK(listed(relay) && relay.official_room_count() == (with_key ? 1u : 0u) && game_of_host.told("can join") == 0);
        net.stop();
    }

    RelayServer relay;
    set_up(relay, true);
    const std::uint16_t port = relay.local_port();
    rules.key = release;
    CoopNetworkManager net;
    QuietGame ours;
    open_room(net, port);
    pump(relay, net, ours, 40);
    PSY_CHECK(listed(relay) && ours.told("can join") == 0);
    // The server restarts and has forgotten the room. The host signs it again by itself.
    relay.stop();
    PSY_CHECK(relay.start(port) && !listed(relay));
    pump(relay, net, ours, 120);
    PSY_CHECK(listed(relay) && relay.official_room_count() == 2 && ours.told("can join") == 0);
    net.stop();
    relay.poll_once();

    // No key, or one the server doesn't know any more: the room is open but not listed, and the host is told why, once.
    for (const bool old_key : {false, true}) {
        rules.key.reset();
        if (old_key) rules.key = replaced;
        CoopNetworkManager copy;
        QuietGame theirs;
        open_room(copy, port);
        pump(relay, copy, theirs, 150);
        PSY_CHECK(relay.active_room_count() == 1 && !listed(relay) && theirs.told("online room ready") == 1);
        PSY_CHECK(theirs.told(old_key ? kKeyReplaced : kNotOfficial) == 1 && theirs.told("can join") == 1);
        copy.stop();
        relay.poll_once();
    }
    // A host who didn't want to be listed isn't told anything
    rules.key.reset();
    CoopNetworkManager hidden;
    QuietGame quiet;
    open_room(hidden, port, false);
    pump(relay, hidden, quiet, 60);
    PSY_CHECK(relay.active_room_count() == 1 && quiet.told("can join") == 0);
    hidden.stop();
    rules = before;
}

// A host proves its address before it opens a room, so a server that's full of others still has a place for it
void test_proven_host() {
    const auto open_room = [](CoopNetworkManager& net, std::uint16_t port) {
        net.set_lan_broadcast_enabled(false);
        net.configure_lobby_options("Camp", "", false);
        net.configure_relay("127.0.0.1", port, "CAMP-1");
        PSY_CHECK(net.start_host(0, "Raz"));
    };
    {
        RelayServer relay;
        relay.set_max_rooms(1);
        PSY_CHECK(relay.start(0));
        UdpTransport unproven;
        PSY_CHECK(unproven.bind(0));
        const std::string msg = "PSYRELAY1|REGISTER3|OTHER-1|1|8|coop|CAMA|Ann|0|0|Room|" + std::string(kGameId) + "|" + std::to_string(kProtocolVersion);
        PSY_CHECK(unproven.send_to({"127.0.0.1", relay.local_port()}, {msg.begin(), msg.end()}));
        CoopNetworkManager net;
        QuietGame game;
        for (int i = 0; i < 200 && relay.active_room_count() < 1; ++i) {
            relay.poll_once();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        PSY_CHECK(relay.active_room_count() == 1);
        open_room(net, relay.local_port());
        for (int i = 0; i < 5; ++i) net.tick(game, 0.01f); // the answer takes a few frames
        for (int i = 0; i < 300 && !net.relay_registered(); ++i) {
            relay.poll_once();
            net.tick(game, 0.01f);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        PSY_CHECK(net.relay_registered() && game.told("busy") == 0);
    }
    // A server that doesn't know the question gets the room as before
    UdpTransport old_server;
    PSY_CHECK(old_server.bind(0));
    CoopNetworkManager net;
    QuietGame game;
    open_room(net, old_server.local_port());
    const auto start = std::chrono::steady_clock::now();
    std::vector<std::string> heard;
    while (heard.size() < 2 && std::chrono::steady_clock::now() - start < std::chrono::seconds(5)) {
        net.tick(game, 0.005f);
        ReceivedDatagram d;
        while (old_server.poll_receive(d)) heard.emplace_back(d.payload.begin(), d.payload.end());
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    PSY_CHECK(heard.size() >= 2 && heard[1] == "PSYRELAY1|PROVE" && heard[0].rfind("PSYRELAY1|REGISTER3|CAMP-1|", 0) == 0);
    PSY_CHECK(heard[0].ends_with("|" + std::to_string(kProtocolVersion))); // and no proof at the end
}

// In a release build: the key has to be there, and be the one that servers know. Otherwise its rooms
// would drop out of the list on every server that takes only official releases.
void test_the_real_key() {
    const PublicListing& rules = public_listing_rules();
    std::string known_numbers;
    for (const auto& known : psynet::kGameKeys) {
        if (known.game != kGameId) continue;
        known_numbers += " " + std::to_string(known.number);
        if (rules.key && known.number == rules.key->number && known.public_key == hex(psynet::public_key_of(rules.key->key))) return;
    }
    if (known_numbers.empty() || !(rules.official || rules.key)) return; // no keys yet, or not a release build
    std::cerr << (rules.key ? "The secret PSYNET_RELEASE_KEY has key " + std::to_string(rules.key->number) +
                                  ", which isn't one that psynet-server has for this game (number:" + known_numbers + ")"
                            : std::string("This release has no key, because the secret PSYNET_RELEASE_KEY is missing"))
              << ". See docs/release-key.md\n";
    std::exit(1);
}

// Another game's room that kept our ID isn't shown, and doesn't slow the list down
void test_foreign_levels_are_hidden() {
    RelayServer relay;
    PSY_CHECK(relay.start(0));
    UdpTransport host;
    PSY_CHECK(host.bind(0));
    for (const std::string room : {"CAMP-1|1|8|coop|CAMA", "HOUSE-1|1|8|coop|01_HOUSE"}) {
        const std::string msg = "PSYRELAY1|REGISTER3|" + room + "|Raz|1|0|My room|" + std::string(kGameId) + "|" +
                                std::to_string(kProtocolVersion);
        PSY_CHECK(host.send_to({"127.0.0.1", relay.local_port()}, {msg.begin(), msg.end()}));
    }
    for (int i = 0; i < 200 && relay.active_room_count() < 2; ++i) {
        relay.poll_once();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    PSY_CHECK(relay.active_room_count() == 2);
    std::atomic<bool> done{false};
    std::thread server([&] {
        while (!done) {
            relay.poll_once();
            relay.wait_readable(5);
        }
    });
    const auto start = std::chrono::steady_clock::now();
    const OnlineLobbyList list = query_online_lobbies("127.0.0.1", relay.local_port());
    const auto took = std::chrono::steady_clock::now() - start;
    done = true;
    server.join();
    PSY_CHECK(list.reachable && list.rooms.size() == 1 && list.rooms[0].room_code == "CAMP-1");
    PSY_CHECK(took < std::chrono::milliseconds(1000)); // it stops when every room has arrived, not at its time limit
}

} // namespace

int main() {
    test_rules();
    test_levels();
    test_the_real_key();
    test_hosting();
    test_signing();
    test_proven_host();
    test_foreign_levels_are_hidden();
    std::cout << "All public listing tests passed\n";
    return 0;
}
