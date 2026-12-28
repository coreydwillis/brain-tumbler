#include "adapter/engine_adapter.h"
#include "core/log_names.h"
#include "net/network_manager.h"

#include <cassert>
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>
#include <unordered_map>

namespace {

using namespace psycoop;

class MockEngineAdapter final : public EngineAdapter {
public:
    std::string level_code = "CASA";
    PlayerState local_state{};
    SavedProgression applied_saved{};
    std::unordered_map<std::uint8_t, PlayerState> puppets;
    std::string log;   // as the real adapters write it

    void show_hud_message(const std::string& message) override { log += log_names().clean(message) + "\n"; }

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
};

void step_all(CoopNetworkManager& host, MockEngineAdapter& host_ad,
              CoopNetworkManager& c1, MockEngineAdapter& c1_ad,
              CoopNetworkManager& c2, MockEngineAdapter& c2_ad,
              int frames = 10) {
    for (int i = 0; i < frames; ++i) {
        host.tick(host_ad, 0.04f);
        c1.tick(c1_ad, 0.04f);
        c2.tick(c2_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

} // namespace

int main() {
    using namespace psycoop;

    MockEngineAdapter host_ad;
    MockEngineAdapter c1_ad;
    MockEngineAdapter c2_ad;

    host_ad.level_code = "CASA";
    host_ad.local_state.position = Vec3{10.0f, 0.0f, 5.0f};
    host_ad.local_state.character = CharacterId::Raz;

    c1_ad.level_code = "CASA";
    c1_ad.local_state.position = Vec3{20.0f, 1.0f, -5.0f};
    c1_ad.local_state.character = CharacterId::Lili;

    c2_ad.level_code = "CASA";
    c2_ad.local_state.position = Vec3{30.0f, 2.0f, 15.0f};
    c2_ad.local_state.character = CharacterId::SashaNein;

    CoopNetworkManager host;
    CoopNetworkManager c1;
    CoopNetworkManager c2;

    assert(host.start_host(0, "HostRaz"));
    const std::uint16_t port = host.local_port();
    assert(port > 0);

    c1.set_local_character(CharacterId::Lili);
    c2.set_local_character(CharacterId::SashaNein);

    assert(c1.start_client("127.0.0.1", port, "ClientLili"));
    assert(c2.start_client("127.0.0.1", port, "ClientSasha"));

    // 1. Handshake + same-level puppet sync in CASA
    step_all(host, host_ad, c1, c1_ad, c2, c2_ad, 15);
    assert(c1.is_connected());
    assert(c2.is_connected());
    assert(host_ad.puppets.size() == 2);
    assert(c1_ad.puppets.size() == 2);
    assert(c2_ad.puppets.size() == 2);
    assert(std::fabs(c1_ad.puppets[0].position.x - 10.0f) < 0.5f);
    assert(c1_ad.puppets[c2.local_global_index()].character == CharacterId::SashaNein);

    // 2. Client 2 moves independently to Milkman Conspiracy (MMI1)
    c2_ad.level_code = "MMI1";
    step_all(host, host_ad, c1, c1_ad, c2, c2_ad, 15);

    // Host & Client 1 despawn Client 2's puppet, but still see each other in CASA!
    assert(host_ad.puppets.size() == 1);
    assert(c1_ad.puppets.size() == 1);
    assert(c2_ad.puppets.empty());
    // Client 2 is automatically Area Host of MMI1 while Host remains Area Host of CASA
    assert(host.session().network_players()[0].is_area_host);
    assert(host.session().network_players()[c2.local_global_index()].is_area_host);

    // 3. Shared SavedProgression + SyncTable + Chat replicate even across different levels!
    c2.publish_saved_progression(SavedProgression{kPsiLevitation | kPsiClairvoyance, 18, 250, 0x04u});
    host.session().global_sync_table().set("gamemode", std::string("hide_and_seek"));
    c1.send_chat("Found a figment in Whispering Rock!");

    step_all(host, host_ad, c1, c1_ad, c2, c2_ad, 10);
    assert((host_ad.applied_saved.unlocked_powers & kPsiLevitation) != 0);
    assert((c1_ad.applied_saved.unlocked_powers & kPsiClairvoyance) != 0);
    assert(c1_ad.applied_saved.psi_rank == 18);
    assert(std::get<std::string>(*c2.session().global_sync_table().get("gamemode")) == "hide_and_seek");
    assert(!c2.chat_log().empty() && c2.chat_log().back().text == "Found a figment in Whispering Rock!");

    host.stop();
    c1.stop();
    c2.stop();

    // Everything that happened is in the log, without a name or what was said
    for (const auto* ad : {&host_ad, &c1_ad, &c2_ad}) {
        assert(ad->log.find("(left out)") != std::string::npos);
        assert(ad->log.find("joined the game!") != std::string::npos || ad != &host_ad);
        for (const char* hidden : {"HostRaz", "ClientLili", "ClientSasha", "Found a figment"}) {
            assert(ad->log.find(hidden) == std::string::npos);
        }
    }

    std::cout << "All test_loopback_session (3-player live UDP loopback) assertions passed!\n";
    return 0;
}
