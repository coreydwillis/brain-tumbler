#include "adapter/engine_adapter.h"
#include "mods/gamemode_manager.h"
#include "net/network_manager.h"

#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>
#include <unordered_map>

namespace {

using namespace psycoop;

class MockAdapter final : public EngineAdapter {
public:
    std::string level_code = "CASA";
    PlayerState local_state{};
    CharacterId local_char = CharacterId::Raz;
    bool cutscenes_enabled = true;
    std::vector<std::string> hud_messages;
    std::unordered_map<std::uint8_t, CharacterId> puppet_chars;

    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return level_code; }
    PlayerState read_local_player_state() const override { return local_state; }
    bool ensure_remote_puppet(std::uint8_t id, CharacterId c) override { puppet_chars[id] = c; return true; }
    void update_remote_puppet(std::uint8_t id, const PlayerState& s) override { puppet_chars[id] = s.character; }
    void despawn_remote_puppet(std::uint8_t id) override { puppet_chars.erase(id); }
    void apply_saved_progression(const SavedProgression&) override {}
    void warp_to_level(const std::string& level) override { level_code = level; }
    void set_local_character(CharacterId c) override { local_char = c; }
    void show_hud_message(const std::string& msg) override { hud_messages.push_back(msg); }
    void set_cutscenes_enabled(bool enabled) override { cutscenes_enabled = enabled; }
    bool execute_game_lua(const std::string&) override { return true; }
};

} // namespace

int main() {
    using namespace psycoop;

    MockAdapter host_ad;
    MockAdapter c1_ad;
    MockAdapter c2_ad;

    CoopNetworkManager host;
    CoopNetworkManager c1;
    CoopNetworkManager c2;
    GameModeManager gm;

    host.set_peer_timeout_sec(0.5f);
    host.configure_world_entry(true, false, "CASA");
    host_ad.level_code = "ST00"; // Simulates starting on opening title/menu screen

    assert(host.start_host(0, "HostRaz"));
    const std::uint16_t port = host.local_port();

    // Set global sync table BEFORE Client 1 joins to verify late-join snapshot!
    host.session().global_sync_table().set("welcome_banner", std::string("Whispering Rock Lobby"));
    host.tick(host_ad, 0.05f); // Drains dirty keys + auto-skips ST00 -> CASA!
    assert(host_ad.level_code == "CASA");
    assert(!host_ad.cutscenes_enabled);
    assert(!host_ad.hud_messages.empty());

    assert(c1.start_client("127.0.0.1", port, "LiliPlayer"));
    for (int i = 0; i < 12; ++i) {
        host.tick(host_ad, 0.04f);
        c1.tick(c1_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    assert(c1.is_connected());
    // Late-joiner MUST have received the pre-existing global sync table key!
    auto banner = c1.session().global_sync_table().get("welcome_banner");
    assert(banner.has_value() && std::get<std::string>(*banner) == "Whispering Rock Lobby");

    // Test Character Select chat command (/char sasha)
    assert(gm.handle_chat_command(c1, &c1_ad, "/char sasha"));
    assert(c1_ad.local_char == CharacterId::SashaNein);

    // Connect Client 2, then test Hide & Seek full round over UDP!
    assert(c2.start_client("127.0.0.1", port, "DogenPlayer"));
    c2_ad.level_code = "MMI1"; // Starts in a different level
    for (int i = 0; i < 12; ++i) {
        host.tick(host_ad, 0.04f);
        c1.tick(c1_ad, 0.04f);
        c2.tick(c2_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    assert(c2.is_connected());
    assert(host_ad.puppet_chars[c1.local_global_index()] == CharacterId::SashaNein);

    // Start Hide & Seek in CASA with 0.2s hide timer -> warps c2 from MMI1 to CASA!
    gm.set_tag_radius(50.0f);
    gm.start_hide_and_seek(host, &host_ad, "CASA", 0.2f, 60.0f);

    // Put hiders far away during hiding phase
    host_ad.local_state.position = Vec3{0.0f, 0.0f, 0.0f};
    c1_ad.local_state.position = Vec3{500.0f, 0.0f, 0.0f};
    c2_ad.local_state.position = Vec3{600.0f, 0.0f, 0.0f};

    for (int i = 0; i < 10; ++i) {
        host.tick(host_ad, 0.04f);
        gm.tick(host, 0.04f);
        c1.tick(c1_ad, 0.04f);
        c2.tick(c2_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    assert(c2_ad.level_code == "CASA"); // Warped by host!
    assert(gm.round_state(host) == RoundState::Active);

    // Host Seeker tags both hiders
    c1_ad.local_state.position = Vec3{10.0f, 0.0f, 0.0f};
    c2_ad.local_state.position = Vec3{20.0f, 0.0f, 0.0f};
    for (int i = 0; i < 10; ++i) {
        host.tick(host_ad, 0.04f);
        gm.tick(host, 0.04f);
        c1.tick(c1_ad, 0.04f);
        c2.tick(c2_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    assert(gm.round_state(host) == RoundState::Ended);
    assert(std::get<std::string>(*c1.session().global_sync_table().get("winner")) == "seekers");

    // Test peer timeout & automatic puppet despawn when Client 2 goes silent
    for (int i = 0; i < 20; ++i) {
        host.tick(host_ad, 0.05f);
        c1.tick(c1_ad, 0.05f);
        // Deliberately do NOT tick c2!
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    assert(!host.session().network_players()[c2.local_global_index()].connected);
    assert(host_ad.puppet_chars.find(c2.local_global_index()) == host_ad.puppet_chars.end());
    assert(!c1.session().network_players()[c2.local_global_index()].connected);

    host.stop();
    c1.stop();
    c2.stop();

    std::cout << "All test_gamemode_and_resilience assertions passed!\n";
    return 0;
}
