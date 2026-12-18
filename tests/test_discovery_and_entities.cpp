#include "adapter/engine_adapter.h"
#include "net/lan_discovery.h"
#include "net/network_manager.h"
#include "net/room_code.h"

#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>

namespace {

using namespace psycoop;

class MinimalAdapter final : public EngineAdapter {
public:
    explicit MinimalAdapter(std::string lvl) : level(std::move(lvl)) {}
    std::string level = "CASA";
    std::vector<std::string> pending_local_collectibles;
    std::vector<std::string> remote_collected_applied;
    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return level; }
    PlayerState read_local_player_state() const override { return PlayerState{}; }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return true; }
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression&) override {}
    bool execute_game_lua(const std::string&) override { return true; }
    std::vector<std::string> drain_local_collected_entities() override {
        auto out = pending_local_collectibles;
        pending_local_collectibles.clear();
        return out;
    }
    void mark_remote_entity_collected(const std::string& name) override {
        remote_collected_applied.push_back(name);
    }
};

} // namespace

int main() {
    using namespace psycoop;

    // 1. RoomCode encode/decode tests
    auto code = RoomCode::encode("192.168.1.42", 27777);
    assert(code.has_value());
    assert(*code == "PSY-C0A8-012A-6C81");

    auto decoded = RoomCode::decode(*code);
    assert(decoded.has_value());
    assert(decoded->ip == "192.168.1.42");
    assert(decoded->port == 27777);

    // Lowercase + spaces + direct ip:port + bare ip
    auto decoded_loose = RoomCode::decode("  psy-7f00-0001-6c81  ");
    assert(decoded_loose.has_value() && decoded_loose->ip == "127.0.0.1" && decoded_loose->port == 27777);
    auto decoded_ip = RoomCode::decode("100.64.0.12");
    assert(decoded_ip.has_value() && decoded_ip->ip == "100.64.0.12" && decoded_ip->port == 27777);
    assert(!RoomCode::decode("not-a-valid-code").has_value());

    // 2. LAN Discovery beacon over loopback UDP + multi-interface broadcast enumeration
    auto bcast_addrs = LanDiscovery::get_interface_broadcast_addresses();
    assert(!bcast_addrs.empty());
    bool has_global_bcast = false;
    for (const auto& a : bcast_addrs) {
        if (a == "255.255.255.255") has_global_bcast = true;
    }
    assert(has_global_bcast);

    LanDiscovery listener;
    LanDiscovery broadcaster;
    assert(listener.open_listener(0)); // Ephemeral port for CI safety
    assert(broadcaster.open_broadcaster());

    DiscoveredLobby sent{};
    sent.game_port = 27777;
    sent.host_name = "HostRaz";
    sent.gamemode = "hide_and_seek";
    sent.host_level = "CASA";
    sent.player_count = 3;
    sent.max_players = 16;

    assert(broadcaster.broadcast_lobby(sent, listener.bound_port(), "127.0.0.1"));
    DiscoveredLobby got{};
    bool received = false;
    for (int i = 0; i < 10 && !received; ++i) {
        received = listener.poll_lobby(got);
        if (!received) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    assert(received);
    assert(got.host_ip == "127.0.0.1");
    assert(got.game_port == 27777);
    assert(got.host_name == "HostRaz");
    assert(got.gamemode == "hide_and_seek");
    assert(got.host_level == "CASA");
    assert(got.player_count == 3);

    // 3. Area-Host Entity Sync (same-level routing only!)
    MinimalAdapter host_ad{"CASA"};
    MinimalAdapter c1_ad{"CASA"};
    MinimalAdapter c2_ad{"MMI1"};

    CoopNetworkManager host;
    CoopNetworkManager c1;
    CoopNetworkManager c2;
    host.set_lan_broadcast_enabled(false);

    assert(host.start_host(0, "HostRaz"));
    const std::uint16_t port = host.local_port();
    assert(c1.start_client("127.0.0.1", port, "SameLevelLili"));
    assert(c2.start_client("127.0.0.1", port, "OtherLevelSasha"));

    for (int i = 0; i < 12; ++i) {
        host.tick(host_ad, 0.04f);
        c1.tick(c1_ad, 0.04f);
        c2.tick(c2_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }

    const std::uint32_t figment_id = hash_entity_name("CASA_Figment_017");
    EntityState figment{figment_id, "CASA", Vec3{5.0f, 2.0f, -3.0f}, Vec3{}, 0, kEntityCollected, 1};

    // Non-area-host (c1) cannot authoritatively publish CASA entities
    assert(!c1.publish_entity_state(figment));
    // Area-host (host) CAN publish CASA entities
    assert(host.publish_entity_state(figment));

    for (int i = 0; i < 10; ++i) {
        host.tick(host_ad, 0.04f);
        c1.tick(c1_ad, 0.04f);
        c2.tick(c2_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }

    // c1 (in CASA) received the collected figment; c2 (in MMI1) did NOT receive CASA entity spam!
    const EntityState* c1_fig = c1.entity_store().find("CASA", figment_id);
    assert(c1_fig != nullptr && (c1_fig->flags & kEntityCollected) != 0);
    assert(c2.entity_store().find("CASA", figment_id) == nullptr);

    // 4. Live co-op collectible hook: non-host c1 collects a PSI Card -> Host receives + removes it,
    //    AND when c2 later enters CASA, Host replays that collected card to c2!
    c1_ad.pending_local_collectibles.push_back("PSIChallengeCard07");
    for (int i = 0; i < 10; ++i) {
        host.tick(host_ad, 0.04f);
        c1.tick(c1_ad, 0.04f);
        c2.tick(c2_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    bool host_removed_card = false;
    for (const auto& n : host_ad.remote_collected_applied) {
        if (n == "PSIChallengeCard07") host_removed_card = true;
    }
    assert(host_removed_card);

    // Now c2 enters CASA from MMI1 -> must receive replayed PSIChallengeCard07!
    c2_ad.level = "CASA";
    for (int i = 0; i < 12; ++i) {
        host.tick(host_ad, 0.04f);
        c1.tick(c1_ad, 0.04f);
        c2.tick(c2_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    bool c2_replayed_card = false;
    for (const auto& n : c2_ad.remote_collected_applied) {
        if (n == "PSIChallengeCard07") c2_replayed_card = true;
    }
    assert(c2_replayed_card);

    host.stop();
    c1.stop();
    c2.stop();

    std::cout << "All test_discovery_and_entities assertions passed!\n";
    return 0;
}
