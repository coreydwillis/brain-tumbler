#include "adapter/engine_adapter.h"
#include "core/config.h"
#include "core/server_console.h"
#include "adapter/lua_bridge_script.h"
#include "mods/gamemode_manager.h"
#include "net/network_manager.h"

#include <cassert>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <unordered_map>

namespace {

using namespace psycoop;

class MockEngineAdapter final : public EngineAdapter {
public:
    std::string level_code = "CASA";
    int warps = 0;
    PlayerState local_state{};
    SavedProgression applied_saved{};
    std::unordered_map<std::uint8_t, PlayerState> puppets;

    bool initialize() override { return true; }
    void shutdown() override {}

    std::string get_current_level_code() const override { return level_code; }
    PlayerState read_local_player_state() const override { return local_state; }

    bool ensure_remote_puppet(std::uint8_t global_index, CharacterId character) override {
        puppets[global_index].character = character;
        return true;
    }

    void update_remote_puppet(std::uint8_t global_index, const PlayerState& state) override {
        puppets[global_index] = state;
    }

    void despawn_remote_puppet(std::uint8_t global_index) override {
        puppets.erase(global_index);
    }

    void apply_saved_progression(const SavedProgression& progression) override {
        applied_saved = progression;
    }

    bool execute_game_lua(const std::string& /*lua_chunk*/) override { return true; }
    void warp_to_level(const std::string& /*level*/) override { ++warps; }

    std::vector<std::string> pending_collects;
    SavedProgression local_progress{};
    std::vector<std::string> drain_local_collected_entities() override {
        auto out = pending_collects;
        pending_collects.clear();
        return out;
    }
    SavedProgression read_local_saved_progression() const override { return local_progress; }
};

void step(CoopNetworkManager& host, MockEngineAdapter& host_ad,
          CoopNetworkManager& c1, MockEngineAdapter& c1_ad, int frames = 15) {
    for (int i = 0; i < frames; ++i) {
        host.tick(host_ad, 0.04f);
        c1.tick(c1_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

void test_console_parsing() {
    const auto cmds = ServerConsole::parse_commands("  /mode lava \r\n\n\thello\x01 all\n/kick Bob   \n");
    assert(cmds.size() == 3);
    assert(cmds[0] == "/mode lava");
    assert(cmds[1] == "hello all");
    assert(cmds[2] == "/kick Bob");
    const auto longline = ServerConsole::parse_commands(std::string(1000, 'a'));
    assert(longline.size() == 1 && longline[0].size() == ServerConsole::kMaxLineBytes);
    assert(ServerConsole::json_escape("a\"b\\c\n") == "a\\\"b\\\\c");
}

void test_console_spool(const std::filesystem::path& dir) {
    std::filesystem::create_directories(dir);
    ServerConsole console;
    console.configure(dir.string());
    assert(console.enabled());
    { std::ofstream(dir / "0002.cmd") << "/mode tag\n"; }
    { std::ofstream(dir / "0001.cmd") << "/playlist on\nhi everyone\n"; }
    { std::ofstream(dir / "notes.txt") << "/kick everyone\n"; }
    { std::ofstream(dir / "0003.cmd") << std::string(ServerConsole::kMaxFileBytes + 10, 'x'); }
    std::error_code ec;
    std::filesystem::create_symlink(dir / "notes.txt", dir / "0000.cmd", ec);
    const auto cmds = console.take_pending();
    assert(cmds.size() == 3);
    assert(cmds[0] == "/playlist on" && cmds[1] == "hi everyone" && cmds[2] == "/mode tag");
    assert(!std::filesystem::exists(dir / "0001.cmd") && !std::filesystem::exists(dir / "0003.cmd"));
    assert(std::filesystem::exists(dir / "notes.txt"));      // not a .cmd file: left alone
    assert(console.take_pending().empty());   // a symlinked .cmd is never read
    ServerConsole off;
    assert(!off.enabled() && off.take_pending().empty());
}

// server.ini, which the Windows and macOS starters point the game at with --server
void test_server_file() {
    const auto dir = std::filesystem::temp_directory_path() / "psycoop_server_file_test";
    std::filesystem::remove_all(dir);
    const auto file = dir / "server.ini";

    // A missing file is written, and the server starts with what's in it
    CoopConfig first;
    apply_server_file(first, file);
    assert(std::filesystem::exists(file));
    assert(first.mode == "host" && first.dedicated_server && first.dedicated_host);
    assert(first.server_name == "Brain Tumbler Dedicated Server" && first.player_name == "Server");
    assert(first.gamemode == "freeroam" && first.public_listing && first.port == 27777);
    assert(first.relay_host + ":" + std::to_string(first.relay_port) == PSYNET_DEFAULT_SERVER);
    assert(first.room_code.size() >= 12 && first.room_code.rfind("PSY-", 0) != 0);

    // The code it made is kept, so invites still work after a restart
    CoopConfig again;
    apply_server_file(again, file);
    assert(again.room_code == first.room_code);

    std::ofstream(file, std::ios::trunc) << "\xEF\xBB\xBF; a comment\r\n[Server]\r\nName = Camp = Fun\r\npassword = a;b\r\n"
        "gamemode = hot_potato\r\npublic = no\r\nport = 99999\r\ndirectory = example.org\r\nroom_code = MY CAMP-1\r\nstart_level =\r\n"
        "[rules]\r\nfriendly_fire = true\r\nmodeset_brain_goal = 5\r\nmode = client\r\ndedicated_server = no\r\nroom_code = OTHER\r\n";
    CoopConfig set;
    set.join_invite = "ROOM@example.org";
    apply_server_file(set, file);
    assert(set.server_name == "Camp = Fun" && set.lobby_password == "a;b" && set.gamemode == "hot_potato" && !set.public_listing);
    assert(set.port == 27777 && set.start_level == "CAMA" && set.join_invite.empty());
    assert(set.relay_host == "example.org" && set.relay_port == 27779 && set.room_code == "MYCAMP-1");
    assert(set.friendly_fire && set.mode_settings.at("brain_goal") == 5.0f);
    assert(set.mode == "host" && set.dedicated_server);

    // No directory means LAN and direct IP only
    std::ofstream(file, std::ios::trunc) << "[server]\ndirectory =\nroom_code = ABCD\n";
    CoopConfig lan;
    apply_server_file(lan, file);
    assert(lan.relay_host.empty() && lan.room_code.empty());
    std::filesystem::remove_all(dir);
}

// Exercise the history integration through a connected client without changing the
// other mode fixtures. Network setup is confined to the existing CI test suite.
void test_local_history_client(const std::filesystem::path& path) {
    MockEngineAdapter host_ad, client_ad;
    CoopNetworkManager host, client;
    host.set_dedicated_server(true);
    assert(host.start_host(0, "HistoryServer"));
    assert(client.start_client("127.0.0.1", host.local_port(), "HistoryClient"));
    for (int i = 0; i < 200 && !client.local_gameplay_ready(); ++i) step(host, host_ad, client, client_ad, 1);
    assert(client.is_connected() && client.local_gameplay_ready());
    const auto slot = client.local_global_index();
    assert(slot != 0 && client.session().network_players()[slot].connected);

    { std::ofstream out(path); out << "E 1\n"; }
    GameModeManager modes;
    modes.set_local_history_file(path);
    assert(modes.local_history_enabled());
    auto& globals = client.session().global_sync_table();
    globals.set("gamemode", std::string("mental_race"));
    globals.set("roundNumber", std::int64_t(1));
    globals.set("roundState", static_cast<std::int64_t>(RoundState::Active));
    client_ad.local_state.in_cutscene = true;
    modes.tick(client, 1.0f, &client_ad);
    client_ad.local_state.in_cutscene = false;
    modes.tick(client, 1.0f, &client_ad);
    client_ad.local_state.position.x += 10;
    modes.tick(client, 1.0f, &client_ad);
    for (int i = 0; i < 65; ++i) modes.tick(client, 1.0f, &client_ad);
    globals.set("roundState", static_cast<std::int64_t>(RoundState::Ended));
    globals.set("winnerSlots", std::string());
    modes.tick(client, 1.0f, &client_ad);
    globals.set("winnerSlots", "," + std::to_string(slot) + ",");
    modes.tick(client, 1.0f, &client_ad);
    modes.tick(client, 1.0f, &client_ad);
    client.stop();
    modes.tick(client, 1.0f, &client_ad);
    host.stop();

    LocalPlayHistory saved;
    saved.configure(path);
    const auto totals = saved.totals("mental_race");
    assert(totals.seconds == 61 && totals.rounds == 1 && totals.wins == 1);
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

} // namespace

int main() {
    test_server_file();
    using namespace psycoop;
    test_console_parsing();
    const auto tmp = std::filesystem::temp_directory_path() /
        ("psycoop_console_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    test_console_spool(tmp);
    test_local_history_client(tmp / "history.txt");

    MockEngineAdapter host_ad;
    MockEngineAdapter c1_ad;
    host_ad.level_code = "CASA";
    host_ad.local_state.position = Vec3{10.0f, 0.0f, 5.0f};
    c1_ad.level_code = "CASA";
    c1_ad.local_state.position = Vec3{20.0f, 1.0f, -5.0f};

    CoopNetworkManager host;
    CoopNetworkManager c1;
    host.set_dedicated_server(true);
    assert(!host.dedicated_server());   // only counts once it is the host
    assert(host.start_host(0, "Server"));
    assert(host.dedicated_server());
    assert(c1.start_client("127.0.0.1", host.local_port(), "ClientLili"));
    step(host, host_ad, c1, c1_ad);
    assert(c1.is_connected());

    // The server isn't drawn anywhere and reports no level
    assert(c1_ad.puppets.find(0) == c1_ad.puppets.end());
    assert(!c1.has_player_state(0));
    assert(c1.session().network_players()[0].connected);
    assert(c1.session().network_players()[0].level_code.empty());
    assert(host.session().network_players()[0].level_code.empty());
    // ...so the player is the area host for the level, on both machines
    const auto me = c1.local_global_index();
    assert(c1.session().network_players()[me].is_area_host);
    assert(host.session().network_players()[me].is_area_host);
    assert(!host.session().network_players()[0].is_area_host);
    // The server's own idle character can't collect or unlock anything for the players
    host_ad.pending_collects.push_back("Arrowhead_Bundle_7");
    host_ad.local_progress.arrowheads = 500;
    host_ad.local_progress.psi_rank = 40;
    step(host, host_ad, c1, c1_ad, 20);
    assert(host_ad.pending_collects.empty());   // drained...
    assert(host.saved_progression().arrowheads == 0 && host.saved_progression().psi_rank < 40);   // ...and dropped
    assert(c1.saved_progression().arrowheads == 0);
    assert(host.entity_store().list_all_collected().empty());

    // Clients know it's a server too, so their lists and joins leave it out
    assert(c1.server_is_dedicated() && host.server_is_dedicated());
    assert(!c1.is_mode_player(0) && c1.is_mode_player(me));
    assert(c1.anchor_level() == "CASA" && host.anchor_level() == "CASA");
    assert(host.anchor_slot() == me);
    // A first joiner learns the level the server runs (its slot's own level stays empty)
    {
        auto sl = c1.session().global_sync_table().get("serverLevel");
        assert(sl && std::holds_alternative<std::string>(*sl) && std::get<std::string>(*sl) == "CASA");
    }
    // The server still sees the player (it is the authority)
    assert(host_ad.puppets.size() == 1);

    // Console: commands run as the host, plain text goes out as chat
    GameModeManager gm;
    ServerConsole console;
    console.configure(tmp.string());
    { std::ofstream(tmp / "0001.cmd") << "Welcome to the camp!\n/notacommand\n"; }
    for (int i = 0; i < 4; ++i) {
        console.tick(0.6f, host, gm, host_ad);
        step(host, host_ad, c1, c1_ad, 5);
    }
    assert(!c1.chat_log().empty() && c1.chat_log().back().text == "Welcome to the camp!");
    console.tick(5.0f, host, gm, host_ad);
    std::string status;
    {
        std::ifstream in(tmp / "status.json");
        status.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    assert(status.find("\"players\":1") != std::string::npos);
    assert(status.find("\"max_players\":15") != std::string::npos);
    assert(status.find("\"names\":[\"ClientLili\"]") != std::string::npos);
    // No invite until PsyNet confirms the room (test_discord_presence checks the invite itself)
    assert(status.find("\"invite\":\"\"") != std::string::npos);

    // Modes: the server is never picked, and rounds centre on the players' level
    MockEngineAdapter c2_ad;
    c2_ad.level_code = "CASA";
    c2_ad.local_state.position = Vec3{40.0f, 0.0f, 0.0f};
    CoopNetworkManager c2;
    assert(c2.start_client("127.0.0.1", host.local_port(), "ClientSasha"));
    for (int i = 0; i < 15; ++i) {
        host.tick(host_ad, 0.04f);
        c1.tick(c1_ad, 0.04f);
        c2.tick(c2_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    assert(c2.is_connected());
    auto seeker = [&](std::uint8_t idx) {
        auto v = host.session().player_sync_table(idx).get("isSeeker");
        return v && std::holds_alternative<bool>(*v) && std::get<bool>(*v);
    };
    // Nobody can press start on a server, so rounds start by themselves with two players (the server doesn't count)
    {
        gm.set_mode(host, GameMode::FreezeTag);
        gm.tick(host, 0.1f, &host_ad);
        gm.tick(host, 9.0f, &host_ad);
        assert(gm.round_state(host) == RoundState::Waiting);
        gm.tick(host, 1.1f, &host_ad);
        assert(gm.current_mode(host) == GameMode::FreezeTag && gm.round_state(host) == RoundState::Active);
        assert(!seeker(0));
    }
    for (int round = 0; round < 12; ++round) {
        if (round % 3 == 0) gm.start_freeze_tag(host, &host_ad, "", 60.0f);
        else if (round % 3 == 1) gm.start_hot_potato(host, &host_ad, "", 15.0f);
        else gm.start_hide_and_seek(host, &host_ad, "CASA", 5.0f, 60.0f);
        assert(!seeker(0));
        const int seekers = (seeker(c1.local_global_index()) ? 1 : 0) + (seeker(c2.local_global_index()) ? 1 : 0);
        assert(seekers == 1);
        auto arena = host.session().global_sync_table().get("arenaLevel");
        if (round % 3 == 0 && arena && std::holds_alternative<std::string>(*arena)) {
            assert(std::get<std::string>(*arena) == "CASA");   // the players' level, not the server's empty one
        }
    }

    // The server isn't sent to the arena
    host_ad.warps = 0;
    gm.start_freeze_tag(host, &host_ad, "BBA1", 60.0f);
    assert(host_ad.warps == 0);

    // A player in a menu never becomes the arena; the next player in a real level does
    c1_ad.level_code = "STMU";
    for (int i = 0; i < 15; ++i) {
        host.tick(host_ad, 0.04f);
        c1.tick(c1_ad, 0.04f);
        c2.tick(c2_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    assert(host.anchor_level() == "CASA");

    // The server isn't one of a round's original players: when only one of them is left,
    // a player who joined late is taken in instead of waiting for a round that can't go on.
    c1_ad.level_code = "CASA";
    MockEngineAdapter c3_ad;
    c3_ad.level_code = "CASA";
    c3_ad.local_state.position = Vec3{-900.0f, 0.0f, 0.0f};
    CoopNetworkManager c3;
    auto run = [&](int n, bool with_c2, bool with_c3) {
        for (int i = 0; i < n; ++i) {
            host.tick(host_ad, 0.04f);
            c1.tick(c1_ad, 0.04f);
            if (with_c2) c2.tick(c2_ad, 0.04f);
            if (with_c3) c3.tick(c3_ad, 0.04f);
            gm.tick(host, 0.04f, &host_ad);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    };
    gm.stop_round(host, &host_ad);
    run(5, true, false);
    assert(gm.handle_chat_command(host, &host_ad, "/lavastart"));
    assert(gm.current_mode(host) == GameMode::FloorIsLava);
    assert(c3.start_client("127.0.0.1", host.local_port(), "ClientMilla"));
    run(15, true, true);
    assert(c3.is_connected());
    auto caught = [&](std::uint8_t idx) {
        auto v = host.session().player_sync_table(idx).get("isCaught");
        return v && std::holds_alternative<bool>(*v) && std::get<bool>(*v);
    };
    const auto late = c3.local_global_index();
    assert(caught(late));
    c2.stop();
    run(15, false, true);
    assert(gm.round_in_progress(host));
    assert(!caught(late));
    c3.stop();

    // In a menu the server has no level for joiners to load
    host_ad.level_code = "STMU";
    run(5, false, false);
    {
        auto sl = host.session().global_sync_table().get("serverLevel");
        assert(sl && std::holds_alternative<std::string>(*sl) && std::get<std::string>(*sl).empty());
    }

    // With nobody connected, the server is never handed the bomb
    {
        CoopNetworkManager empty;
        GameModeManager egm;
        MockEngineAdapter ead;
        empty.set_dedicated_server(true);
        assert(empty.start_host(0, "Empty"));
        egm.start_hot_potato(empty, &ead, "CASA", 15.0f);
        assert(egm.current_mode(empty) != GameMode::HotPotato);
        assert(!egm.round_in_progress(empty));
        empty.stop();
    }

    host.stop();
    c1.stop();
    c2.stop();
    std::filesystem::remove_all(tmp);
    std::cout << "All test_dedicated_server assertions passed!\n";
    return 0;
}
