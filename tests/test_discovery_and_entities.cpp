#include "adapter/engine_adapter.h"
#include "adapter/lua_bridge_script.h"
#include "mods/character_asset_cache.h"
#include "mods/character_registry.h"
#include "net/lan_discovery.h"
#include "net/network_manager.h"
#include "net/room_code.h"

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstring>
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
    std::vector<NpcSyncEntry> local_npcs;
    std::vector<NpcSyncEntry> remote_npcs_applied;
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
    std::vector<NpcSyncEntry> read_local_npc_states() override { return local_npcs; }
    void apply_remote_npc_states(const std::vector<NpcSyncEntry>& npcs) override {
        for (const auto& n : npcs) remote_npcs_applied.push_back(n);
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

    // 4. Area-Host authoritative NPC & enemy movement sync over UDP
    host_ad.local_npcs.push_back(NpcSyncEntry{"Censor1", Vec3{125.5f, 10.0f, -44.25f}, 182.0f, "anims/censor1l/run3.jan"});
    host_ad.local_npcs.push_back(NpcSyncEntry{"Bobby", Vec3{-20.0f, 5.0f, 90.0f}, 45.0f, "anims/bobby/run.jan"});
    // Non-area-host client attempts to report NPCs -> must be ignored by Host!
    c1_ad.local_npcs.push_back(NpcSyncEntry{"FakeNpc", Vec3{999.0f, 0.0f, 0.0f}, 0.0f, ""});
    for (int i = 0; i < 15; ++i) {
        host.tick(host_ad, 0.04f);
        c1.tick(c1_ad, 0.04f);
        c2.tick(c2_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    bool c1_got_censor = false;
    bool c2_got_bobby = false;
    for (const auto& n : c1_ad.remote_npcs_applied) {
        if (n.entity_name == "Censor1" && std::fabs(n.position.x - 125.5f) < 0.1f && n.anim_name == "anims/censor1l/run3.jan") {
            c1_got_censor = true;
        }
    }
    for (const auto& n : c2_ad.remote_npcs_applied) {
        if (n.entity_name == "Bobby" && std::fabs(n.yaw - 45.0f) < 0.1f) {
            c2_got_bobby = true;
        }
    }
    assert(c1_got_censor);
    assert(c2_got_bobby);
    assert(host_ad.remote_npcs_applied.empty()); // Host is Area Host -> never overwritten by non-area-host Client

    // 5. Wire parser, character jump/walk anims, and character_asset_cache DDS/pack helpers
    const auto parsed_npcs = parse_npc_states_wire("Censor1|10.5|20.0|-30.25|90.0|anims/censor1l/run3.jan\nBobby|1|2|3|4|");
    assert(parsed_npcs.size() == 2);
    assert(parsed_npcs[0].entity_name == "Censor1" && parsed_npcs[0].anim_name == "anims/censor1l/run3.jan");
    assert(parsed_npcs[1].entity_name == "Bobby" && parsed_npcs[1].anim_name.empty());
    const std::string lua_cmd = format_apply_npc_state_lua(parsed_npcs[0]);
    assert(lua_cmd.find("__psycoop_apply_npc_state('Censor1'") == 0);

    const auto& lili = CharacterRegistry::find_by_id(CharacterId::Lili);
    assert(lili.npc_move_anim == "anims/lili/psycoop_walk.jan");
    assert(lili.npc_jump_anim == "anims/lili/psycoop_jump.jan");
    assert(lili.npc_action_anim == "anims/lili/punch.jan");
    for (const auto& c : CharacterRegistry::builtins()) {
        if (!c.uses_raz_rig) {
            assert(!c.npc_idle_anim.empty());
            assert(!c.npc_move_anim.empty());
            if (c.id <= CharacterId::Chops) {
                assert(!c.npc_jump_anim.empty());
                assert(!c.npc_action_anim.empty());
            }
        }
    }

    assert(detail::compute_mip_chain_bytes(9, 256, 256, 9) == 43704); // Verified DXT1 256x256 9-mip chain
    std::uint8_t dds_hdr[128] = {};
    assert(detail::build_dds_header(dds_hdr, 9, 256, 256, 9, false));
    assert(dds_hdr[0] == 'D' && dds_hdr[1] == 'D' && dds_hdr[2] == 'S' && dds_hdr[3] == ' ');
    assert(std::memcmp(dds_hdr + 84, "DXT1", 4) == 0);

    host.stop();
    c1.stop();
    c2.stop();

    std::cout << "All test_discovery_and_entities assertions passed!\n";
    return 0;
}
