#include "adapter/engine_adapter.h"
#include "adapter/lua_bridge_script.h"
#include "core/config.h"
#include "core/profile_settings_sync.h"
#include "mods/character_registry.h"
#include "mods/gamemode_manager.h"
#include "net/network_manager.h"
#include "net/relay_server.h"
#include "sync/interpolator.h"
#include "ui/ingame_overlay_controller.h"

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <unordered_map>

namespace {

using namespace psycoop;

class MockAdapter final : public EngineAdapter {
public:
    std::string level_code = "CASA";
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
    PlayerState local_state{};
    SavedProgression saved_prog{};
    CharacterId local_char = CharacterId::Raz;
    bool cutscenes_enabled = true;
    std::vector<WorldEvent> queued_world_events;
    std::vector<WorldEvent> applied_world_events;
    std::vector<std::string> queued_collectibles;
    std::vector<std::string> played_sounds;
    std::vector<std::string> hud_messages;
    std::vector<std::string> executed_lua;
    bool controls_paused = false;
    std::string radio_status;
    std::unordered_map<std::uint8_t, RemotePuppetRole> puppet_roles;
    std::unordered_map<std::uint8_t, CharacterId> puppet_chars;
    std::unordered_map<std::uint8_t, std::string> puppet_names;

    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return level_code; }
    PlayerState read_local_player_state() const override { return local_state; }
    SavedProgression read_local_saved_progression() const override { return saved_prog; }
    bool ensure_remote_puppet(std::uint8_t id, CharacterId c) override { puppet_chars[id] = c; return true; }
    void set_remote_puppet_name(std::uint8_t id, const std::string& n) override { puppet_names[id] = n; }
    void update_remote_puppet(std::uint8_t id, const PlayerState& s) override { puppet_chars[id] = s.character; }
    void despawn_remote_puppet(std::uint8_t id) override { puppet_chars.erase(id); puppet_names.erase(id); }
    void apply_saved_progression(const SavedProgression&) override {}
    void warp_to_level(const std::string& level) override {
        if (std::exchange(mode_reload_requested, false)) {
            mode_next_level = level;
            mode_next_reads = 1;
        }
        level_code = level;
    }
    bool set_local_character(CharacterId c) override { local_char = c; return true; }
    void show_hud_message(const std::string& msg) override { hud_messages.push_back(msg); }
    void set_cutscenes_enabled(bool enabled) override { cutscenes_enabled = enabled; }
    void set_local_controls_paused(bool paused) override { controls_paused = paused; }
    void set_remote_puppet_role(std::uint8_t id, RemotePuppetRole role) override { puppet_roles[id] = role; }
    std::vector<std::string> drain_local_collected_entities() override {
        auto out = queued_collectibles;
        queued_collectibles.clear();
        return out;
    }
    void play_sound_cue(const std::string& cue) override { played_sounds.push_back(cue); }
    std::vector<WorldEvent> drain_local_world_events() override {
        auto out = queued_world_events;
        queued_world_events.clear();
        return out;
    }
    void apply_remote_world_event(const WorldEvent& ev) override {
        applied_world_events.push_back(ev);
    }
    bool execute_game_lua(const std::string& code) override {
        if (code == "__psycoop_fresh_story = 1") mode_reload_requested = true;
        executed_lua.push_back(code);
        return true;
    }
    std::string ask_game(const char*, const char* global) override {
        return std::string(global) == "__psycoop_radio_status" ? radio_status : "";
    }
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
    gm.set_random_roles(false);

    host.set_peer_timeout_sec(0.5f);
    host.configure_world_entry(true, false, "CASA");
    host.configure_coop_options(false, true, "");
    host_ad.level_code = "ST00"; // Simulates starting on opening title/menu screen

    assert(host.start_host(0, "HostRaz"));
    const std::uint16_t port = host.local_port();

    // Set global sync table BEFORE Client 1 joins to verify late-join snapshot!
    host.session().global_sync_table().set("welcome_banner", std::string("Whispering Rock Lobby"));
    host.tick(host_ad, 0.05f); // Drains dirty keys + auto-skips ST00 -> CASA!
    host.tick(host_ad, 0.05f); // Publish the new level before testing in-game effects.
    {
        auto& table = host.session().global_sync_table();
        GameModeFxState radio_fx;
        table.set("hostRadioAuto", true);
        table.set("hostRadio", next_radio_state(0, 3));
        host_ad.radio_status = "load_failed";
        tick_gamemode_effects(host, gm, host_ad, radio_fx);
        assert(radio_track(radio_state(table)) == 4 && radio_fx.radio_failed_tracks == 4);
        radio_fx.radio_next_poll = {};
        host_ad.radio_status = "playing";
        tick_gamemode_effects(host, gm, host_ad, radio_fx);
        assert(radio_fx.radio_failed_tracks == 4);
        radio_fx.radio_next_poll = {};
        host_ad.radio_status = "ended";
        tick_gamemode_effects(host, gm, host_ad, radio_fx);
        assert(radio_track(radio_state(table)) == 5 && radio_fx.radio_failed_tracks == 4);
        table.set("hostRadio", std::int64_t{0});
        table.set("hostRadioAuto", false);
    }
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

    // WorldEvent synchronization: Client 1 opens a door, saves a puzzle flag, breaks a crate,
    // picks up a shared Co-op inventory tool + Host activates a goal
    c1_ad.queued_world_events.push_back(WorldEvent{WorldEventKind::SavedVar, "CA", "bGateOpened", "1", true});
    c1_ad.queued_world_events.push_back(WorldEvent{WorldEventKind::EntityMessage, "CASA", "CampGate01", "Open", false});
    c1_ad.queued_world_events.push_back(WorldEvent{WorldEventKind::EntityDestroy, "CASA", "BreakableCrate07", "", false});
    c1_ad.queued_world_events.push_back(WorldEvent{WorldEventKind::InventoryItem, "CASA", "CobwebDuster", "Global.Props.CobwebDuster", false});
    host_ad.queued_world_events.push_back(WorldEvent{WorldEventKind::GoalActivate, "", "BoydsMind", "", false});
    for (int i = 0; i < 8; ++i) {
        host.tick(host_ad, 0.04f);
        c1.tick(c1_ad, 0.04f);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    assert(host.world_event_count() == 5);
    bool host_got_gate_flag = false;
    bool host_got_door_msg = false;
    bool host_got_broken_crate = false;
    bool host_got_shared_duster = false;
    for (const auto& ev : host_ad.applied_world_events) {
        if (ev.kind == WorldEventKind::SavedVar && ev.key == "bGateOpened" && ev.value == "1") host_got_gate_flag = true;
        if (ev.kind == WorldEventKind::EntityMessage && ev.key == "CampGate01" && ev.value == "Open") host_got_door_msg = true;
        if (ev.kind == WorldEventKind::EntityDestroy && ev.key == "BreakableCrate07") host_got_broken_crate = true;
        if (ev.kind == WorldEventKind::InventoryItem && ev.key == "CobwebDuster") host_got_shared_duster = true;
    }
    assert(host_got_gate_flag);
    assert(host_got_door_msg);
    assert(host_got_broken_crate);
    assert(host_got_shared_duster);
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
    GameModeFxState host_fx{};
    GameModeFxState c1_fx{};
    tick_gamemode_effects(host, gm, host_ad, host_fx);
    tick_gamemode_effects(c1, gm, c1_ad, c1_fx);
    host_ad.played_sounds.clear();
    c1_ad.played_sounds.clear();

    // The holder has a distinct nameplate role, which clears when the round ends.
    {
        auto& globals = host.session().global_sync_table();
        const auto guest = c1.local_global_index();
        globals.set("gamemode", std::string("hot_potato"));
        globals.set("roundState", static_cast<std::int64_t>(RoundState::Active));
        host.session().player_sync_table(guest).set("isSeeker", true);
        tick_gamemode_effects(host, gm, host_ad, host_fx);
        assert(host_ad.puppet_roles[guest] == RemotePuppetRole::Bomb);
        globals.set("roundState", static_cast<std::int64_t>(RoundState::Ended));
        tick_gamemode_effects(host, gm, host_ad, host_fx);
        assert(host_ad.puppet_roles[guest] == RemotePuppetRole::None);
        globals.set("gamemode", std::string("keep_away"));
        globals.set("roundState", static_cast<std::int64_t>(RoundState::Active));
        globals.set("crownHolderIdx", static_cast<std::int64_t>(guest));
        tick_gamemode_effects(host, gm, host_ad, host_fx);
        assert(host_ad.puppet_roles[guest] == RemotePuppetRole::Crown);
        globals.set("crownHolderIdx", static_cast<std::int64_t>(-1));
        tick_gamemode_effects(host, gm, host_ad, host_fx);
        assert(host_ad.puppet_roles[guest] == RemotePuppetRole::None);
        globals.set("gamemode", std::string("capture_brain"));
        globals.set("brain1Carrier", static_cast<std::int64_t>(guest));
        tick_gamemode_effects(host, gm, host_ad, host_fx);
        assert(host_ad.puppet_roles[guest] == RemotePuppetRole::Brain);
        globals.set("roundState", static_cast<std::int64_t>(RoundState::Ended));
        tick_gamemode_effects(host, gm, host_ad, host_fx);
        assert(host_ad.puppet_roles[guest] == RemotePuppetRole::None);
        globals.set("gamemode", std::string("hide_and_seek"));
        globals.set("roundState", static_cast<std::int64_t>(RoundState::Active));
        globals.set("seekerCensors", false);
        globals.set("roundState", static_cast<std::int64_t>(RoundState::Hiding));
        tick_gamemode_effects(host, gm, host_ad, host_fx);
        assert(host_ad.puppet_roles[guest] == RemotePuppetRole::HuntSeeker);
        globals.set("roundState", static_cast<std::int64_t>(RoundState::Active));
        tick_gamemode_effects(host, gm, host_ad, host_fx);
        assert(host_ad.puppet_roles[guest] == RemotePuppetRole::HuntSeeker);
        globals.set("seekerCensors", true);
        tick_gamemode_effects(host, gm, host_ad, host_fx);
        assert(host_ad.puppet_roles[guest] == RemotePuppetRole::Seeker);
        globals.set("roundState", static_cast<std::int64_t>(RoundState::Ended));
        tick_gamemode_effects(host, gm, host_ad, host_fx);
        assert(host_ad.puppet_roles[guest] == RemotePuppetRole::None);
        globals.set("seekerCensors", false);
        tick_gamemode_effects(host, gm, host_ad, host_fx);
        assert(host_ad.puppet_roles[guest] == RemotePuppetRole::None);
        host.session().player_sync_table(guest).set("isSeeker", false);
        globals.set("gamemode", std::string("coop"));
        globals.set("roundState", static_cast<std::int64_t>(RoundState::Waiting));
        host_ad.played_sounds.clear();
    }

    // Verify Co-op ModeHudPanel before switching modes
    {
        const ModeHudPanel coop_panel = build_mode_hud_panel(host, gm);
        assert(coop_panel.visible);
        assert(coop_panel.accent == ModeHudAccent::Lime);
        assert(coop_panel.title.find("CO-OP") != std::string::npos);
    }

    gm.set_tag_radius(50.0f);
    gm.start_hide_and_seek(host, &host_ad, "CASA", 0.2f, 60.0f);

    // Put hiders far away during hiding phase
    host_ad.local_state.position = Vec3{0.0f, 0.0f, 0.0f};
    c1_ad.local_state.position = Vec3{500.0f, 0.0f, 0.0f};
    c2_ad.local_state.position = Vec3{600.0f, 0.0f, 0.0f};

    bool host_was_frozen_during_hide = false;
    for (int i = 0; i < 10; ++i) {
        host.tick(host_ad, 0.04f);
        gm.tick(host, 0.04f, &host_ad);
        c1.tick(c1_ad, 0.04f);
        c2.tick(c2_ad, 0.04f);
        tick_gamemode_effects(host, gm, host_ad, host_fx);
        tick_gamemode_effects(c1, gm, c1_ad, c1_fx);
        if (host_ad.controls_paused) host_was_frozen_during_hide = true;
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    assert(host_was_frozen_during_hide);
    assert(!host_ad.controls_paused); // Unfrozen once Seeking begins!
    assert(c2_ad.level_code == "CASA"); // Warped by host!
    assert(gm.round_state(host) == RoundState::Active);

    // Verify Hide & Seek ModeHudPanel shows distinct role accents (Red for Seeker, Cyan for Hider)
    // and that the Psychic Radar hides opposing teams during active Hide & Seek!
    {
        const ModeHudPanel hp = build_mode_hud_panel(host, gm);
        const ModeHudPanel cp = build_mode_hud_panel(c1, gm);
        assert(hp.accent == ModeHudAccent::Red);
        assert(cp.accent == ModeHudAccent::Cyan);
        assert(hp.title.find("HIDE & SEEK") != std::string::npos);
        assert(!hp.scoreboard_lines.empty());
        assert(!hp.show_radar); // Seeker must NOT see Hiders on radar!
        assert(cp.show_radar);  // Hider c1 sees fellow Hider c2, NOT Seeker host!
        assert(cp.radar_blips.size() == 1);
        assert(cp.radar_blips[0].label == "DogenPlayer");
    }

    // Host Seeker tags both hiders -> earns +100 each + +150 Seeker win bonus = 350 pts, 1 win!
    c1_ad.local_state.position = Vec3{10.0f, 0.0f, 0.0f};
    c2_ad.local_state.position = Vec3{20.0f, 0.0f, 0.0f};
    for (int i = 0; i < 10; ++i) {
        host.tick(host_ad, 0.04f);
        gm.tick(host, 0.04f, &host_ad);
        c1.tick(c1_ad, 0.04f);
        c2.tick(c2_ad, 0.04f);
        tick_gamemode_effects(host, gm, host_ad, host_fx);
        tick_gamemode_effects(c1, gm, c1_ad, c1_fx);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    assert(gm.round_state(host) == RoundState::Ended);
    assert(std::get<std::string>(*c1.session().global_sync_table().get("winner")) == "SEEKERS");
    assert(std::get<std::int64_t>(*host.session().player_sync_table(0).get("score")) == 350);
    assert(std::get<std::int64_t>(*host.session().player_sync_table(0).get("wins")) == 1);
    assert(std::get<std::int64_t>(*host.session().player_sync_table(0).get("tags")) == 2);

    // Verify native Psychonauts sound cues fired (GoalAppear, AlertDefault, PsiBlast, YouWin)
    auto has_sfx = [](const std::vector<std::string>& sfx, const std::string& name) {
        for (const auto& s : sfx) {
            if (s == name) return true;
        }
        return false;
    };
    assert(has_sfx(host_ad.played_sounds, "GoalAppear"));
    assert(has_sfx(host_ad.played_sounds, "AlertDefault"));
    assert(has_sfx(host_ad.played_sounds, "PsiBlast"));
    assert(has_sfx(host_ad.played_sounds, "YouWin"));

    // Host MUST also receive its own Hide & Seek chat announcements on its local HUD
    bool host_saw_hs_banner = false;
    for (const auto& m : host_ad.hud_messages) {
        if (m.find("Seekers win") != std::string::npos) {
            host_saw_hs_banner = true;
            break;
        }
    }
    assert(host_saw_hs_banner);

    // --- Test Figment Hunt: collectible point race (+10 Figment, +15 First Find, +25 Rare -> 50 goal win) ---
    gm.start_figment_hunt(host, &host_ad, "CASA", 60.0f, 50);
    gm.tick(host, 20.1f);   // everyone waits for the rest to load in
    gm.tick(host, 3.1f);    // GO
    for (int i = 0; i < 20; ++i) {   // until the countdown is off the screen
        host.tick(host_ad, 0.25f);
        c1.tick(c1_ad, 0.25f);
        c2.tick(c2_ad, 0.25f);
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    c1_ad.queued_collectibles.push_back("Figment_001"); // +10 + 15 First Find = 25
    c1_ad.queued_collectibles.push_back("PsiCard_002"); // +25 = 50 -> Champion!
    for (int i = 0; i < 12; ++i) {
        host.tick(host_ad, 0.04f);
        gm.tick(host, 0.04f);
        c1.tick(c1_ad, 0.04f);
        c2.tick(c2_ad, 0.04f);
        tick_gamemode_effects(host, gm, host_ad, host_fx);
        tick_gamemode_effects(c1, gm, c1_ad, c1_fx);
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    assert(gm.round_state(host) == RoundState::Ended);
    assert(std::get<std::int64_t>(*host.session().player_sync_table(c1.local_global_index()).get("score")) == 50);
    assert(std::get<std::int64_t>(*host.session().player_sync_table(c1.local_global_index()).get("wins")) == 1);
    assert(std::get<std::string>(*host.session().global_sync_table().get("winner")) == "LiliPlayer");
    {
        const ModeHudPanel hunt_panel = build_mode_hud_panel(c1, gm);
        assert(hunt_panel.title.find("FIGMENT HUNT") != std::string::npos);
        assert(hunt_panel.accent == ModeHudAccent::Gold);
        assert(hunt_panel.center_alert.find("LiliPlayer") != std::string::npos);
    }
    assert(has_sfx(c1_ad.played_sounds, "YouWin"));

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

    // Test clean Host quit -> immediate Client disconnect, puppet despawn, and return to Main Menu!
    // (test_host_migration covers another player taking over)
    host.set_host_migration(false);
    host.tick(host_ad, 0.05f);
    c1.tick(c1_ad, 0.05f);
    c1.set_peer_timeout_sec(0.5f);
    host.stop();
    for (int i = 0; i < 15; ++i) {
        c1.tick(c1_ad, 0.05f);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    assert(!c1.is_connected());
    assert(c1_ad.puppet_chars.empty());
    assert(c1_ad.level_code == "STMU");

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

    // --- Test animation path normalization with #seq punch retriggering & backslash cleanup ---
    assert(normalize_raz_anim_path("Anims\\DartNew\\Melee\\Chop1.jan#14") == "Anims/DartNew/Melee/Chop1.jan#14");
    assert(normalize_raz_anim_path("run.jan") == "anims/dartnew/run.jan");
    assert(normalize_raz_anim_path("..\\evil.jan").empty());

    // Password prompts and retries over the real loopback PsyNet directory and relay.
    {
        RelayServer relay;
        assert(relay.start(0));
        const auto port = relay.local_port();
        MockAdapter rhost_ad;
        MockAdapter rcli_ad;
        CoopNetworkManager rhost;
        CoopNetworkManager rcli;
        rhost.set_lan_broadcast_enabled(false);
        rhost.configure_relay("127.0.0.1", port, "LOCK-CAMP");
        rhost.configure_lobby_options("Locked Camp", "relay-test-password", false);
        assert(rhost.start_host(0, "LockedHost"));
        assert(rcli.start_client_via_relay("127.0.0.1", port, "LOCK-CAMP", "RelayGuest"));

        auto poll_join = [&] {
            for (int i = 0; i < 150 && !rcli.is_connected() && !rcli.needs_password_prompt(); ++i) {
                relay.poll_once();
                rhost.tick(rhost_ad, 0.05f);
                relay.poll_once();
                rcli.tick(rcli_ad, 0.05f);
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
            }
        };
        poll_join();
        assert(!rcli.is_connected());
        assert(rcli.needs_password_prompt());
        assert(rcli.last_disconnect_reason().find("Password required") != std::string::npos);

        assert(rcli.submit_retry_password("incorrect", rcli_ad));
        poll_join();
        assert(!rcli.is_connected());
        assert(rcli.needs_password_prompt());
        assert(rcli.last_disconnect_reason().find("Incorrect server password") != std::string::npos);

        assert(rcli.submit_retry_password("relay-test-password", rcli_ad));
        poll_join();
        assert(rcli.is_connected());
        assert(!rcli.needs_password_prompt());
    }

    // Online bans go by ID, and by the name a player asks for, so banning a "(2)" still keeps them out.
    {
        RelayServer relay;
        assert(relay.start(0));
        const auto port = relay.local_port();
        MockAdapter bhost_ad;
        MockAdapter first_ad;
        MockAdapter second_ad;
        MockAdapter retry_ad;
        CoopNetworkManager bhost;
        CoopNetworkManager first;
        CoopNetworkManager second;
        CoopNetworkManager retry;
        bhost.set_lan_broadcast_enabled(false);
        bhost.configure_relay("127.0.0.1", port, "BAN-CAMP");
        assert(bhost.start_host(0, "BanHost"));

        auto poll = [&](CoopNetworkManager& joiner, MockAdapter& joiner_ad) {
            for (int i = 0; i < 150 && !joiner.is_connected() && joiner.last_disconnect_reason().empty(); ++i) {
                relay.poll_once();
                bhost.tick(bhost_ad, 0.04f);
                relay.poll_once();
                joiner.tick(joiner_ad, 0.04f);
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        };

        assert(first.start_client_via_relay("127.0.0.1", port, "BAN-CAMP", "Twin"));
        poll(first, first_ad);
        assert(first.is_connected());
        assert(second.start_client_via_relay("127.0.0.1", port, "BAN-CAMP", "Twin"));
        poll(second, second_ad);
        assert(second.is_connected());

        assert(bhost.kick_player("Twin (2)", "", bhost_ad, true));
        for (const auto& m : bhost_ad.hud_messages) assert(m.find("goes by name") == std::string::npos);

        assert(retry.start_client_via_relay("127.0.0.1", port, "BAN-CAMP", "Twin"));
        poll(retry, retry_ad);
        assert(!retry.is_connected());
        assert(retry.last_disconnect_reason().find("Banned") != std::string::npos);
    }

    // --- Test PsyNet Open-Source Relay (Host <-> Relay <-> Client by Room Code) + Client Join Host Level + F12 Exit ---
    {
        RelayServer relay;
        assert(relay.start(0));
        const std::uint16_t rport = relay.local_port();

        MockAdapter rhost_ad;
        MockAdapter rcli_ad;
        rhost_ad.level_code = "BVES";
        rcli_ad.level_code = "STMU"; // Client boots on Main Menu with stale local start_level="MMI1"

        CoopNetworkManager rhost;
        CoopNetworkManager rcli;
        rhost.set_lan_broadcast_enabled(false);
        rhost.configure_world_entry(true, false, "BVES");
        rhost.configure_coop_options(false, true, "");
        rhost.configure_relay("127.0.0.1", rport, "CAMP-99");
        assert(rhost.start_host(0, "RelayHost"));

        rcli.configure_world_entry(true, false, "MMI1"); // Must be ignored in favor of Host's BVES!
        assert(rcli.start_client_via_relay("127.0.0.1", rport, "CAMP-99", "RelayClient"));

        for (int i = 0; i < 25; ++i) {
            relay.poll_once();
            rhost.tick(rhost_ad, 0.05f);
            relay.poll_once();
            rcli.tick(rcli_ad, 0.05f);
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        assert(rcli.is_connected());
        assert(rcli_ad.level_code == "BVES"); // Client joined Host's level, NOT stale MMI1!

        // Test Psychic Waypoint Ping (F5), Quick Emote (F4), Live Gamemode Cycle (F11),
        // Real UDP RTT Ping (KeepAlive pong), Co-op Radar, and Low-HP Teammate Alert
        rhost_ad.local_state.position = Vec3{100.0f, 0.0f, 200.0f};
        rhost_ad.local_state.health = 2; // Low HP (<= 3 out of 12) -> triggers teammate alert on rcli!
        rcli_ad.local_state.position = Vec3{400.0f, 0.0f, 200.0f};
        GameModeManager rgm;
        rgm.set_random_roles(false);
        CoopHotkeyState hk_host{};
        CoopHotkeyState hk{};

        // Host presses F5 (Ping) and F4 (Quick Emote) and F11 (Cycle Mode)
        hk_host.process(false, false, false, false, false, rhost, rhost_ad, false, &rgm, false, 0.05f,
                        true, true, true);
        assert(rgm.current_mode(rhost) == GameMode::HideAndSeek);
        // Visit the remaining modes before returning to Co-op.
        for (int c = 0; c < static_cast<int>(GameModeManager::kBuiltinModes) - 1; ++c) {
            hk_host.process(false, false, false, false, false, rhost, rhost_ad, false, &rgm, false, 0.05f,
                            false, false, false);
            hk_host.process(false, false, false, false, false, rhost, rhost_ad, false, &rgm, false, 0.05f,
                            false, false, true);
        }
        assert(rgm.current_mode(rhost) == GameMode::Coop);

        // Advance > 2.5s so KeepAlive ping/pong RTT completes and pings/emotes/low-HP propagate
        for (int i = 0; i < 35; ++i) {
            relay.poll_once();
            rhost.tick(rhost_ad, 0.1f);
            relay.poll_once();
            rcli.tick(rcli_ad, 0.1f);
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
        assert(!rcli.active_pings().empty());
        assert(rcli.active_pings()[0].sender_name == "RelayHost");
        assert(rcli.session().network_players()[0].ping_ms > 0);
        {
            const ModeHudPanel rpanel = build_mode_hud_panel(rcli, rgm);
            assert(rpanel.show_radar);
            bool saw_teammate_blip = false;
            bool saw_ping_blip = false;
            for (const auto& b : rpanel.radar_blips) {
                if (b.is_ping) saw_ping_blip = true;
                else if (b.label == "RelayHost") saw_teammate_blip = true;
            }
            assert(saw_teammate_blip);
            assert(saw_ping_blip);
            const auto roster = build_coop_roster_lines(rcli, rgm);
            bool saw_ms = false;
            for (const auto& line : roster) {
                if (line.find("ms") != std::string::npos) saw_ms = true;
            }
            assert(saw_ms);
            bool saw_low_hp = false;
            bool saw_emote = false;
            for (const auto& m : rcli_ad.hud_messages) {
                if (m.find("low on mental health") != std::string::npos) saw_low_hp = true;
                if (m == std::string("[RelayHost] ") + CoopNetworkManager::emote_wheel_slot(0).chat_msg) saw_emote = true;
            }
            assert(saw_low_hp);
            assert(saw_emote);
        }

        // Test F12 2-tap Leave Multiplayer -> disconnects cleanly & returns to STMU Main Menu
        hk.process(false, false, false, false, false, rcli, rcli_ad, false, nullptr, true, 0.05f);
        assert(rcli.is_connected()); // First tap asks for confirmation
        assert(hk.leave_confirm_sec > 4.0f);
        hk.process(false, false, false, false, false, rcli, rcli_ad, false, nullptr, false, 0.05f);
        hk.process(false, false, false, false, false, rcli, rcli_ad, false, nullptr, true, 0.05f);
        assert(!rcli.is_connected()); // Second tap cleanly disconnects!
        assert(rcli_ad.level_code == "STMU"); // Returned cleanly to Main Menu!

        // Test character-switch cooldown, randomized spawn cues, hurt/emote/land anims & action-matched SFX
        for (const auto& cdef : CharacterRegistry::builtins()) {
            assert(!cdef.sfx_spawn_lines.empty());
            for (const auto& cue : cdef.sfx_spawn_lines) assert(!cue.empty());
            assert(!cdef.sfx_jump.empty());
            assert(!cdef.sfx_attack.empty());
            assert(!cdef.sfx_land.empty());
            assert(!cdef.sfx_hurt.empty());
            assert(cdef.sfx_attack != "Bacon");
            assert(cdef.sfx_jump != "ConfusionGrenadePin");
            assert(cdef.sfx_jump != "ShieldReady");
            if (!cdef.uses_raz_rig) {
                assert(!cdef.npc_idle_anim.empty());
                assert(!cdef.npc_move_anim.empty());
                // Some wildlife rigs have only locomotion and idle animations.
                if (cdef.id <= CharacterId::Chops) {
                    assert(!cdef.npc_jump_anim.empty());
                    assert(!cdef.npc_action_anim.empty());
                    assert(!cdef.npc_hurt_anim.empty());
                    assert(!cdef.npc_emote_anim.empty());
                }
            }
            const std::string lcmd = format_set_local_char_lua(cdef);
            assert(lcmd.find("__psycoop_set_local_char(") != std::string::npos);
            assert(lcmd.find("; __psycoop_set_local_char_extra(") != std::string::npos);
            const std::string pcmd = format_ensure_puppet_lua(1, cdef);
            assert(pcmd.find("__psycoop_ensure_puppet(1,") != std::string::npos);
            assert(pcmd.find("; __psycoop_set_puppet_extra(1,") != std::string::npos);
            if (cdef.id == CharacterId::Linda) {
                assert(cdef.visual_scale < 1.0f);
                char scale[64];
                std::snprintf(scale, sizeof(scale), ", %.3f); ", cdef.visual_scale);
                assert(lcmd.find(std::string(scale) + "__psycoop_set_local_char_extra(") != std::string::npos);
                assert(pcmd.find(std::string(scale) + "__psycoop_set_puppet_extra(") != std::string::npos);
            }
        }
        {
            MockAdapter cd_ad;
            CoopNetworkManager cd_host;
            assert(cd_host.start_host(0, "CooldownTester"));
            const CharacterId first = cd_host.cycle_local_character(cd_ad);
            assert(first == CharacterId::Lili);
            assert(cd_host.character_switch_cooldown_remaining() > 2.0f);
            // Immediate second switch must be blocked by cooldown
            const CharacterId blocked = cd_host.cycle_local_character(cd_ad);
            assert(blocked == CharacterId::Lili);
            // Advance past 2.5s cooldown -> switch succeeds
            cd_host.tick(cd_ad, 3.0f);
            assert(cd_host.character_switch_cooldown_remaining() == 0.0f);
            const CharacterId second = cd_host.cycle_local_character(cd_ad);
            assert(second == CharacterId::Dogen);
            cd_host.stop();
        }

        // Test Host-quit cleanup unfreezes controls, resets to Raz, and does NOT re-warp out of STMU
        {
            MockAdapter hq_host_ad;
            MockAdapter hq_cli_ad;
            hq_host_ad.level_code = "CAMA";
            hq_cli_ad.level_code = "CAMA";
            CoopNetworkManager hq_host;
            CoopNetworkManager hq_cli;
            hq_cli.configure_world_entry(true, false, "CAMA");
            hq_host.configure_host_migration(false);
            assert(hq_host.start_host(0, "QuitHost"));
            assert(hq_cli.start_client("localhost", hq_host.local_port(), "QuitClient"));
            for (int i = 0; i < 10; ++i) {
                hq_host.tick(hq_host_ad, 0.04f);
                hq_cli.tick(hq_cli_ad, 0.04f);
                std::this_thread::sleep_for(std::chrono::milliseconds(3));
            }
            assert(hq_cli.is_connected());
            hq_cli_ad.controls_paused = true;
            hq_cli_ad.local_char = CharacterId::FordCruller;
            hq_host.stop(); // Broadcasts PeerDisconnect(0)
            for (int i = 0; i < 6; ++i) {
                hq_cli.tick(hq_cli_ad, 0.04f);
                std::this_thread::sleep_for(std::chrono::milliseconds(3));
            }
            assert(!hq_cli.is_connected());
            assert(!hq_cli_ad.controls_paused);
            assert(hq_cli_ad.local_char == CharacterId::Raz);
            assert(hq_cli_ad.level_code == "STMU"); // Must remain in Main Menu, NOT re-warp to CAMA!
        }

        // --- Test bare port-string rejection in UdpTransport::resolve_ipv4 ---
        assert(UdpTransport::resolve_ipv4("27779").empty());
        assert(UdpTransport::resolve_ipv4("127.0.0.1") == "127.0.0.1");

        // --- Test PuppetInterpolator shortest-angle wrap, teleport snap, and damped jitter extrapolation ---
        {
            PuppetInterpolator interp;
            PlayerState s0{};
            s0.position = Vec3{0.0f, 0.0f, 0.0f};
            s0.velocity = Vec3{300.0f, 0.0f, 0.0f};
            s0.rotation_deg = Vec3{0.0f, 350.0f, 0.0f};
            interp.push_snapshot(s0);

            PlayerState s1 = s0;
            s1.position = Vec3{10.0f, 0.0f, 0.0f};
            s1.rotation_deg = Vec3{0.0f, 10.0f, 0.0f};
            interp.push_snapshot(s1);

            const PlayerState mid = interp.sample(1.0f / 60.0f);
            assert(mid.position.x > 4.5f && mid.position.x < 5.5f);
            // Shortest angle from 350 -> 10 wraps forward through 360/0 (mid = 360)
            assert(std::fabs(mid.rotation_deg.y - 360.0f) < 0.5f);

            // Brief 40ms jitter past snapshot interval gently dead-reckons with damped velocity (never freezes)
            const PlayerState extrap = interp.sample(0.05f);
            assert(extrap.position.x > 10.5f && extrap.position.x < 25.0f);

            // Large teleport (> 1500 cm) snaps immediately
            PlayerState warp = s1;
            warp.position = Vec3{5000.0f, 0.0f, 0.0f};
            interp.push_snapshot(warp);
            const PlayerState snapped = interp.sample(0.0f);
            assert(std::fabs(snapped.position.x - 5000.0f) < 0.1f);
        }

        // --- Test 3 New Competitive Modes (King of the Mind, Mental Race) and Censor Seekers + Co-op Features ---
        {
            MockAdapter mhost_ad;
            MockAdapter mcli_ad;
            mhost_ad.level_code = "CAMA";
            mcli_ad.level_code = "CAMA";
            mhost_ad.local_state.position = Vec3{0.0f, 0.0f, 0.0f};
            mcli_ad.local_state.position = Vec3{120.0f, 0.0f, 0.0f};

            CoopNetworkManager mhost;
            CoopNetworkManager mcli;
            mhost.set_lan_broadcast_enabled(false);
            assert(mhost.start_host(0, "ModeHost"));
            assert(mcli.start_client("127.0.0.1", mhost.local_port(), "ModeClient"));

            auto pump_both = [&](int steps, float dt = 0.04f) {
                for (int i = 0; i < steps; ++i) {
                    mhost.tick(mhost_ad, dt);
                    mcli.tick(mcli_ad, dt);
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                }
            };
            pump_both(15);
            assert(mcli.is_connected());

            // 1. Co-op Discovery Feed (PSI Rank + Power unlock announcements) & Psychic Rally (F4)
            mhost_ad.saved_prog.psi_rank = 3;
            mhost_ad.saved_prog.unlocked_powers = kPsiPyrokinesis;
            pump_both(16, 0.05f); // >= 0.5s so progression poll fires & replicates SavedDelta
            bool saw_rank_msg = false;
            bool saw_pyro_msg = false;
            for (const auto& m : mcli_ad.hud_messages) {
                if (m.find("reached PSI Rank 3") != std::string::npos) saw_rank_msg = true;
                if (m.find("unlocked Pyrokinesis") != std::string::npos) saw_pyro_msg = true;
            }
            assert(saw_rank_msg);
            assert(saw_pyro_msg);

            mhost.send_quick_emote(mhost_ad);
            pump_both(8, 0.04f);
            bool saw_rally_host = false;
            bool saw_rally_cli = false;
            for (const auto& m : mhost_ad.hud_messages) {
                if (m.find("Psychic Rally") != std::string::npos) saw_rally_host = true;
            }
            for (const auto& m : mcli_ad.hud_messages) {
                if (m.find("Psychic Rally") != std::string::npos) saw_rally_cli = true;
            }
            assert(saw_rally_host);
            assert(saw_rally_cli);
            bool saw_remote_emote_lua = false;
            for (const auto& lc : mcli_ad.executed_lua) {
                if (lc.find("__psycoop_remote_emote_fx(0") != std::string::npos) {
                    saw_remote_emote_lua = true;
                }
            }
            assert(saw_remote_emote_lua);

            // 2. King of the Mind: beacon radar blip, contested (nobody scores), solo (+10/s), score-goal victory
            GameModeManager mgm;
            mgm.set_random_roles(false);
            mgm.start_king_of_the_mind(mhost, &mhost_ad, "CAMA", 60.0f, 30);
            pump_both(6);
            assert(mgm.current_mode(mcli) == GameMode::KingOfTheMind);
            assert(mgm.round_state(mcli) == RoundState::Active);
            {
                const ModeHudPanel kpanel = build_mode_hud_panel(mcli, mgm);
                assert(kpanel.title.find("KING OF THE MIND") != std::string::npos);
                assert(kpanel.progress_fraction >= 0.0f && kpanel.progress_fraction <= 1.0f);
                assert(kpanel.progress_label.find("KING ") != std::string::npos);
                assert(kpanel.local_rank_index >= 0);
                assert(!kpanel.hotkey_strip.empty());
                bool saw_koth_blip = false;
                for (const auto& b : kpanel.radar_blips) {
                    if (b.is_ping && b.label == "KING") saw_koth_blip = true;
                }
                assert(saw_koth_blip);
            }
            // Both players stand inside zone 0 (0,0,0) -> contested, so nobody scores
            mgm.tick(mhost, 1.1f);
            pump_both(5);
            assert(read_sync_bool(mcli.session().global_sync_table(), "kothContested"));
            assert(read_sync_int(mcli.session().player_sync_table(0), "score") == 0);
            assert(read_sync_int(mcli.session().player_sync_table(1), "score") == 0);
            // Client leaves zone -> Host scores +10/s solo until reaching goal (30 pts)
            mcli_ad.local_state.position = Vec3{900.0f, 0.0f, 0.0f};
            pump_both(4);
            for (int s = 0; s < 3; ++s) {
                mgm.tick(mhost, 1.05f);
            }
            pump_both(6);
            assert(mgm.round_state(mcli) == RoundState::Ended);
            assert(read_sync_str(mcli.session().global_sync_table(), "winner") == "ModeHost");
            assert(read_sync_int(mcli.session().player_sync_table(0), "wins") >= 1);

            // 3. Mental Race: 5-checkpoint circuit + cyan CP radar blip + +100 finish bonus
            mhost_ad.local_state.position = Vec3{0.0f, 0.0f, 0.0f};
            mcli_ad.local_state.position = Vec3{0.0f, 0.0f, 0.0f};
            pump_both(4);
            mgm.start_mental_race(mhost, &mhost_ad, "CAMA", 120.0f);
            mgm.tick(mhost, 0.1f);    // the start line
            mgm.tick(mhost, 3.1f);    // GO
            pump_both(20, 0.25f);     // until the countdown is off the screen
            assert(mgm.current_mode(mcli) == GameMode::MentalRace);
            assert(mgm.round_state(mcli) == RoundState::Active);
            {
                const ModeHudPanel rmpanel = build_mode_hud_panel(mcli, mgm);
                assert(rmpanel.progress_fraction == 0.0f);
                assert(rmpanel.progress_label == "CP 0/5");
                assert(rmpanel.local_rank_index >= 0);
                bool saw_cp_blip = false;
                for (const auto& b : rmpanel.radar_blips) {
                    if (b.is_ping && b.label == "CP1") saw_cp_blip = true;
                }
                assert(saw_cp_blip);
            }
            // Client visits all 5 checkpoints sequentially
            for (int cp = 0; cp < GameModeManager::kRaceCheckpointCount; ++cp) {
                const std::string pfx = "raceCp" + std::to_string(cp);
                const auto& gst = mcli.session().global_sync_table();
                mcli_ad.local_state.position = Vec3{
                    static_cast<float>(read_sync_double(gst, pfx + "X")),
                    static_cast<float>(read_sync_double(gst, pfx + "Y")),
                    static_cast<float>(read_sync_double(gst, pfx + "Z")),
                };
                pump_both(4);
                mgm.tick(mhost, 0.1f);
                pump_both(4);
            }
            assert(mgm.round_state(mcli) == RoundState::Active);   // the host has 20 seconds to finish too
            mgm.tick(mhost, 20.1f);
            pump_both(4);
            assert(mgm.round_state(mcli) == RoundState::Ended);
            assert(read_sync_str(mcli.session().global_sync_table(), "winner") == "ModeClient");
            assert(read_sync_int(mcli.session().player_sync_table(1), "checkpoint") == 5);
            assert(read_sync_int(mcli.session().player_sync_table(1), "score") == 225);

            // 4. Hide & Seek with Seekers who look like Censors, who get their own look back at the end
            mhost.set_local_character(CharacterId::Lili, &mhost_ad);
            mhost_ad.local_state.position = Vec3{10.0f, 0.0f, 10.0f};
            mcli_ad.local_state.position = Vec3{900.0f, 0.0f, 10.0f};
            pump_both(4);
            mgm.set_random_roles(false);
            GameModeFxState fx_host{};
            for (const bool censors : {false, true}) {
                mgm.set_setting(mhost, GameModeManager::HideCensors, censors ? 1.0f : 0.0f);
                mgm.set_mode(mhost, GameMode::HideAndSeek);   // so the host seeks each time
                mgm.start_hide_and_seek(mhost, &mhost_ad, "CAMA", 5.0f, 60.0f);
                assert(read_sync_bool(mhost.session().player_sync_table(0), "isSeeker"));
                tick_gamemode_effects(mhost, mgm, mhost_ad, fx_host);
                assert(mhost.effective_character_for_player(0) == CharacterId::Lili);   // not while they wait
                mgm.tick(mhost, 5.1f);
                assert(mgm.round_state(mhost) == RoundState::Active);
                pump_both(6);
                tick_gamemode_effects(mhost, mgm, mhost_ad, fx_host);
                const CharacterId look = censors ? CharacterId::Censor : CharacterId::Lili;
                assert(mhost.effective_character_for_player(0) == look && mcli.effective_character_for_player(0) == look);
                assert(mhost.effective_character_for_player(1) != CharacterId::Censor);
                assert(!censors || mhost_ad.local_char == CharacterId::Censor);
            }
            mgm.stop_round(mhost, &mhost_ad);
            pump_both(4);
            tick_gamemode_effects(mhost, mgm, mhost_ad, fx_host);
            assert(mhost_ad.local_char == CharacterId::Lili);

            // 5. Interactive In-Game Chat Box, Slash Console (F3 / '/'), Autocomplete & Quick-Action Menu (F2)
            {
                InGameOverlayController ov;
                ChatOverlayState chat_st{};
                QuickMenuOverlayState menu_st{};
                auto press_and_release = [&](auto set_key_fn) {
                    OverlayKeySnapshot down{};
                    set_key_fn(down);
                    ov.tick(down, 0.016f, mhost, mgm, mhost_ad, chat_st, menu_st);
                    OverlayKeySnapshot up{};
                    ov.tick(up, 0.016f, mhost, mgm, mhost_ad, chat_st, menu_st);
                };
                auto type_text = [&](const std::string& s) {
                    for (char c : s) {
                        press_and_release([&](OverlayKeySnapshot& k) {
                            if (c >= 'a' && c <= 'z') k.letters[static_cast<std::size_t>(c - 'a')] = true;
                            else if (c >= 'A' && c <= 'Z') { k.shift = true; k.letters[static_cast<std::size_t>(c - 'A')] = true; }
                            else if (c >= '0' && c <= '9') k.digits[static_cast<std::size_t>(c - '0')] = true;
                            else if (c == ' ') k.space = true;
                            else if (c == '/') k.slash = true;
                            else if (c == '!') { k.shift = true; k.digits[1] = true; }
                        });
                    }
                };

                // Open Chat via '/' -> pre-filled with "/" and locks local controls!
                press_and_release([](OverlayKeySnapshot& k) { k.slash = true; });
                assert(ov.is_chat_open());
                assert(ov.locks_controls());
                assert(ov.current_input() == "/");
                tick_gamemode_effects(mhost, mgm, mhost_ad, fx_host, ov.locks_controls());
                assert(mhost_ad.controls_paused);

                // Tab autocomplete "/ch" -> "/char ", then "sa" + Tab -> "/char sasha", Enter -> switches character!
                mhost.set_character_switch_cooldown_sec(0.0f);
                type_text("ch");
                press_and_release([](OverlayKeySnapshot& k) { k.tab = true; });
                assert(ov.current_input() == "/char ");
                type_text("sa");
                press_and_release([](OverlayKeySnapshot& k) { k.tab = true; });
                assert(ov.current_input() == "/char sasha");
                press_and_release([](OverlayKeySnapshot& k) { k.enter = true; });
                assert(!ov.is_chat_open());
                assert(!ov.locks_controls());
                assert(mhost.local_character() == CharacterId::SashaNein);
                tick_gamemode_effects(mhost, mgm, mhost_ad, fx_host, ov.locks_controls());
                assert(!mhost_ad.controls_paused);

                // Open Chat via F3, send regular chat message -> arrives in client's chat_log()!
                press_and_release([](OverlayKeySnapshot& k) { k.f3 = true; });
                assert(ov.is_chat_open());
                type_text("Hi!");
                assert(ov.current_input() == "Hi!");
                press_and_release([](OverlayKeySnapshot& k) { k.enter = true; });
                pump_both(6);
                bool saw_chat = false;
                for (const auto& entry : mcli.chat_log()) {
                    if (entry.text == "Hi!") saw_chat = true;
                }
                assert(saw_chat);

                // History recall (Up arrow recalls "Hi!") + /help & /invite slash commands
                press_and_release([](OverlayKeySnapshot& k) { k.f3 = true; });
                press_and_release([](OverlayKeySnapshot& k) { k.up = true; });
                assert(ov.current_input() == "Hi!");
                press_and_release([](OverlayKeySnapshot& k) { k.escape = true; });
                assert(!ov.is_chat_open());

                mhost_ad.hud_messages.clear();
                assert(mgm.handle_chat_command(mhost, &mhost_ad, "/help"));
                assert(mgm.handle_chat_command(mhost, &mhost_ad, "/invite"));
                bool saw_help = false, saw_invite = false;
                for (const auto& hm : mhost_ad.hud_messages) {
                    if (hm.find("Player: /players") != std::string::npos) saw_help = true;
                    if (hm.find("Hosting LAN on UDP:") != std::string::npos) saw_invite = true;
                }
                assert(saw_help && saw_invite);

                // Tab cycling through /char random and the full roster and /warp <levels> + live TAB preview hint, ghost suffix & chips
                press_and_release([](OverlayKeySnapshot& k) { k.f3 = true; });
                type_text("/char ");
                assert(chat_st.hint_line.find("TAB -> /char random") != std::string::npos);
                assert(chat_st.ghost_suffix == "random");
                assert(chat_st.autocomplete_matches.size() == 5);
                assert(chat_st.autocomplete_index == 0);
                press_and_release([](OverlayKeySnapshot& k) { k.tab = true; });
                assert(ov.current_input() == "/char random");
                const auto choices = CharacterRegistry::builtins().size() + 1; // Includes "random".
                assert(chat_st.hint_line.find("TAB CYCLE (1/" + std::to_string(choices) + ")") != std::string::npos);
                assert(!chat_st.autocomplete_matches.empty() && chat_st.autocomplete_index >= 0);
                press_and_release([](OverlayKeySnapshot& k) { k.tab = true; });
                assert(ov.current_input() == "/char raz");
                press_and_release([](OverlayKeySnapshot& k) { k.escape = true; });

                press_and_release([](OverlayKeySnapshot& k) { k.f3 = true; });
                type_text("/warp ");
                press_and_release([](OverlayKeySnapshot& k) { k.tab = true; });
                assert(ov.current_input() == "/warp " + WorldRegistry::builtins().at(0).short_alias);
                press_and_release([](OverlayKeySnapshot& k) { k.tab = true; });
                assert(ov.current_input() == "/warp " + WorldRegistry::builtins().at(1).short_alias);
                press_and_release([](OverlayKeySnapshot& k) { k.escape = true; });

                // Open Quick-Action Menu via F2 -> verify subtitle, shortcut badges, 1-9 instant pick & Enter execution
                press_and_release([](OverlayKeySnapshot& k) { k.f2 = true; });
                assert(ov.is_menu_open());
                assert(ov.locks_controls());
                assert(!menu_st.items.empty());
                assert(menu_st.shortcuts.size() == menu_st.items.size());
                assert(menu_st.section_breaks.size() == menu_st.items.size());
                bool saw_section_break = false;
                for (const auto& sb : menu_st.section_breaks) {
                    if (!sb.empty()) { saw_section_break = true; break; }
                }
                assert(saw_section_break);
                assert(menu_st.title.find("HOSTING") == 0 && menu_st.tabs.size() == 7 && !menu_st.subtitle.empty());
                const auto tab = [&] { return menu_st.tabs[static_cast<std::size_t>(menu_st.tab_index)]; };
                // Invite Friends is first. Without an online room, its page says how friends can join.
                assert(menu_st.items[0] == "Invite Friends...");
                press_and_release([](OverlayKeySnapshot& k) { k.enter = true; });
                assert(tab() == "INVITE" && menu_st.items[0] == "How Friends Can Join" && menu_st.shortcuts[0] == "LOCAL GAME");
                press_and_release([](OverlayKeySnapshot& k) { k.left = true; });
                // Right goes to INVITE, then CHARACTER, which has Next Character. Digit keys stay free for the game.
                assert(tab() == "PLAY");
                press_and_release([](OverlayKeySnapshot& k) { k.right = true; });
                press_and_release([](OverlayKeySnapshot& k) { k.right = true; });
                assert(tab() == "CHARACTER");
                press_and_release([](OverlayKeySnapshot& k) { k.down = true; });
                const CharacterId before_char = mhost.local_character();
                press_and_release([](OverlayKeySnapshot& k) { k.enter = true; });
                assert(mhost.local_character() != before_char);
                // The Match page has Next Mode
                press_and_release([](OverlayKeySnapshot& k) { k.right = true; });
                press_and_release([](OverlayKeySnapshot& k) { k.right = true; });
                press_and_release([](OverlayKeySnapshot& k) { k.right = true; });
                assert(tab() == "MATCH");
                int cycle_idx = -1;
                for (std::size_t idx = 0; idx < menu_st.items.size(); ++idx) {
                    if (menu_st.items[idx].find("Next Mode") != std::string::npos) {
                        cycle_idx = static_cast<int>(idx);
                        break;
                    }
                }
                assert(cycle_idx >= 0);
                for (int step = 0; step < cycle_idx; ++step) {
                    press_and_release([](OverlayKeySnapshot& k) { k.down = true; });
                }
                assert(ov.selected_menu_index() == cycle_idx);
                const GameMode before_mode = mgm.current_mode(mhost);
                press_and_release([](OverlayKeySnapshot& k) { k.enter = true; });
                assert(mgm.current_mode(mhost) != before_mode);

                // A mode's own settings show up above it, and the cursor stays on what was picked.
                assert(menu_st.items[static_cast<std::size_t>(ov.selected_menu_index())].find("Next Mode") != std::string::npos);
                mgm.set_mode(mhost, GameMode::HotPotato);
                press_and_release([](OverlayKeySnapshot&) {});
                assert(menu_st.items[static_cast<std::size_t>(ov.selected_menu_index())].find("Next Mode") != std::string::npos);

                // If the picked entry goes away, Enter doesn't run the one that took its place.
                {
                    for (int n = 0; n < 40 && menu_st.items[static_cast<std::size_t>(ov.selected_menu_index())].find("First Fuse") == std::string::npos; ++n) {
                        press_and_release([](OverlayKeySnapshot& k) { k.up = true; });
                    }
                    assert(menu_st.items[static_cast<std::size_t>(ov.selected_menu_index())].find("First Fuse") != std::string::npos);
                    mgm.set_mode(mhost, GameMode::FreezeTag);
                    press_and_release([](OverlayKeySnapshot&) {});
                    const auto items = menu_st.items;
                    const int at = ov.selected_menu_index();
                    press_and_release([](OverlayKeySnapshot& k) { k.enter = true; });
                    assert(ov.is_menu_open() && menu_st.items == items && ov.selected_menu_index() == at);
                    assert(mgm.current_mode(mhost) == GameMode::FreezeTag);
                    mgm.set_mode(mhost, GameMode::HotPotato);
                    press_and_release([](OverlayKeySnapshot&) {});
                }

                // Holding Down scrolls.
                {
                    OverlayKeySnapshot held{};
                    held.down = true;
                    const int from = ov.selected_menu_index();
                    for (int n = 0; n < 15; ++n) ov.tick(held, 0.04f, mhost, mgm, mhost_ad, chat_st, menu_st);
                    ov.tick(OverlayKeySnapshot{}, 0.04f, mhost, mgm, mhost_ad, chat_st, menu_st);
                    assert(ov.selected_menu_index() != from);
                }

                // Choose Gamemode opens a list. Picking one goes back to Play for Start Round.
                press_and_release([](OverlayKeySnapshot& k) { k.right = true; });
                press_and_release([](OverlayKeySnapshot& k) { k.right = true; });
                assert(tab() == "PLAY");
                for (int n = 0; n < 12 && menu_st.items[static_cast<std::size_t>(ov.selected_menu_index())].find("Choose a Mode") == std::string::npos; ++n) {
                    press_and_release([](OverlayKeySnapshot& k) { k.down = true; });
                }
                press_and_release([](OverlayKeySnapshot& k) { k.enter = true; });
                assert(ov.is_mode_picker_open() && menu_st.items.size() == GameModeManager::kBuiltinModes);
                assert(ov.locks_controls());
                press_and_release([](OverlayKeySnapshot& k) { k.up = true; });
                press_and_release([](OverlayKeySnapshot& k) { k.enter = true; });
                assert(!ov.is_mode_picker_open() && ov.is_menu_open() && ov.menu_page() == 0);
                assert(mgm.current_mode(mhost) == GameMode::FreezeTag);
                press_and_release([](OverlayKeySnapshot& k) { k.f2 = true; });
                assert(!ov.is_menu_open());
                assert(!ov.locks_controls());

                // Verify v0.9.68 UI polish: Roster (N/16) header + [YOU] highlight + Freeze Tag progress bar
                {
                    const auto rlines = build_coop_roster_lines(mhost, mgm);
                    assert(!rlines.empty() && rlines[0].find("(2/16)") != std::string::npos);
                    bool saw_you = false;
                    for (const auto& rl : rlines) {
                        if (rl.find("[YOU]") != std::string::npos) saw_you = true;
                    }
                    assert(saw_you);
                    mgm.start_freeze_tag(mhost, &mhost_ad, "CAMA", 150.0f);
                    const ModeHudPanel ft_panel = build_mode_hud_panel(mhost, mgm);
                    assert(ft_panel.progress_fraction >= 0.0f && ft_panel.progress_fraction <= 1.0f);
                    assert(ft_panel.progress_label.find("TIME ") == 0);
                }

                // Psychic Crown, Psychic Merit Badges & Smart Lobby Ready-Check
                {
                    mgm.stop_round(mhost, &mhost_ad);
                    mhost.set_friendly_fire(false, &mhost_ad);
                    assert(!mhost.friendly_fire());

                    // 1. Smart Lobby Ready-Check: Host starts -> HUD shows Ready-Check -> Guest marks Ready -> auto-starts!
                    GameModeRules long_round = mgm.rules();
                    long_round.score_goal = 500;
                    mgm.configure_rules(long_round);
                    assert(mgm.handle_chat_command(mhost, &mhost_ad, "/mode crown"));
                    assert(mgm.current_mode(mhost) == GameMode::PsychicCrown);
                    assert(mgm.handle_chat_command(mhost, &mhost_ad, "/readycheck 15"));
                    assert(mgm.is_ready_check_active());
                    mgm.tick(mhost, 0.1f, &mhost_ad);
                    {
                        const ModeHudPanel rc_panel = build_mode_hud_panel(mhost, mgm);
                        assert(rc_panel.center_alert.find("READY CHECK") != std::string::npos);
                    }
                    // Simulate Guest confirming Ready on host's player_sync_table -> auto-launches Psychic Crown + countdown!
                    mhost.session().player_sync_table(1).set("ready", true);
                    mgm.tick(mhost, 0.1f, &mhost_ad);
                    assert(!mgm.is_ready_check_active());
                    assert(mgm.round_state(mhost) == RoundState::Active);
                    assert(mhost.countdown_seconds_left() >= 2);
                    assert(mhost.friendly_fire()); // The mode turns PvP on for the round

                    // Drain countdown while keeping peer heartbeats fresh & moving players apart
                    mhost_ad.level_code = "CAMA";
                    mcli_ad.level_code = "CAMA";
                    mhost_ad.local_state.position = Vec3{0.0f, 0.0f, 0.0f};
                    mcli_ad.local_state.position = Vec3{2000.0f, 0.0f, 0.0f};
                    mhost_ad.local_state.health = 100;
                    mcli_ad.local_state.health = 100;
                    for (int k = 0; k < 20; ++k) {
                        mhost.tick(mhost_ad, 0.25f);
                        mcli.tick(mcli_ad, 0.25f);
                        std::this_thread::sleep_for(std::chrono::milliseconds(3));
                    }

                    // 2. The crown is worth more the longer it's held, and touching the holder takes it.
                    const auto& mg = mhost.session().global_sync_table();
                    const auto settle = [&] {
                        for (int k = 0; k < 10; ++k) {
                            mhost.tick(mhost_ad, 0.05f);
                            mcli.tick(mcli_ad, 0.05f);
                            std::this_thread::sleep_for(std::chrono::milliseconds(5));
                        }
                    };
                    assert(read_sync_int(mg, "crownHolderIdx", 0) == -1);
                    mhost_ad.local_state.position = Vec3{static_cast<float>(read_sync_double(mg, "crownX")),
                                                         static_cast<float>(read_sync_double(mg, "crownY")),
                                                         static_cast<float>(read_sync_double(mg, "crownZ"))};
                    mcli_ad.local_state.position = mhost_ad.local_state.position;
                    mcli_ad.local_state.position.x += 5000.0f;
                    settle();
                    mgm.tick(mhost, 0.1f, &mhost_ad);
                    assert(read_sync_int(mg, "crownHolderIdx", -1) == 0 && read_sync_int(mg, "crownValue") == 25);
                    for (int t = 0; t < 36; ++t) {
                        mhost.tick(mhost_ad, 0.05f);
                        mcli.tick(mcli_ad, 0.05f);
                        mgm.tick(mhost, 1.0f, &mhost_ad);
                    }
                    assert(read_sync_int(mg, "crownValue") == 70);
                    assert(read_sync_int(mhost.session().player_sync_table(0), "score") == 5 * 36);
                    assert(GameModeManager::has_player_merit(mhost, 0, MeritId::Untouchable));
                    assert(build_mode_hud_panel(mhost, mgm).subtitle.find("WORTH 70") != std::string::npos);
                    assert(build_coop_status_line(mhost, mgm).find("70PT") != std::string::npos);
                    mgm.set_setting(mhost, GameModeManager::CrownStep, 50.0f);
                    mgm.tick(mhost, 0.1f, &mhost_ad);
                    assert(read_sync_int(mg, "crownValue") == 150);   // and no more than that
                    mcli_ad.local_state.position = mhost_ad.local_state.position;
                    settle();
                    mgm.tick(mhost, 0.1f, &mhost_ad);
                    assert(read_sync_int(mg, "crownHolderIdx", -1) == 1 && read_sync_int(mg, "crownValue") == 25);
                    assert(read_sync_int(mhost.session().player_sync_table(1), "score") == 150);
                    assert(GameModeManager::has_player_merit(mhost, 1, MeritId::FirstCatch));
                    assert(GameModeManager::has_player_merit(mhost, 1, MeritId::CrownThief));
                    assert(!GameModeManager::has_player_merit(mhost, 0, MeritId::CrownThief));

                    // Stopping the round puts Friendly Fire back
                    mgm.stop_round(mhost, &mhost_ad);
                    assert(!mhost.friendly_fire());

                    // 3. Psychic Merits & Roster Title commands (/merits, /title next, /title clear)
                    assert(GameModeManager::award_merit(mhost, 0, MeritId::CampLegend, &mhost_ad));
                    assert(!GameModeManager::award_merit(mhost, 0, MeritId::CampLegend, &mhost_ad)); // idempotent
                    assert(GameModeManager::count_player_merits(mhost, 0) >= 1);
                    assert(mgm.handle_chat_command(mhost, &mhost_ad, "/merits"));
                    assert(mgm.handle_chat_command(mhost, &mhost_ad, "/title camp_legend"));
                    {
                        const auto rlines = build_coop_roster_lines(mhost, mgm);
                        bool saw_title = false;
                        for (const auto& rl : rlines) {
                            if (rl.find("<Camp Legend>") != std::string::npos) saw_title = true;
                        }
                        assert(saw_title);
                    }
                    assert(mgm.handle_chat_command(mhost, &mhost_ad, "/title clear"));
                    assert(read_sync_str(mhost.session().player_sync_table(0), "meritTitle").empty());
                }
            }

            mcli.stop();
            mhost.stop();
        }

        // --- Test user Profile .ini parsing & Lua camera/sensitivity bridge ---
        {
            const auto tmp_prof = std::filesystem::temp_directory_path() / "brain_tumbler_test_profiles";
            std::error_code ec;
            std::filesystem::remove_all(tmp_prof, ec);
            std::filesystem::create_directories(tmp_prof / "Profile 1", ec);
            {
                std::ofstream ofs(tmp_prof / "Profile 1" / "Profile 1- Raz.ini");
                ofs << "[Global]\n"
                       "InvertCamVert=true\n"
                       "InvertCamHoriz=true\n"
                       "InvertFPCam=false\n"
                       "SmartCamera=false\n"
                       "EnableRumble=false\n"
                       "MouseSensitivity=0.850000\n"
                       "JoystickDeadzone=0.220000\n";
            }
            const LoadedProfileSettings ps = load_user_profile_settings({}, tmp_prof);
            assert(ps.found_profile);
            assert(ps.invert_cam_vert);
            assert(ps.invert_cam_horiz);
            assert(!ps.invert_fp_cam);
            assert(!ps.smart_camera);
            assert(!ps.enable_rumble);
            assert(std::fabs(ps.mouse_sensitivity - 0.85f) < 0.01f);
            assert(std::fabs(ps.joystick_deadzone - 0.22f) < 0.01f);
            const std::string lua_cmd = format_apply_profile_settings_lua(ps);
            assert(lua_cmd.find("SetCamInvertYaw(1)") != std::string::npos);
            assert(lua_cmd.find("SetCamInvertPitch(1)") != std::string::npos);
            assert(lua_cmd.find("SetCamFirstPersonInvertPitch(0)") != std::string::npos);
            assert(lua_cmd.find("EnableRumble(0)") != std::string::npos);
            std::filesystem::remove_all(tmp_prof, ec);
        }

        // --- Verify v0.9.719 polish & resilience invariants ---
        {
            // 1. Case-insensitive CoopConfig booleans & safe port fallback
            assert(parse_bool_str("TRUE", false) == true);
            assert(parse_bool_str("False", true) == false);
            assert(parse_bool_str("ON", false) == true);
            assert(parse_bool_str("Off", true) == false);
            assert(parse_port_str("0", 27777) == 27777);
            assert(parse_port_str("abc", 27777) == 27777);
            assert(parse_port_str("27888", 27777) == 27888);

            // 2. All Raz-rigged characters include bbvoice for Raz's signature taunt cue
            for (const auto& c : CharacterRegistry::builtins()) {
                if (c.uses_raz_rig) {
                    assert(c.voice_banks.find("bbvoice") != std::string::npos);
                }
            }

            // 3. /help, /?, /commands, and wildlife protection toggles (/passiveanimals, /peacefulanimals)
            CoopNetworkManager hnet;
            MockAdapter had;
            GameModeManager hgm;
            hgm.set_random_roles(false);
            assert(hnet.start_host(0, "Host"));
            assert(hgm.handle_chat_command(hnet, &had, "/help"));
            assert(hgm.handle_chat_command(hnet, &had, "/?"));
            assert(hgm.handle_chat_command(hnet, &had, "/commands"));
            assert(hnet.attack_passive_animals() == true);
            assert(hnet.peaceful_aggressive_animals() == false);
            assert(hgm.handle_chat_command(hnet, &had, "/passiveanimals off"));
            assert(hnet.attack_passive_animals() == false);
            assert(hgm.handle_chat_command(hnet, &had, "/protectanimals off"));
            assert(hnet.attack_passive_animals() == true);
            assert(hgm.handle_chat_command(hnet, &had, "/peacefulanimals on"));
            assert(hnet.peaceful_aggressive_animals() == true);
            assert(hgm.handle_chat_command(hnet, &had, "/peacefulanimals off"));
            assert(hnet.peaceful_aggressive_animals() == false);
            hnet.stop();

            // 4. v0.9.720: PsyNet NOTFOUND immediately returns client to Main Menu without looping
            {
                CoopNetworkManager nf_cli;
                MockAdapter nf_ad;
                assert(nf_cli.start_client_via_relay("127.0.0.1", relay.local_port(), "NO-SUCH-ROOM-999", "Guest"));
                for (int i = 0; i < 40 && nf_cli.role() != NetworkRole::Disconnected; ++i) {
                    relay.poll_once();
                    nf_cli.tick(nf_ad, 0.02f);
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                }
                assert(nf_cli.role() == NetworkRole::Disconnected);
                assert(nf_cli.last_disconnect_reason().find("PsyNet room not found") != std::string::npos);
            }

            // PsyNet lets a limited number of players from one address into a room. The next one waits
            // for a place, joins when somebody has left, and is told why when nobody does.
            {
                RelayServer relay;
                assert(relay.start(0));
                // This test fills routes, so keep unrelated per-address rate budgets from expiring on wall time.
                auto rate_clock = std::chrono::steady_clock::now();
                relay.set_limit_clock([&] { return rate_clock += std::chrono::seconds(2); });
                CoopNetworkManager busy_host, waits;
                MockAdapter busy_host_ad, waits_ad;
                busy_host.set_lan_broadcast_enabled(false);
                busy_host.configure_relay("127.0.0.1", relay.local_port(), "BUSY-1");
                assert(busy_host.start_host(0, "Host"));
                const auto run = [&](CoopNetworkManager& guest, MockAdapter& ad, int ticks, float dt, auto done) {
                    for (int i = 0; i < ticks && !done(); ++i) {
                        relay.poll_once();
                        busy_host.tick(busy_host_ad, 0.02f);
                        guest.tick(ad, dt);
                        std::this_thread::sleep_for(std::chrono::milliseconds(2));
                    }
                };
                run(waits, waits_ad, 50, 0.02f, [] { return false; });   // the room opens
                UdpTransport others;
                assert(others.bind(0));
                const auto fill = [&] {
                    std::string token;
                    const std::string prove = "PSYRELAY1|PROVE";
                    others.send_to(Endpoint{"127.0.0.1", relay.local_port()}, {prove.begin(), prove.end()});
                    for (int i = 0; i < 40 && token.empty(); ++i) {
                        relay.poll_once();
                        ReceivedDatagram d;
                        while (others.poll_receive(d)) {
                            const std::string s(d.payload.begin(), d.payload.end());
                            const std::string prefix = "PSYRELAY1|LIST_CHALLENGE|";
                            if (s.rfind(prefix, 0) == 0) {
                                token = s.substr(prefix.size());
                            }
                        }
                        if (token.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(2));
                    }
                    assert(!token.empty());
                    for (std::size_t i = 0; i < RelayServer::kMaxRoutesPerIpPerRoom; ++i) {
                        const std::string open = std::string("PSY2Q\x06") + "BUSY-1" + std::string(16, static_cast<char>('a' + i)) + token;
                        others.send_to(Endpoint{"127.0.0.1", relay.local_port()}, {open.begin(), open.end()});
                        relay.poll_once();
                    }
                };
                fill();
                assert(waits.start_client_via_relay("127.0.0.1", relay.local_port(), "BUSY-1", "Fifth"));
                run(waits, waits_ad, 200, 0.5f, [&] { return waits.role() == NetworkRole::Disconnected; });
                assert(waits.role() == NetworkRole::Disconnected);
                assert(waits.last_disconnect_reason().find("your internet connection") != std::string::npos);

                relay.set_route_quiet_time(std::chrono::milliseconds(300));
                fill();
                assert(waits.start_client_via_relay("127.0.0.1", relay.local_port(), "BUSY-1", "Fifth"));
                run(waits, waits_ad, 2000, 0.02f, [&] { return waits.is_connected(); });
                assert(waits.is_connected());
                waits.stop();
                busy_host.stop();
            }

            // 5. v0.9.720: Initial client connect timeout cleanly disconnects unreachable host
            {
                CoopNetworkManager to_cli;
                MockAdapter to_ad;
                assert(to_cli.start_client("127.0.0.1", 1, "TimeoutGuest"));
                for (int i = 0; i < 40 && to_cli.role() != NetworkRole::Disconnected; ++i) {
                    to_cli.tick(to_ad, 0.5f);
                }
                assert(to_cli.role() == NetworkRole::Disconnected);
                assert(to_cli.last_disconnect_reason().find("timed out") != std::string::npos);
            }
        }

        rhost.stop();
        relay.stop();
    }

    std::cout << "All test_gamemode_and_resilience assertions passed!\n";
    return 0;
}
