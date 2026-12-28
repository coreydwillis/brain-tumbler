// The arrowheads, cards, cores and cobwebs that everyone in a room shares: found, spent, lost on the way,
// and after joining late, loading a level, dropping out, resuming a story or a change of host.
#include "adapter/engine_adapter.h"
#include "core/coop_save_store.h"
#include "net/network_manager.h"
#include "net/serializer.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace psycoop;
#define REQUIRE(x) do { if (!(x)) { std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {

using Count = std::array<std::int32_t, 4>;   // arrowheads, cards, cores, cobwebs

struct Game final : EngineAdapter {
    std::string level = "CAMA";
    PlayerState state{};
    Count has{};
    bool placed = false, has_player = true;

    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return level; }
    PlayerState read_local_player_state() const override { return state; }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return true; }
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression&) override {}
    void warp_to_level(const std::string& l) override { load(l); }
    bool is_lua_ready() const override { return true; }
    bool execute_game_lua(const std::string&) override { return true; }
    Purse read_purse() const override { return {placed ? has : Count{}, placed}; }
    void set_purse(const Count& count, bool add) override {
        placed = has_player;
        if (!placed) return;
        for (std::size_t i = 0; i < has.size(); ++i) has[i] = std::max(0, add ? has[i] + count[i] : count[i]);
    }
    void load(const std::string& l) {   // the scripts start again, and the game brings back its own numbers
        level = l;
        placed = false;
    }
};

struct Player {
    Game game;
    CoopNetworkManager net;
    Player() {
        net.set_lan_broadcast_enabled(false);
        net.configure_coop_options(false, true, "");   // everyone goes where they like
        net.configure_world_entry(true, true, "CAMA");
        game.state.health = 10;
    }
    ~Player() { net.stop(); }
    std::int32_t arrowheads() const { return game.has[0]; }
};

using Players = std::vector<Player*>;

void run(const Players& players, int ticks) {
    for (int i = 0; i < ticks; ++i) {
        for (auto* p : players) p->net.tick(p->game, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

// Packets can take a while on a busy machine
template <typename Done>
bool wait_for(const Players& players, Done done) {
    for (int i = 0; i < 3000 && !done(); ++i) run(players, 1);
    return done();
}

bool settles_at(const Players& players, const Count& count) {
    const auto same = [&] {
        for (auto* p : players) if (p->game.has != count) return false;
        return true;
    };
    if (!wait_for(players, same)) return false;
    run(players, 80);   // and stays there
    return same();
}

void join(Player& guest, Player& host, const Players& everyone, const char* name) {
    REQUIRE(guest.net.start_client("127.0.0.1", host.net.local_port(), name));
    REQUIRE(wait_for(everyone, [&] { return guest.net.is_connected(); }));
}

void test_found_and_spent() {
    Player host, guest, late;
    host.game.has = {850, 2, 1, 0};
    REQUIRE(host.net.start_host(0, "Raz"));
    const Players two{&host, &guest};
    guest.game.has = {77, 7, 7, 7};   // from before they joined
    join(guest, host, two, "Lili");
    REQUIRE(settles_at(two, {850, 2, 1, 0}));

    host.game.has[0] -= 800;
    REQUIRE(settles_at(two, {50, 2, 1, 0}));
    guest.game.has[1] += 1;
    REQUIRE(settles_at(two, {50, 3, 1, 0}));

    // Different finds at the same moment both count, and so does a purchase during one
    host.game.has[0] += 25;
    guest.game.has[0] += 10;
    guest.game.has[3] += 2;
    REQUIRE(settles_at(two, {85, 3, 1, 2}));
    host.game.has[0] += 5;
    guest.game.has[0] -= 40;
    REQUIRE(settles_at(two, {50, 3, 1, 2}));

    // Together they spend more than there is
    host.game.has[0] -= 40;
    guest.game.has[0] -= 40;
    REQUIRE(settles_at(two, {0, 3, 1, 2}));
    guest.game.has[0] += 9;
    REQUIRE(settles_at(two, {9, 3, 1, 2}));

    // In another level, where the game starts with older numbers
    guest.game.load("CAJA");
    guest.game.has = {850, 2, 1, 0};
    REQUIRE(settles_at(two, {9, 3, 1, 2}));
    guest.game.load("CARE");
    guest.game.has_player = false;   // the player comes later
    guest.game.has = {};
    run(two, 60);
    guest.game.has_player = true;
    REQUIRE(settles_at(two, {9, 3, 1, 2}));

    const Players all{&host, &guest, &late};
    join(late, host, all, "Dogen");
    REQUIRE(settles_at(all, {9, 3, 1, 2}));
    late.game.has[2] -= 1;
    REQUIRE(settles_at(all, {9, 3, 0, 2}));
}

void test_dropping_out() {
    Player host, guest;
    host.game.has = {100, 0, 0, 0};
    REQUIRE(host.net.start_host(0, "Raz"));
    const Players two{&host, &guest};
    join(guest, host, two, "Lili");
    REQUIRE(settles_at(two, {100, 0, 0, 0}));

    // The host counts this, but the guest is gone before the answer comes
    guest.game.has[0] += 7;
    run({&guest}, 10);
    REQUIRE(wait_for({&host}, [&] { return host.arrowheads() == 107; }));
    run({&host}, 250);
    REQUIRE(!host.net.session().network_players()[1].connected);
    host.game.has[0] -= 50;

    // While they're away they buy something, and go to another level
    run({&guest}, 1);
    guest.game.has[0] -= 20;
    run({&guest}, 5);
    guest.game.load("CAJA");
    REQUIRE(wait_for(two, [&] { return guest.net.is_connected() && host.net.session().network_players()[1].connected; }));
    REQUIRE(settles_at(two, {37, 0, 0, 0}));

    // Leaving and joining again by hand starts a new count
    guest.net.stop();
    guest.game.has = {500, 0, 0, 0};
    guest.game.load("CAMA");
    join(guest, host, two, "Lili");
    REQUIRE(settles_at(two, {37, 0, 0, 0}));
    guest.game.has[0] -= 7;
    REQUIRE(settles_at(two, {30, 0, 0, 0}));
}

void test_new_host() {
    auto host = std::make_unique<Player>();
    Player next, guest;
    host->net.configure_host_migration(true);
    host->game.has = {60, 0, 0, 0};
    REQUIRE(host->net.start_host(0, "Raz"));
    const Players all{host.get(), &next, &guest};
    join(next, *host, {host.get(), &next}, "Lili");
    join(guest, *host, all, "Dogen");
    REQUIRE(settles_at(all, {60, 0, 0, 0}));
    guest.game.has[0] += 30;   // counted once by the last host, and not again by the next
    REQUIRE(settles_at(all, {90, 0, 0, 0}));

    // Both spend as the host goes, so it never hears of it
    next.game.has[0] -= 20;
    guest.game.has[0] -= 5;
    host->net.leave_multiplayer(host->game);
    const Players left{&next, &guest};
    REQUIRE(wait_for(left, [&] { return next.net.role() == NetworkRole::Host && guest.net.is_connected() &&
                                        next.net.session().network_players()[1].connected; }));
    REQUIRE(settles_at(left, {65, 0, 0, 0}));
}

void test_resume() {
    const auto dir = std::filesystem::temp_directory_path() / 
                     ("brain_tumbler_test_purse_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::remove_all(dir);
    const std::string slot = CoopSaveStore::kSlots[0];
    {
        Player host;
        host.net.configure_coop_options(false, true, slot, dir);
        host.game.has = {850, 9, 1, 0};
        REQUIRE(host.net.start_host(0, "Raz"));
        run({&host}, 60);
        host.game.has[0] -= 800;
        run({&host}, 200);
        CoopSaveData data;   // within seconds, not only at the end
        REQUIRE(CoopSaveStore::load(dir, slot, data) && data.progression.arrowheads == 50 && data.progression.psi_cards == 9);
    }
    Player host, guest;
    host.net.configure_coop_options(false, true, slot, dir);
    host.game.has = {850, 0, 0, 0};
    REQUIRE(host.net.start_host(0, "Raz"));
    const Players two{&host, &guest};
    join(guest, host, two, "Lili");
    REQUIRE(settles_at(two, {50, 9, 1, 0}));
    std::filesystem::remove_all(dir);
}

// The host remembers what 64 players found and spent. Its own part is never the one it forgets.
void test_many_come_and_go() {
    Player host;
    REQUIRE(host.net.start_host(0, "Raz"));
    REQUIRE(settles_at({&host}, {0, 0, 0, 0}));
    host.game.has[0] += 500;
    REQUIRE(settles_at({&host}, {500, 0, 0, 0}));
    for (int i = 1; i <= 66; ++i) {
        Player guest;
        const Players two{&host, &guest};
        join(guest, host, two, "Lili");
        REQUIRE(wait_for(two, [&] { return guest.arrowheads() == host.arrowheads(); }));
        guest.game.has[1] += 1;
        REQUIRE(wait_for(two, [&] { return host.game.has[1] == i; }));
        guest.net.stop();
        REQUIRE(wait_for({&host}, [&] { return !host.net.session().network_players()[1].connected; }));
        REQUIRE(host.arrowheads() == 500);
    }
}

void test_dedicated_server() {
    Player server, one, two;
    server.net.set_dedicated_server(true);
    server.game.has = {400, 0, 0, 0};
    REQUIRE(server.net.start_host(0, "Server"));
    const Players all{&server, &one, &two};
    join(one, server, {&server, &one}, "Raz");
    join(two, server, all, "Lili");
    run(all, 60);
    REQUIRE(one.game.placed && one.arrowheads() == 0 && two.game.placed && two.arrowheads() == 0);
    one.game.has[0] += 12;
    REQUIRE(wait_for(all, [&] { return two.arrowheads() == 12; }));
    two.game.has[0] -= 2;
    REQUIRE(wait_for(all, [&] { return one.arrowheads() == 10; }));
    REQUIRE(server.game.has[0] == 400 && server.net.saved_progression().arrowheads == 10);
}

} // namespace

int main() {
    test_found_and_spent();
    test_dropping_out();
    test_new_host();
    test_resume();
    test_many_come_and_go();
    test_dedicated_server();
    std::puts("test_purse passed");
    return 0;
}
