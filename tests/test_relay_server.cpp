#include "adapter/engine_adapter.h"
#include "adapter/lua_bridge_script.h"
#include "mods/character_registry.h"
#include "mods/gamemode_manager.h"
#include "net/network_manager.h"
#include "net/relay_server.h"
#include "net/udp_transport.h"

#include <chrono>
#include <cmath>
#include <cstdlib>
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

std::string recv_str(UdpTransport& rx, PsyCoopRelayServer& srv) {
    ReceivedDatagram d;
    for (int i = 0; i < 30; ++i) {
        srv.poll_once();
        if (rx.poll_receive(d)) {
            return std::string(reinterpret_cast<const char*>(d.payload.data()), d.payload.size());
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    return {};
}

class ExpansionAdapter final : public EngineAdapter {
public:
    std::string level = "CAMA";
    PlayerState state{};
    Vec3 last_teleport{};
    bool teleported = false;
    CharacterId local_char = CharacterId::Raz;
    std::vector<std::string> hud;

    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return level; }
    PlayerState read_local_player_state() const override { return state; }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return true; }
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression&) override {}
    void warp_to_level(const std::string& l) override { level = l; }
    void teleport_local_player(const Vec3& p) override { last_teleport = p; teleported = true; }
    bool set_local_character(CharacterId c) override { local_char = c; return true; }
    void show_hud_message(const std::string& m) override { hud.push_back(m); }
    bool execute_game_lua(const std::string&) override { return true; }
};

} // namespace

int main() {
    using namespace psycoop;

    // 1. Test PsyCoopRelayServer: REGISTER, LIST, JOIN (NAT hole-punch), PSYR relay, UNREGISTER, server_label
    PsyCoopRelayServer relay;
    relay.set_server_label("Camp Dedicated Relay");
    PSY_CHECK(relay.start(0));
    const Endpoint relay_ep{"127.0.0.1", relay.local_port()};

    UdpTransport host_sock;
    UdpTransport client_sock;
    PSY_CHECK(host_sock.bind(0));
    PSY_CHECK(client_sock.bind(0));

    send_str(client_sock, relay_ep, "PSYRELAY1|PING");
    const std::string pong0 = recv_str(client_sock, relay);
    PSY_CHECK(pong0 == "PSYRELAY1|PONG|0|0|Camp Dedicated Relay");

    send_str(client_sock, relay_ep, "PSYRELAY1|LIST");
    const std::string empty_end = recv_str(client_sock, relay);
    PSY_CHECK(empty_end == "PSYRELAY1|LIST_END|0");

    send_str(host_sock, relay_ep, "PSYRELAY1|REGISTER|CAMP-42|1|16|coop|CAMA|RazHost");
    const std::string reg_reply = recv_str(host_sock, relay);
    PSY_CHECK(reg_reply.rfind("PSYRELAY1|REGISTERED|CAMP-42|127.0.0.1|", 0) == 0);
    PSY_CHECK(relay.active_room_count() == 1);

    send_str(client_sock, relay_ep, "PSYRELAY1|PING");
    const std::string pong1 = recv_str(client_sock, relay);
    PSY_CHECK(pong1 == "PSYRELAY1|PONG|1|1|Camp Dedicated Relay");

    send_str(client_sock, relay_ep, "PSYRELAY1|LIST");
    const std::string lobby_reply = recv_str(client_sock, relay);
    const std::string list_end = recv_str(client_sock, relay);
    PSY_CHECK(lobby_reply.find("PSYRELAY1|LOBBY|CAMP-42|") == 0);
    PSY_CHECK(lobby_reply.find("|coop|CAMA|RazHost") != std::string::npos);
    PSY_CHECK(list_end == "PSYRELAY1|LIST_END|1");

    // JOIN triggers simultaneous PEER (to Client) and PUNCH (to Host)
    send_str(client_sock, relay_ep, "PSYRELAY1|JOIN|CAMP-42");
    const std::string peer_msg = recv_str(client_sock, relay);
    const std::string punch_msg = recv_str(host_sock, relay);
    PSY_CHECK(peer_msg.find("PSYRELAY1|PEER|CAMP-42|127.0.0.1|") == 0);
    PSY_CHECK(punch_msg.find("PSYRELAY1|PUNCH|CAMP-42|127.0.0.1|") == 0);

    // Symmetric-NAT fallback forwarding (Client -> Relay -> Host)
    std::vector<std::uint8_t> wrapped = {'P', 'S', 'Y', 'R', 7, 'C', 'A', 'M', 'P', '-', '4', '2', 0x43, 0x50, 0x99};
    PSY_CHECK(client_sock.send_to(relay_ep, wrapped));
    ReceivedDatagram forwarded{};
    bool got_fwd = false;
    for (int i = 0; i < 20; ++i) {
        relay.poll_once();
        if (host_sock.poll_receive(forwarded)) {
            got_fwd = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    PSY_CHECK(got_fwd && forwarded.payload == wrapped);

    send_str(host_sock, relay_ep, "PSYRELAY1|UNREGISTER|CAMP-42");
    for (int i = 0; i < 10; ++i) {
        relay.poll_once();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    PSY_CHECK(relay.active_room_count() == 0);
    relay.stop();

    // 2. Test expanded 11-character roster, authentic per-character SFX (no Raz vocals on non-Raz chars),
    // F6 cycle, F7 teleport/warp, F8 summon, Unlock All PSI Powers sync, and TAB/F9 roster lines
    PSY_CHECK(CharacterRegistry::builtins().size() == 11);
    PSY_CHECK(CharacterRegistry::find_by_short_name("straitjacket")->uses_raz_rig);
    PSY_CHECK(CharacterRegistry::find_by_short_name("bobby")->mesh_path == "characters/bobbyziltch.plb");
    PSY_CHECK(CharacterRegistry::find_by_short_name("censor")->mesh_path == "characters/censorlevel1.plb");
    for (const auto& ch : CharacterRegistry::builtins()) {
        PSY_CHECK(!ch.sfx_jump.empty());
        PSY_CHECK(!ch.sfx_djump.empty());
        PSY_CHECK(!ch.sfx_attack.empty());
        PSY_CHECK(!ch.sfx_hurt.empty());
        PSY_CHECK(!ch.sfx_land.empty());
        PSY_CHECK(!ch.sfx_ping.empty());
        PSY_CHECK(!ch.sfx_emote.empty());
        PSY_CHECK(!ch.sfx_spawn_lines.empty());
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
    PSY_CHECK(std::fabs(client_ad.last_teleport.x - 1160.0f) < 0.01f);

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

    host.stop();
    client.stop();
    std::cout << "All test_relay_server and multiplayer expansion assertions passed!\n";
    return 0;
}
