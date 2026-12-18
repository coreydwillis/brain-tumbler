#include "adapter/engine_adapter.h"
#include "mods/character_registry.h"
#include "mods/gamemode_manager.h"
#include "net/network_manager.h"
#include "sync/interpolator.h"

#include <cassert>
#include <chrono>
#include <cmath>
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
    std::vector<WorldEvent> queued_world_events;
    std::vector<WorldEvent> applied_world_events;
    std::vector<std::string> hud_messages;
    std::unordered_map<std::uint8_t, CharacterId> puppet_chars;
    std::unordered_map<std::uint8_t, std::string> puppet_names;

    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return level_code; }
    PlayerState read_local_player_state() const override { return local_state; }
    bool ensure_remote_puppet(std::uint8_t id, CharacterId c) override { puppet_chars[id] = c; return true; }
    void set_remote_puppet_name(std::uint8_t id, const std::string& n) override { puppet_names[id] = n; }
    void update_remote_puppet(std::uint8_t id, const PlayerState& s) override { puppet_chars[id] = s.character; }
    void despawn_remote_puppet(std::uint8_t id) override { puppet_chars.erase(id); puppet_names.erase(id); }
    void apply_saved_progression(const SavedProgression&) override {}
    void warp_to_level(const std::string& level) override { level_code = level; }
    bool set_local_character(CharacterId c) override { local_char = c; return true; }
    void show_hud_message(const std::string& msg) override { hud_messages.push_back(msg); }
    void set_cutscenes_enabled(bool enabled) override { cutscenes_enabled = enabled; }
    std::vector<WorldEvent> drain_local_world_events() override {
        auto out = queued_world_events;
        queued_world_events.clear();
        return out;
    }
    void apply_remote_world_event(const WorldEvent& ev) override {
        applied_world_events.push_back(ev);
    }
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
    // Client MUST inherit Host's Open-World cutscene rule (keep_cutscenes = false)
    assert(!c1_ad.cutscenes_enabled);
    // Late-joiner MUST have received the pre-existing global sync table key!
    auto banner = c1.session().global_sync_table().get("welcome_banner");
    assert(banner.has_value() && std::get<std::string>(*banner) == "Whispering Rock Lobby");

    // Host toggles Story Co-op cutscenes ON via /cutscenes on -> replicates to Client!
    assert(gm.handle_chat_command(host, &host_ad, "/cutscenes on"));
    assert(host_ad.cutscenes_enabled);
    for (int i = 0; i < 8; ++i) {
        host.tick(host_ad, 0.04f);
        c1.tick(c1_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    assert(c1_ad.cutscenes_enabled);
    // Toggle back OFF for Open-World mode -> replicates to Client!
    assert(gm.handle_chat_command(host, &host_ad, "/cutscenes off"));
    assert(!host_ad.cutscenes_enabled);
    for (int i = 0; i < 8; ++i) {
        host.tick(host_ad, 0.04f);
        c1.tick(c1_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    assert(!c1_ad.cutscenes_enabled);

    // WorldEvent synchronization: Client 1 opens a door & saves a puzzle flag + Host activates a goal
    c1_ad.queued_world_events.push_back(WorldEvent{WorldEventKind::SavedVar, "CA", "bGateOpened", "1", true});
    c1_ad.queued_world_events.push_back(WorldEvent{WorldEventKind::EntityMessage, "CAMA", "CampGate01", "Open", false});
    host_ad.queued_world_events.push_back(WorldEvent{WorldEventKind::GoalActivate, "", "BoydsMind", "", false});
    for (int i = 0; i < 8; ++i) {
        host.tick(host_ad, 0.04f);
        c1.tick(c1_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    assert(host.world_event_count() == 3);
    bool host_got_gate_flag = false;
    bool host_got_door_msg = false;
    for (const auto& ev : host_ad.applied_world_events) {
        if (ev.kind == WorldEventKind::SavedVar && ev.key == "bGateOpened" && ev.value == "1") host_got_gate_flag = true;
        if (ev.kind == WorldEventKind::EntityMessage && ev.key == "CampGate01" && ev.value == "Open") host_got_door_msg = true;
    }
    assert(host_got_gate_flag);
    assert(host_got_door_msg);
    bool c1_got_goal = false;
    for (const auto& ev : c1_ad.applied_world_events) {
        if (ev.kind == WorldEventKind::GoalActivate && ev.key == "BoydsMind") c1_got_goal = true;
    }
    assert(c1_got_goal);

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
    // Late-joining Client 2 MUST receive pre-existing SavedVar & GoalActivate world events!
    bool c2_got_gate_flag = false;
    bool c2_got_goal = false;
    for (const auto& ev : c2_ad.applied_world_events) {
        if (ev.kind == WorldEventKind::SavedVar && ev.key == "bGateOpened") c2_got_gate_flag = true;
        if (ev.kind == WorldEventKind::GoalActivate && ev.key == "BoydsMind") c2_got_goal = true;
    }
    assert(c2_got_gate_flag);
    assert(c2_got_goal);
    assert(c2.is_connected());
    assert(host_ad.puppet_chars[c1.local_global_index()] == CharacterId::SashaNein);
    assert(host_ad.puppet_names[c1.local_global_index()] == "LiliPlayer"); // Nametag preserved after /char swap!

    // Existing client (c1) MUST have received a HUD notification when c2 joined
    bool c1_saw_c2_join = false;
    for (const auto& m : c1_ad.hud_messages) {
        if (m.find("DogenPlayer joined") != std::string::npos) {
            c1_saw_c2_join = true;
            break;
        }
    }
    assert(c1_saw_c2_join);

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

    // Host MUST also receive its own Hide & Seek chat announcements on its local HUD
    bool host_saw_hs_banner = false;
    for (const auto& m : host_ad.hud_messages) {
        if (m.find("Seekers win!") != std::string::npos) {
            host_saw_hs_banner = true;
            break;
        }
    }
    assert(host_saw_hs_banner);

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

    // Test client-side host timeout & automatic puppet despawn when Host goes silent
    c1.set_peer_timeout_sec(0.5f);
    host.stop();
    for (int i = 0; i < 15; ++i) {
        c1.tick(c1_ad, 0.05f);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    assert(!c1.is_connected());
    assert(c1_ad.puppet_chars.empty());

    // Verify real Psychonauts character mesh paths & rig flags
    assert(CharacterRegistry::find_by_id(CharacterId::Raz).mesh_path == "characters/dartnew.plb");
    assert(CharacterRegistry::find_by_id(CharacterId::Raz).uses_raz_rig);
    assert(CharacterRegistry::find_by_id(CharacterId::SashaNein).mesh_path == "characters/sasha.plb");
    assert(CharacterRegistry::find_by_id(CharacterId::MillaVodello).mesh_path == "characters/milla.plb");
    assert(CharacterRegistry::find_by_id(CharacterId::FordCruller).mesh_path == "characters/janitor.plb");
    assert(CharacterRegistry::find_by_id(CharacterId::CoachOleander).mesh_path == "characters/coach.plb");
    assert(CharacterRegistry::find_by_id(CharacterId::BoydCooper).mesh_path == "characters/boyd.plb");
    assert(!CharacterRegistry::find_by_id(CharacterId::Lili).uses_raz_rig);

    // Verify angle wrapping (including negative deltas) and teleport snap in PuppetInterpolator
    assert(std::fabs(PuppetInterpolator::lerp_angle_deg(350.0f, 10.0f, 0.5f) - 360.0f) < 0.01f);
    assert(std::fabs(PuppetInterpolator::lerp_angle_deg(10.0f, 350.0f, 0.5f) - 0.0f) < 0.01f);
    assert(std::fabs(PuppetInterpolator::lerp_angle_deg(-170.0f, 170.0f, 0.5f) - (-180.0f)) < 0.01f);
    PuppetInterpolator interp;
    PlayerState s1{};
    s1.position = Vec3{0.0f, 0.0f, 0.0f};
    PlayerState s2{};
    s2.position = Vec3{5000.0f, 0.0f, 0.0f}; // > 1500 cm teleport -> must snap immediately!
    interp.push_snapshot(s1);
    interp.push_snapshot(s2);
    const PlayerState snapped = interp.sample(0.001f);
    assert(std::fabs(snapped.position.x - 5000.0f) < 0.01f);

    c1.stop();
    c2.stop();

    std::cout << "All test_gamemode_and_resilience assertions passed!\n";
    return 0;
}
