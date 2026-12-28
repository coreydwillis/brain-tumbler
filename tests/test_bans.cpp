// A banned player stays out under another name: in the same room, on a dedicated server after a restart, and with
// the next host. Two hosts can't tell from the IDs they get that they met the same player.
#include "adapter/engine_adapter.h"
#include "core/ban_list.h"
#include "mods/gamemode_manager.h"
#include "net/network_manager.h"
#include "net/player_id.h"
#include "net/relay_server.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace psycoop;
#define REQUIRE(x) do { if (!(x)) { std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {

struct Game final : EngineAdapter {
    std::string level = "CAMA";
    std::string hud;

    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return level; }
    PlayerState read_local_player_state() const override { return {}; }
    SavedProgression read_local_saved_progression() const override { return {}; }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return true; }
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression&) override {}
    void teleport_local_player(const Vec3&) override {}
    void warp_to_level(const std::string& l) override { level = l; }
    void show_hud_message(const std::string& text) override { hud += text + "\n"; }
    bool execute_game_lua(const std::string&) override { return true; }
    bool is_lua_ready() const override { return true; }
};

std::filesystem::path folder() { return std::filesystem::temp_directory_path() / "brain_tumbler_test_bans"; }

// One copy of the game. The same `key` is the same installation.
struct Player {
    CoopNetworkManager net;
    Game game;
    GameModeManager modes;
    explicit Player(const std::string& key) {
        net.set_lan_broadcast_enabled(false);
        net.set_player_key_file(folder() / (key + ".key"));
    }
    ~Player() { net.stop(); }
    bool command(const std::string& text) { return modes.handle_chat_command(net, &game, text); }
};

struct Online {
    RelayServer relay;
    std::vector<Player*> players;
    Online() {
        REQUIRE(relay.start(0));
        relay.set_relay_rate_limit(100000);
        relay.set_control_rate_limit(10000);
    }
    template <typename Done>
    bool until(Done done, int limit = 2000) {
        for (int i = 0; i < limit; ++i) {
            if (done()) return true;
            relay.poll_once();
            for (Player* p : players) if (p->net.role() != NetworkRole::Disconnected) p->net.tick(p->game, 0.04f);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return done();
    }
    void run(int ticks) { until([] { return false; }, ticks); }
    void host(Player& p, const std::string& room) {
        p.net.configure_relay("127.0.0.1", relay.local_port(), room);
        REQUIRE(p.net.start_host(0, "Host"));
        players.push_back(&p);
        run(5);
    }
    // Empty when they got in, or why not
    std::string join(Player& p, const std::string& room, const std::string& name) {
        if (std::find(players.begin(), players.end(), &p) == players.end()) players.push_back(&p);
        REQUIRE(p.net.start_client_via_relay("127.0.0.1", relay.local_port(), room, name));
        REQUIRE(until([&] { return p.net.is_connected() || p.net.role() == NetworkRole::Disconnected; }));
        return p.net.is_connected() ? "" : p.net.last_disconnect_reason();
    }
};

const std::string kBanned = "Banned from this lobby";

void test_ids() {
    const RoomKey camp = new_room_key(), asylum = new_room_key();
    REQUIRE(camp.valid() && camp.open != asylum.open);
    REQUIRE(read_room_key(camp.secret).open == camp.open);
    REQUIRE(!read_room_key("").valid() && !read_room_key(camp.secret + "0").valid() && !read_room_key(std::string(128, 'g')).valid());

    // A host can't pass off another room's key as its own
    REQUIRE(check_room(camp.open, sign_room(camp, "host"), "host"));
    REQUIRE(!check_room(camp.open, sign_room(camp, "host"), "other host"));
    REQUIRE(!check_room(camp.open, sign_room(asylum, "host"), "host"));
    REQUIRE(!check_room("", "", "host") && !check_room(camp.open, sign_room(camp, ""), ""));

    const std::string lili = new_player_secret(), bobby = new_player_secret();
    REQUIRE(valid_player_secret(lili) && lili != bobby && !valid_player_secret("") && !valid_player_secret(lili + "00"));
    const PlayerProof proof = prove_player(lili, camp.open, "host", "challenge");
    const std::string id = check_player(proof, camp.open, "host", "challenge");
    REQUIRE(id.size() == kPlayerIdSize);
    REQUIRE(check_player(prove_player(lili, camp.open, "next host", "another"), camp.open, "next host", "another") == id);
    REQUIRE(check_player(prove_player(bobby, camp.open, "host", "challenge"), camp.open, "host", "challenge") != id);
    REQUIRE(check_player(prove_player(lili, asylum.open, "host", "challenge"), asylum.open, "host", "challenge") != id);

    // A copy is worth nothing anywhere else, and neither is a key without its signature
    REQUIRE(check_player(proof, camp.open, "host", "another").empty());
    REQUIRE(check_player(proof, camp.open, "next host", "challenge").empty());
    REQUIRE(check_player(proof, asylum.open, "host", "challenge").empty());
    REQUIRE(check_player({proof.key, ""}, camp.open, "host", "challenge").empty());
    REQUIRE(check_player({proof.key, prove_player(bobby, camp.open, "host", "challenge").signature}, camp.open, "host", "challenge").empty());
    std::string upper = proof.key;
    for (char& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    REQUIRE(upper == proof.key || check_player({upper, proof.signature}, camp.open, "host", "challenge").empty());
}

void test_list() {
    BanList bans;
    bans.add({"aa", "Lili Zanotto", ""});
    bans.add({"", "Bobby", "192.168.1.5"});
    bans.add({"", "", ""});
    REQUIRE(bans.size() == 2);
    REQUIRE(bans.has("aa", "Anyone", "") && bans.has("", "lili zanotto", "") && !bans.has("bb", "Dogen", ""));
    // On a LAN a name isn't enough
    REQUIRE(bans.has("", "Dogen", "192.168.1.5") && !bans.has("", "Bobby", "192.168.1.6") && bans.has("aa", "Dogen", "192.168.1.6"));
    bans.add({"aa", "Lili", ""});
    REQUIRE(bans.size() == 2);   // the same player

    BanList copy;
    std::istringstream in(bans.text());
    for (std::string line; std::getline(in, line);) copy.add(*BanList::read_line(line));
    REQUIRE(copy.text() == bans.text() && copy.size() == 2);
    REQUIRE(!BanList::read_line("") && !BanList::read_line("room aa bb") && !BanList::read_line("ban aa"));
    REQUIRE(copy.remove("LILI") == 1 && copy.remove("Lili") == 0 && copy.size() == 1);
    for (std::size_t i = 0; i < BanList::kMax + 5; ++i) copy.add({std::to_string(i), "x", ""});
    REQUIRE(copy.size() == BanList::kMax && !copy.has("4", "", "1.1.1.1") && copy.has("5", "", "1.1.1.1"));
}

void test_new_name() {
    Online net;
    Player host("host"), other_host("other"), bobby("bobby"), lili("lili");
    net.host(host, "CAMP-1");
    net.host(other_host, "CAMP-2");
    REQUIRE(net.join(bobby, "CAMP-2", "Bobby").empty());
    const std::string elsewhere = other_host.net.player_id(1);
    bobby.net.stop();
    REQUIRE(net.join(bobby, "CAMP-1", "Bobby").empty());
    const std::string id = host.net.player_id(1);
    REQUIRE(id.size() == kPlayerIdSize && elsewhere.size() == kPlayerIdSize && id != elsewhere);

    REQUIRE(host.net.kick_player("Bobby", "", host.game, true));
    REQUIRE(host.net.player_id(1).empty());
    REQUIRE(net.until([&] { return bobby.net.role() == NetworkRole::Disconnected; }));
    REQUIRE(net.join(bobby, "CAMP-1", "Somebody Else") == kBanned);
    REQUIRE(net.join(lili, "CAMP-1", "Lili").empty());
    REQUIRE(net.join(bobby, "CAMP-2", "Bobby").empty());   // it's only for that room
    bobby.net.stop();
    {   // The same installation, started again
        Player again("bobby");
        REQUIRE(net.join(again, "CAMP-1", "Third Name") == kBanned);
        net.players.pop_back();
    }

    host.game.hud.clear();
    REQUIRE(host.command("/banlist") && host.game.hud.find("Banned: Bobby.") != std::string::npos);
    REQUIRE(host.command("/unban Nobody Here") && host.net.ban_count() == 1);
    REQUIRE(host.command("/unban bobby") && host.net.ban_count() == 0);
    REQUIRE(net.join(bobby, "CAMP-1", "Bobby").empty());
    // Guests can't see or change them
    lili.game.hud.clear();
    REQUIRE(lili.command("/banlist") && lili.game.hud.find("Only the Host") != std::string::npos);
    // A round trip with an empty one
    host.game.hud.clear();
    REQUIRE(host.command("/banlist") && host.game.hud.find("Nobody is banned") != std::string::npos);
}

void test_server_restart() {
    const auto file = folder() / "server-bans.txt";
    std::filesystem::remove(file);
    Online net;
    Player bobby("bobby"), lili("lili");
    std::string id;
    const auto serve = [&](auto check) {
        Player server("server");
        server.net.set_dedicated_server(true);
        server.net.set_server_bans_file(file);
        net.host(server, "SERVER");
        check(server);
        net.players.erase(std::find(net.players.begin(), net.players.end(), &server));
        bobby.net.stop();
        lili.net.stop();
        server.net.stop();
        net.run(5);
    };
    serve([&](Player& server) {
        REQUIRE(std::filesystem::exists(file) && server.net.ban_count() == 0);
        REQUIRE(net.join(bobby, "SERVER", "Bobby").empty());
        id = server.net.player_id(1);
        REQUIRE(server.net.kick_player("Bobby", "", server.game, true));
        REQUIRE(net.until([&] { return bobby.net.role() == NetworkRole::Disconnected; }));
    });
#if !defined(_WIN32)
    REQUIRE((std::filesystem::status(file).permissions() & std::filesystem::perms::others_all) == std::filesystem::perms::none);
    REQUIRE((std::filesystem::status(folder() / "bobby.key").permissions() & std::filesystem::perms::group_all) == std::filesystem::perms::none);
#endif
    serve([&](Player& server) {
        REQUIRE(server.net.ban_count() == 1 && server.net.bans()[0].id == id);
        REQUIRE(net.join(bobby, "SERVER", "Another Name") == kBanned);
        REQUIRE(net.join(lili, "SERVER", "Lili").empty());
        // A ban that another server on this computer added meanwhile isn't lost
        std::ofstream(file, std::ios::app) << "ban - - Added Elsewhere\r\n";
        REQUIRE(server.command("/unban Bobby"));
        REQUIRE(server.net.ban_count() == 1 && server.net.bans()[0].name == "Added Elsewhere");
    });
    serve([&](Player& server) {
        REQUIRE(server.net.ban_count() == 1);
        REQUIRE(net.join(bobby, "SERVER", "Bobby").empty());
        REQUIRE(server.net.player_id(1) == id);
        REQUIRE(server.command("/unban"));
    });
    serve([&](Player& server) { REQUIRE(server.net.ban_count() == 0); });

    // A game that isn't a dedicated server keeps none
    Player host("host");
    host.net.set_server_bans_file(folder() / "unused.txt");
    net.host(host, "HOME");
    REQUIRE(net.join(bobby, "HOME", "Bobby").empty() && host.net.player_id(1) != id);
    REQUIRE(host.net.kick_player("Bobby", "", host.game, true) && !std::filesystem::exists(folder() / "unused.txt"));
}

void test_next_host() {
    Online net;
    Player host("host"), lili("lili"), dogen("dogen"), bobby("bobby");
    host.net.configure_host_migration(true);
    net.host(host, "MOVES");
    REQUIRE(net.join(lili, "MOVES", "Lili").empty());
    REQUIRE(net.join(dogen, "MOVES", "Dogen").empty());
    REQUIRE(net.join(bobby, "MOVES", "Bobby").empty());
    REQUIRE(host.net.kick_player("Bobby", "", host.game, true));
    REQUIRE(net.until([&] { return bobby.net.role() == NetworkRole::Disconnected; }));
    net.run(40);
    const std::string dogens_id = host.net.player_id(2);

    host.net.leave_multiplayer(host.game);
    REQUIRE(net.until([&] { return lili.net.role() == NetworkRole::Host && dogen.net.is_connected(); }));
    REQUIRE(lili.net.ban_count() == 1 && lili.net.bans()[0].name == "Bobby" && lili.net.bans()[0].address.empty());
    REQUIRE(lili.net.player_id(1) == dogens_id);
    REQUIRE(net.join(bobby, "MOVES", "New Name") == kBanned);

    // And on to the one after that
    net.run(40);
    lili.net.leave_multiplayer(lili.game);
    REQUIRE(net.until([&] { return dogen.net.role() == NetworkRole::Host; }));
    net.run(20);
    REQUIRE(dogen.net.ban_count() == 1);
    REQUIRE(net.join(bobby, "MOVES", "Newer Name") == kBanned);
}

// The room keeps its key with a new host, so IDs stay the same also when nobody was banned before
void test_next_host_without_bans() {
    Online net;
    Player host("host"), lili("lili"), dogen("dogen");
    host.net.configure_host_migration(true);
    net.host(host, "CLEAN");
    REQUIRE(net.join(lili, "CLEAN", "Lili").empty());
    REQUIRE(net.join(dogen, "CLEAN", "Dogen").empty());
    net.run(40);
    const std::string dogens_id = host.net.player_id(2);
    host.net.leave_multiplayer(host.game);
    REQUIRE(net.until([&] { return lili.net.role() == NetworkRole::Host && dogen.net.is_connected(); }));
    REQUIRE(lili.net.ban_count() == 0 && lili.net.player_id(1) == dogens_id);
}

// A key file that was damaged is replaced, and one that can't be made doesn't keep anyone from playing
void test_key_file() {
    std::ofstream(folder() / "damaged.key") << "not a key\n";
    std::ofstream(folder() / "in the way") << "a file, not a folder\n";
    Online net;
    Player host("host"), damaged("damaged"), nowhere("in the way/nowhere");
    net.host(host, "KEYS");
    REQUIRE(net.join(damaged, "KEYS", "Damaged").empty() && net.join(nowhere, "KEYS", "Nowhere").empty());
    REQUIRE(!host.net.player_id(1).empty() && !host.net.player_id(2).empty());
    const auto text = read_small_file(folder() / "damaged.key");
    REQUIRE(text && valid_player_secret(text->substr(0, 64)));
}

} // namespace

int main() {
    std::filesystem::remove_all(folder());
    std::filesystem::create_directories(folder());
    test_ids();
    test_list();
    test_new_name();
    test_server_restart();
    test_next_host();
    test_next_host_without_bans();
    test_key_file();
    std::filesystem::remove_all(folder());
    std::puts("bans ok");
}
