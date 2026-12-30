#include "adapter/engine_adapter.h"
#include "adapter/lua_bridge_script.h"
#include "mods/character_registry.h"
#include "mods/gamemode_manager.h"
#include "mods/world_registry.h"
#include "net/network_manager.h"
#include "net/relay_server.h"
#include "net/udp_transport.h"
#include "ui/ingame_overlay_controller.h"

#include "net/packet.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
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

namespace {

using namespace psycoop;

void send_str(UdpTransport& tx, const Endpoint& to, const std::string& s) {
    tx.send_to(to, std::vector<std::uint8_t>(s.begin(), s.end()));
}

std::string recv_str(UdpTransport& rx, RelayServer& srv) {
    ReceivedDatagram d;
    for (int i = 0; i < 30; ++i) {
        srv.poll_once();
        if (rx.poll_receive(d)) {
            const std::string text(reinterpret_cast<const char*>(d.payload.data()), d.payload.size());
            // A public room is also asked to sign itself. tests/test_public_listing.cpp covers that.
            if (text.rfind("PSYRELAY1|SIGN_ROOM|", 0) != 0) return text;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    return {};
}

// A room as the game registers it
std::string register_msg(const std::string& code, const std::string& fields) {
    return "PSYRELAY1|REGISTER3|" + code + "|" + fields + "|" + std::string(kGameId) + "|" + std::to_string(kProtocolVersion);
}

// Asks for the rooms, answers the challenge and returns the first reply
std::string list_rooms(UdpTransport& tx, const Endpoint& to, RelayServer& srv) {
    const std::string request = "PSYRELAY1|LIST3|" + std::string(kGameId);
    const std::string prefix = "PSYRELAY1|LIST_CHALLENGE|";
    send_str(tx, to, request);
    const std::string challenge = recv_str(tx, srv);
    if (challenge.rfind(prefix, 0) != 0) return challenge;
    send_str(tx, to, request + "|" + challenge.substr(prefix.size()));
    return recv_str(tx, srv);
}

class ExpansionAdapter final : public EngineAdapter {
public:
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
    PlayerState state{};
    Vec3 last_teleport{};
    bool teleported = false;
    float last_yaw = 0.0f;
    CharacterId local_char = CharacterId::Raz;
    std::vector<std::string> hud;
    std::vector<std::string> executed_lua;

    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return level; }
    PlayerState read_local_player_state() const override { return state; }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return true; }
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression&) override {}
    void warp_to_level(const std::string& l) override {
        if (std::exchange(mode_reload_requested, false)) {
            mode_next_level = l;
            mode_next_reads = 1;
        }
        level = l;
    }
    void teleport_local_player(const Vec3& p) override { last_teleport = p; teleported = true; }
    void teleport_beside(const Vec3& p, float yaw, bool taken) override { last_teleport = p; teleported = taken; last_yaw = yaw; }
    bool set_local_character(CharacterId c) override { local_char = c; return true; }
    void show_hud_message(const std::string& m) override { hud.push_back(m); }
    bool execute_game_lua(const std::string& code) override {
        if (code == "__psycoop_fresh_story = 1") mode_reload_requested = true;
        executed_lua.push_back(code);
        return true;
    }
};

} // namespace

int main() {
    using namespace psycoop;

    // 1. Test RelayServer: REGISTER3, LIST3, UNREGISTER, server_label
    RelayServer relay;
    relay.set_server_label("Camp Dedicated Relay");
    PSY_CHECK(relay.start(0));
    const Endpoint relay_ep{"127.0.0.1", relay.local_port()};

    UdpTransport host_sock;
    UdpTransport client_sock;
    PSY_CHECK(host_sock.bind(0));
    PSY_CHECK(client_sock.bind(0));

    send_str(client_sock, relay_ep, "PSYRELAY1|PING|" + std::string(kGameId));
    const std::string pong0 = recv_str(client_sock, relay);
    PSY_CHECK(pong0 == "PSYRELAY1|PONG|0|0|Camp Dedicated Relay");

    const std::string empty_end = list_rooms(client_sock, relay_ep, relay);
    PSY_CHECK(empty_end == "PSYRELAY1|LIST_END|0");

    send_str(host_sock, relay_ep, register_msg("CAMP-42", "1|16|coop|CAMA|RazHost|1|0|Camp"));
    const std::string reg_reply = recv_str(host_sock, relay);
    PSY_CHECK(reg_reply.rfind("PSYRELAY1|REGISTERED|CAMP-42|127.0.0.1|", 0) == 0);
    PSY_CHECK(relay.active_room_count() == 1);

    send_str(client_sock, relay_ep, "PSYRELAY1|PING|" + std::string(kGameId));
    const std::string pong1 = recv_str(client_sock, relay);
    PSY_CHECK(pong1 == "PSYRELAY1|PONG|1|1|Camp Dedicated Relay");

    const std::string lobby_reply = list_rooms(client_sock, relay_ep, relay);
    const std::string list_end = recv_str(client_sock, relay);
    PSY_CHECK(lobby_reply.find("PSYRELAY1|LOBBY|CAMP-42|") == 0);
    PSY_CHECK(lobby_reply.find("|coop|CAMA|RazHost") != std::string::npos);
    PSY_CHECK(list_end == "PSYRELAY1|LIST_END|1");

    // MOTD in PONG / STATS + atomic JSON status snapshot export (#68)
    relay.set_motd("Welcome to \"Whispering Rock\"!");
    send_str(client_sock, relay_ep, "PSYRELAY1|PING|" + std::string(kGameId));
    const std::string pong_motd = recv_str(client_sock, relay);
    PSY_CHECK(pong_motd == "PSYRELAY1|PONG|1|1|Camp Dedicated Relay|Welcome to \"Whispering Rock\"!");
    const std::string status_json = relay.build_status_json();
    PSY_CHECK(status_json.find("\"server_name\": \"Camp Dedicated Relay\"") != std::string::npos);
    PSY_CHECK(status_json.find("\"motd\": \"Welcome to \\\"Whispering Rock\\\"!\"") != std::string::npos);
    PSY_CHECK(status_json.find("\"code\": \"CAMP-42\"") != std::string::npos);
    const std::string tmp_json = "test_relay_status_tmp.json";
    PSY_CHECK(relay.write_status_json_file(tmp_json));
    {
        std::ifstream jin(tmp_json);
        std::string contents((std::istreambuf_iterator<char>(jin)), std::istreambuf_iterator<char>());
        PSY_CHECK(contents.find("\"public_rooms\": 1") != std::string::npos);
    }
    std::remove(tmp_json.c_str());
    relay.set_motd("");

    // Operator STATS health-check response
    send_str(client_sock, relay_ep, "PSYRELAY1|STATS");
    const std::string stats_reply = recv_str(client_sock, relay);
    PSY_CHECK(stats_reply.rfind("PSYRELAY1|STATS|", 0) == 0);
    PSY_CHECK(stats_reply.find("|Camp Dedicated Relay") != std::string::npos);

    send_str(host_sock, relay_ep, "PSYRELAY1|UNREGISTER|CAMP-42");
    for (int i = 0; i < 10; ++i) {
        relay.poll_once();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    PSY_CHECK(relay.active_room_count() == 0);
    relay.stop();

    // 1b. Test per-IP control flood rate limiting on RelayServer
    {
        RelayServer rl_relay;
        rl_relay.set_control_rate_limit(3);
        PSY_CHECK(rl_relay.start(0));
        const Endpoint rl_ep{"127.0.0.1", rl_relay.local_port()};
        UdpTransport probe;
        PSY_CHECK(probe.bind(0));
        bool saw_rate_limit = false;
        for (int k = 0; k < 6; ++k) {
            send_str(probe, rl_ep, "PSYRELAY1|PING|" + std::string(kGameId));
            const std::string rep = recv_str(probe, rl_relay);
            if (rep == "PSYRELAY1|RATE_LIMIT") {
                saw_rate_limit = true;
            }
        }
        PSY_CHECK(saw_rate_limit);
        PSY_CHECK(rl_relay.rate_limited_drop_count() >= 1);
        rl_relay.stop();
    }

    // 1c. Test IP banlist (ban_ip, unban_ip, load_ip_banlist_text) drops banned IPs while allowing others
    {
        RelayServer ban_relay;
        PSY_CHECK(ban_relay.start(0));
        const Endpoint ban_ep{"127.0.0.1", ban_relay.local_port()};
        UdpTransport probe;
        PSY_CHECK(probe.bind(0));

        // Before ban: PING succeeds
        send_str(probe, ban_ep, "PSYRELAY1|PING|" + std::string(kGameId));
        PSY_CHECK(recv_str(probe, ban_relay).rfind("PSYRELAY1|PONG|", 0) == 0);

        // Ban 127.0.0.1: PING and REGISTER are silently dropped
        ban_relay.ban_ip("127.0.0.1");
        PSY_CHECK(ban_relay.banned_ip_count() == 1);
        send_str(probe, ban_ep, "PSYRELAY1|PING|" + std::string(kGameId));
        PSY_CHECK(recv_str(probe, ban_relay).empty());
        send_str(probe, ban_ep, register_msg("BANNED-1", "1|16|coop|CAMA|BadHost|1|0|Camp"));
        PSY_CHECK(recv_str(probe, ban_relay).empty());
        PSY_CHECK(ban_relay.active_room_count() == 0);

        // Unban 127.0.0.1: PING succeeds again
        ban_relay.unban_ip("127.0.0.1");
        PSY_CHECK(ban_relay.banned_ip_count() == 0);
        send_str(probe, ban_ep, "PSYRELAY1|PING|" + std::string(kGameId));
        PSY_CHECK(recv_str(probe, ban_relay).rfind("PSYRELAY1|PONG|", 0) == 0);

        // load_ip_banlist_text with comments and multiple IPs blocks 127.0.0.1 and exports banned_ips in JSON
        ban_relay.load_ip_banlist_text("# Banned IPs\n10.0.0.1 # spammer\n127.0.0.1\n\n");
        PSY_CHECK(ban_relay.banned_ip_count() == 2);
        PSY_CHECK(ban_relay.build_status_json().find("\"banned_ips\": 2") != std::string::npos);
        send_str(probe, ban_ep, "PSYRELAY1|PING|" + std::string(kGameId));
        PSY_CHECK(recv_str(probe, ban_relay).empty());

        // load_ip_banlist_text without 127.0.0.1 allows 127.0.0.1 while keeping other IPs banned
        ban_relay.load_ip_banlist_text("10.0.0.1\n192.168.1.99 # griefer\n");
        PSY_CHECK(ban_relay.banned_ip_count() == 2);
        send_str(probe, ban_ep, "PSYRELAY1|PING|" + std::string(kGameId));
        PSY_CHECK(recv_str(probe, ban_relay).rfind("PSYRELAY1|PONG|", 0) == 0);

        ban_relay.stop();
    }

    // 2. Test expanded 11-character roster, authentic per-character SFX (no Raz vocals on non-Raz chars),
    // F6 cycle, F7 teleport/warp, F8 summon, Unlock All PSI Powers sync, and TAB/F9 roster lines
    PSY_CHECK(CharacterRegistry::builtins().size() == 100);
    PSY_CHECK(CharacterRegistry::find_by_short_name("straitjacket")->uses_raz_rig);
    PSY_CHECK(CharacterRegistry::find_by_short_name("bobby")->mesh_path == "characters/bobbyziltch.plb");
    PSY_CHECK(CharacterRegistry::find_by_short_name("censor")->mesh_path == "characters/censorlevel1.plb");
    PSY_CHECK(CharacterRegistry::find_by_short_name("clem")->mesh_path == "characters/clem.plb");
    for (const auto& ch : CharacterRegistry::builtins()) {
        PSY_CHECK(!ch.sfx_jump.empty());
        PSY_CHECK(!ch.sfx_djump.empty());
        PSY_CHECK(!ch.sfx_attack.empty());
        PSY_CHECK(!ch.sfx_hurt.empty());
        PSY_CHECK(!ch.sfx_land.empty());
        PSY_CHECK(!ch.sfx_ping.empty());
        PSY_CHECK(!ch.sfx_emote.empty());
        PSY_CHECK(!ch.sfx_spawn_lines.empty());
        PSY_CHECK(ch.sfx_land.find("MeatPlatformLand") == std::string::npos);
        PSY_CHECK(ch.sfx_jump.find("RazJumpVocals") == std::string::npos);
        PSY_CHECK(ch.sfx_select.find("CensorAlert") == std::string::npos);
        if (!ch.uses_raz_rig) {
            std::string all_cues = ch.sfx_jump + "|" + ch.sfx_djump + "|" + ch.sfx_attack + "|" +
                                   ch.sfx_hurt + "|" + ch.sfx_ping + "|" + ch.sfx_emote;
            for (const auto& sl : ch.sfx_spawn_lines) {
                all_cues += "|" + sl;
            }
            PSY_CHECK(all_cues.find("RazJumpVocals") == std::string::npos);
            PSY_CHECK(all_cues.find("raz_melee") == std::string::npos);
            PSY_CHECK(all_cues.find("GLRA") == std::string::npos);
        }
    }

    ExpansionAdapter host_ad;
    ExpansionAdapter client_ad;
    host_ad.state.position = Vec3{1000.0f, 50.0f, -200.0f};
    client_ad.state.position = Vec3{0.0f, 0.0f, 0.0f};

    CoopNetworkManager host;
    CoopNetworkManager client;
    GameModeManager gm;
    gm.set_random_roles(false);
    host.set_lan_broadcast_enabled(false);
    PSY_CHECK(host.start_host(0, "RazHost"));
    PSY_CHECK(client.start_client("127.0.0.1", host.local_port(), "LiliClient"));

    for (int i = 0; i < 14; ++i) {
        host.tick(host_ad, 0.04f);
        client.tick(client_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    PSY_CHECK(client.is_connected());

    // F6 cycles character from Raz -> Lili
    CoopHotkeyState hotkeys;
    PSY_CHECK(!hotkeys.process(true, false, false, false, false, client, client_ad));
    PSY_CHECK(client_ad.local_char == CharacterId::Lili);

    // F7 teleports client right next to host in CAMA!
    hotkeys.process(false, true, false, false, false, client, client_ad);
    PSY_CHECK(client_ad.teleported);
    PSY_CHECK(std::fabs(client_ad.last_teleport.x - 1000.0f) < 0.01f);

    // F8 Host summons client into MMI1
    host_ad.level = "MMI1";
    for (int i = 0; i < 6; ++i) {
        host.tick(host_ad, 0.04f);
        client.tick(client_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    PSY_CHECK(host.summon_all_to_local_level(host_ad));
    for (int i = 0; i < 10; ++i) {
        host.tick(host_ad, 0.04f);
        client.tick(client_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    PSY_CHECK(client_ad.level == "MMI1");

    // F9 toggles roster overlay on, and roster contains both players + hotkey guide
    PSY_CHECK(hotkeys.process(false, false, false, true, false, host, host_ad));
    const auto roster = build_coop_roster_lines(host, gm);
    PSY_CHECK(roster.size() >= 4);

    // Unlock All PSI Powers syncs kPsiAll to both host and connected client via GlobalSyncTable
    host.set_unlock_all_powers(true, &host_ad);
    for (int i = 0; i < 12; ++i) {
        host.tick(host_ad, 0.04f);
        client.tick(client_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    PSY_CHECK(host.unlock_all_powers());
    PSY_CHECK((host.saved_progression().unlocked_powers & kPsiAll) == kPsiAll);
    PSY_CHECK(client.unlock_all_powers());
    PSY_CHECK((client.saved_progression().unlocked_powers & kPsiAll) == kPsiAll);
    {
        const auto v = client.session().global_sync_table().get("unlock_all_powers");
        PSY_CHECK(v.has_value() && std::holds_alternative<bool>(*v) && std::get<bool>(*v));
    }

    // Mode change publishes synced modeBrief into GlobalSyncTable
    gm.set_mode(host, GameMode::KingOfTheMind);
    {
        const auto b = host.session().global_sync_table().get("modeBrief");
        PSY_CHECK(b.has_value() && std::holds_alternative<std::string>(*b) && !std::get<std::string>(*b).empty());
    }

    // 3. Test Ready Check (/ready), Private Whispers (/w), /bring, Fair-Play TP Guard,
    //    Post-Round Podium Summary, /lock, /kick, /ban + /unban, and player-name TAB autocomplete!
    auto pump = [&](int steps) {
        for (int i = 0; i < steps; ++i) {
            host.tick(host_ad, 0.04f);
            client.tick(client_ad, 0.04f);
            gm.tick(host, 0.04f);
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
    };

    // Ready check: both players mark ready -> [RDY] appears in roster & all-ready chat fires
    PSY_CHECK(gm.round_state(host) == RoundState::Waiting);
    PSY_CHECK(gm.handle_chat_command(client, &client_ad, "/ready"));
    pump(14);
    PSY_CHECK(client.local_ready() && !host.local_ready());
    PSY_CHECK(gm.round_state(host) == RoundState::Waiting);
    {
        const auto r = build_coop_roster_lines(host, gm);
        bool saw_rdy = false;
        for (const auto& line : r) {
            if (line.find("[RDY]") != std::string::npos) saw_rdy = true;
        }
        PSY_CHECK(saw_rdy);
    }
    // Once everyone is ready the round starts by itself, and the flags are cleared for the next one.
    PSY_CHECK(gm.handle_chat_command(host, &host_ad, "/ready"));
    pump(14);
    PSY_CHECK(gm.round_state(host) == RoundState::Active);
    PSY_CHECK(!host.local_ready() && !client.local_ready());
    PSY_CHECK(gm.handle_chat_command(host, &host_ad, "/stopround"));
    pump(6);

    // Private whisper (/w): client whispers to host; host sees [Whisper from LiliClient]
    const std::size_t host_hud_before = host_ad.hud.size();
    PSY_CHECK(gm.handle_chat_command(client, &client_ad, "/w RazHost secret plan"));
    pump(10);
    {
        bool got_whisper = false;
        for (std::size_t k = host_hud_before; k < host_ad.hud.size(); ++k) {
            if (host_ad.hud[k].find("[Whisper from LiliClient] secret plan") != std::string::npos) {
                got_whisper = true;
            }
        }
        PSY_CHECK(got_whisper);
    }

    // Host /bring <player> teleports same-level client directly beside Host
    client_ad.teleported = false;
    host_ad.state.position = Vec3{500.0f, 10.0f, 300.0f};
    host_ad.state.rotation_deg.y = 90.0f;
    pump(4);
    PSY_CHECK(gm.handle_chat_command(host, &host_ad, "/bring Lili"));
    pump(10);
    PSY_CHECK(client_ad.teleported);
    PSY_CHECK(std::fabs(client_ad.last_teleport.x - 500.0f) < 0.01f && std::fabs(client_ad.last_yaw - 90.0f) < 0.1f);

    // 3D puppet speech callout + [LOW HP] badge + smooth cross-level /tp arrival spacing
    client_ad.executed_lua.clear();
    host_ad.state.health = 2;
    pump(8);
    host.send_chat("Need Psychic Rally!");
    pump(8);
    {
        bool saw_low_hp = false;
        bool saw_callout = false;
        for (const auto& code : client_ad.executed_lua) {
            if (code.find("__psycoop_set_puppet_low_hp(0, 1)") != std::string::npos) saw_low_hp = true;
            if (code.find("__psycoop_set_puppet_callout(0, 'Need Psychic Rally!'") != std::string::npos) saw_callout = true;
        }
        PSY_CHECK(saw_low_hp);
        PSY_CHECK(saw_callout);
    }
    // Cross-level /tp RazHost warps client to host's level AND auto-arrives beside Host!
    host_ad.state.health = 8;
    host_ad.level = "BVES";
    host_ad.state.position = Vec3{2400.0f, 40.0f, -100.0f};
    pump(8);
    client_ad.teleported = false;
    PSY_CHECK(gm.handle_chat_command(client, &client_ad, "/tp RazHost"));
    PSY_CHECK(client_ad.level == "BVES");
    pump(10);
    PSY_CHECK(client_ad.teleported);
    PSY_CHECK(std::fabs(client_ad.last_teleport.x - 2400.0f) < 0.01f);
    host_ad.level = "MMI1";
    client_ad.level = "MMI1";
    pump(6);

    // Fair-play teleport guard: active Hide & Seek blocks F7 / /tp / /goto
    gm.start_hide_and_seek(host, &host_ad, "MMI1", 10.0f, 60.0f);
    pump(10);
    PSY_CHECK(!client.teleport_to_teammate(client_ad));
    PSY_CHECK(!client.teleport_to_player("RazHost", client_ad));
    PSY_CHECK(!client.goto_world("velvetopia", client_ad));

    // Host /stopround cleanly cancels active round back to Waiting and unblocks /goto
    PSY_CHECK(gm.handle_chat_command(host, &host_ad, "/stopround"));
    pump(10);
    PSY_CHECK(gm.round_state(host) == RoundState::Waiting);
    PSY_CHECK(gm.round_state(client) == RoundState::Waiting);

    // WorldRegistry resolution + /goto (independent client travel) + /unstuck + smart arena re-anchoring
    PSY_CHECK(WorldRegistry::resolve_level_code("milkman") == std::optional<std::string>("MMI1"));
    PSY_CHECK(WorldRegistry::resolve_level_code("velvetopia") == std::optional<std::string>("BVES"));
    PSY_CHECK(WorldRegistry::friendly_name("MMI1") == "Milkman Conspiracy");
    PSY_CHECK(gm.handle_chat_command(client, &client_ad, "/goto velvetopia"));
    PSY_CHECK(client_ad.level == "BVES");
    client_ad.teleported = false;
    client_ad.state.position = Vec3{10.0f, 20.0f, 30.0f};
    PSY_CHECK(gm.handle_chat_command(client, &client_ad, "/unstuck"));
    PSY_CHECK(client_ad.teleported);
    PSY_CHECK(client_ad.last_teleport.y > 190.0f);
    // Cooldown prevents immediate second /unstuck spam
    PSY_CHECK(!client.unstuck_local_player(client_ad));

    // Smart cross-level arena re-anchor on /kothstart velvetopia
    host_ad.level = "CAMA";
    host_ad.state.position = Vec3{0.0f, 0.0f, 0.0f};
    pump(4);
    PSY_CHECK(gm.handle_chat_command(host, &host_ad, "/kothstart velvetopia"));
    PSY_CHECK(host_ad.level == "BVES");
    host_ad.state.position = Vec3{3200.0f, 50.0f, -400.0f};
    pump(8);
    {
        const auto kx = host.session().global_sync_table().get("kothX");
        PSY_CHECK(kx.has_value() && std::holds_alternative<double>(*kx));
        PSY_CHECK(std::fabs(std::get<double>(*kx) - 3200.0) < 1.0);
    }

    // Re-enter active Hide & Seek briefly before testing Round End Podium
    gm.start_hide_and_seek(host, &host_ad, "MMI1", 10.0f, 60.0f);
    pump(6);

    // Round end publishes Top-3 Podium Summary automatically
    host.session().player_sync_table(0).set("score", static_cast<std::int64_t>(150));
    host.session().player_sync_table(1).set("score", static_cast<std::int64_t>(80));
    host.session().global_sync_table().set("roundState", static_cast<std::int64_t>(RoundState::Ended));
    gm.tick(host, 0.04f);
    {
        const auto pod = host.session().global_sync_table().get("podiumSummary");
        PSY_CHECK(pod.has_value() && std::holds_alternative<std::string>(*pod));
        const std::string& pstr = std::get<std::string>(*pod);
        PSY_CHECK(pstr.find("1st RazHost (150pts)") != std::string::npos);
        PSY_CHECK(pstr.find("2nd LiliClient (80pts)") != std::string::npos);
    }

    // Lobby Lock (/lock on) rejects new client joiners with "Lobby is locked by Host"
    PSY_CHECK(gm.handle_chat_command(host, &host_ad, "/lock on"));
    PSY_CHECK(host.lobby_locked());
    {
        CoopNetworkManager locked_joiner;
        ExpansionAdapter locked_ad;
        PSY_CHECK(locked_joiner.start_client("127.0.0.1", host.local_port(), "BlockedJoiner"));
        for (int i = 0; i < 14; ++i) {
            host.tick(host_ad, 0.04f);
            locked_joiner.tick(locked_ad, 0.04f);
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        PSY_CHECK(!locked_joiner.is_connected());
        PSY_CHECK(locked_joiner.last_disconnect_reason().find("locked") != std::string::npos);
        locked_joiner.stop();
    }
    PSY_CHECK(gm.handle_chat_command(host, &host_ad, "/lock off"));
    PSY_CHECK(!host.lobby_locked());

    // Host /ban removes client cleanly to Main Menu and rejects reconnect until /unban
    PSY_CHECK(gm.handle_chat_command(host, &host_ad, "/ban LiliClient test ban"));
    pump(12);
    PSY_CHECK(!client.is_connected());
    PSY_CHECK(client.last_disconnect_reason() == "test ban");
    PSY_CHECK(host.ban_count() == 1);
    for (const auto& m : host_ad.hud) PSY_CHECK(m.find("goes by name") == std::string::npos);
    {
        CoopNetworkManager banned_retry;
        ExpansionAdapter retry_ad;
        PSY_CHECK(banned_retry.start_client("127.0.0.1", host.local_port(), "LiliClient"));
        for (int i = 0; i < 14; ++i) {
            host.tick(host_ad, 0.04f);
            banned_retry.tick(retry_ad, 0.04f);
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        PSY_CHECK(!banned_retry.is_connected());
        PSY_CHECK(banned_retry.last_disconnect_reason().find("Banned") != std::string::npos);
        banned_retry.stop();
    }
    PSY_CHECK(gm.handle_chat_command(host, &host_ad, "/unban"));
    PSY_CHECK(host.ban_count() == 0);

    // Case-insensitive slash commands (/CUTSCENES ON, /MODE COOP) & player names with spaces
    PSY_CHECK(gm.handle_chat_command(host, &host_ad, "/CUTSCENES ON"));
    {
        auto kc = host.session().global_sync_table().get("keep_cutscenes");
        PSY_CHECK(kc.has_value() && std::holds_alternative<bool>(*kc) && std::get<bool>(*kc));
    }
    PSY_CHECK(gm.handle_chat_command(host, &host_ad, "/MODE COOP"));
    PSY_CHECK(gm.current_mode(host) == GameMode::Coop);
    {
        CoopNetworkManager space_cli;
        ExpansionAdapter space_ad;
        PSY_CHECK(space_cli.start_client("127.0.0.1", host.local_port(), "Coach Oleander"));
        for (int i = 0; i < 14; ++i) {
            host.tick(host_ad, 0.04f);
            space_cli.tick(space_ad, 0.04f);
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        PSY_CHECK(space_cli.is_connected());
        PSY_CHECK(host.find_connected_player_by_name("Coach Oleander", true) != 0xFF);
        PSY_CHECK(host.find_connected_player_by_name("coach", true) != 0xFF);
        space_cli.stop();
    }

    // 4. While the game isn't drawing, a hosted game stays online, players can join and nobody is timed out
    {
        ExpansionAdapter ad;
        ExpansionAdapter first_ad;
        ExpansionAdapter late_ad;
        RelayServer room_server;
        PSY_CHECK(room_server.start(0));
        CoopNetworkManager online;
        online.set_lan_broadcast_enabled(false);
        online.configure_relay("127.0.0.1", room_server.local_port(), "CAMP-611");
        PSY_CHECK(online.start_host(0, "HiddenHost"));
        for (int i = 0; i < 100 && !online.relay_registered(); ++i) {
            room_server.poll_once();
            online.tick_without_game(0.1f);
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        PSY_CHECK(online.relay_registered());
        online.stop();

        CoopNetworkManager hidden;
        CoopNetworkManager first;
        CoopNetworkManager late;
        hidden.set_lan_broadcast_enabled(false);
        PSY_CHECK(hidden.start_host(0, "HiddenHost"));
        PSY_CHECK(first.start_client("127.0.0.1", hidden.local_port(), "First"));
        for (int i = 0; i < 14; ++i) {
            hidden.tick(ad, 0.04f);
            first.tick(first_ad, 0.04f);
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        PSY_CHECK(first.is_connected());

        const std::size_t executed = ad.executed_lua.size();
        const std::size_t shown = ad.hud.size();
        PSY_CHECK(late.start_client("127.0.0.1", hidden.local_port(), "Late"));
        for (int i = 0; i < 200; ++i) { // 40 seconds, well past every timeout
            hidden.tick_without_game(0.2f);
            first.tick(first_ad, 0.2f);
            late.tick(late_ad, 0.2f);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        PSY_CHECK(first.is_connected() && late.is_connected());
        PSY_CHECK(ad.executed_lua.size() == executed && ad.hud.size() == shown); // the game was left alone

        for (int i = 0; i < 14; ++i) {
            hidden.tick(ad, 0.04f);
            first.tick(first_ad, 0.04f);
            late.tick(late_ad, 0.04f);
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        PSY_CHECK(hidden.find_connected_player_by_name("First", true) != 0xFF);
        PSY_CHECK(hidden.find_connected_player_by_name("Late", true) != 0xFF);
        bool told = false;
        for (const auto& m : ad.hud) told = told || m.find("Late joined the game!") != std::string::npos;
        PSY_CHECK(told);

        // A player whose game stops drawing isn't dropped either
        const std::size_t host_lines = ad.hud.size();
        for (int i = 0; i < 200; ++i) {
            hidden.tick(ad, 0.2f);
            first.tick_without_game(0.2f);
            late.tick(late_ad, 0.2f);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        for (int i = 0; i < 14; ++i) {
            hidden.tick(ad, 0.04f);
            first.tick(first_ad, 0.04f);
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        for (std::size_t i = host_lines; i < ad.hud.size(); ++i) {
            PSY_CHECK(ad.hud[i].find("disconnected") == std::string::npos);
            PSY_CHECK(ad.hud[i].find("joined the game!") == std::string::npos);
        }
        for (const auto* lines : {&first_ad.hud, &late_ad.hud}) {
            for (const auto& m : *lines) PSY_CHECK(m.find("Lost connection") == std::string::npos);
        }
        first.stop();
        late.stop();
        hidden.stop();
    }

    host.stop();
    client.stop();
    std::cout << "All test_relay_server and multiplayer expansion assertions passed!\n";
    return 0;
}
