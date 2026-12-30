// Where the co-op story starts, and joining or leaving while the host is in the menu, in the opening
// movie or in a cutscene.
#include "adapter/engine_adapter.h"
#include "adapter/lua_bridge_script.h"
#include "core/coop_save_store.h"
#include "core/crash_note.h"
#include "core/frame_stack.h"
#include "core/mode_level_transition.h"
#include "core/log_tag.h"
#include "net/network_manager.h"
#include "mods/world_registry.h"

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

#if defined(__linux__)
#include <ucontext.h>
#endif

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace psycoop;
#define REQUIRE(x) do { if (!(x)) { std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {

struct Game final : EngineAdapter {
    std::string level = "STMU";
    mutable std::string next_level;
    mutable int next_level_reads = 0;
    bool simulate_same_level_load = false, ignore_next_reload = false, menu_open = false;
    std::vector<std::string> log; // what the game was asked to do, in order
    std::function<void()> movie;
    bool in_scene = false;
    PlayerState state{};
    Purse has{{}, true};
    Purse read_purse() const override { return has; }
    void set_purse(const std::array<std::int32_t, 4>& count, bool add) override {
        for (std::size_t i = 0; i < count.size(); ++i) has.count[i] = add ? has.count[i] + count[i] : count[i];
    }
    int teleports = 0;
    bool cutscenes = true, movie_allowed = false;
    std::vector<std::string> collected;
    std::vector<WorldEvent> events;
    std::vector<std::string> hud, remote_messages;

    bool initialize() override { return true; }
    void show_hud_message(const std::string& text) override { hud.push_back(text); }
    void shutdown() override {}
    std::string get_current_level_code() const override { return level; }
    std::string get_next_level_code() const override {
        if (!simulate_same_level_load) return next_level;
        if (next_level_reads > 0) {
            --next_level_reads;
            return next_level;
        }
        return std::exchange(next_level, {});
    }
    PlayerState read_local_player_state() const override { return state; }
    SavedProgression earned{}, applied{};
    std::vector<std::string> remote_items, remote_collectibles, applied_saved_vars;
    bool show_character = false;
    std::string places;
    SavedProgression read_local_saved_progression() const override { return earned; }
    void apply_remote_world_event(const WorldEvent& ev) override {
        if (ev.kind == WorldEventKind::SavedVar) applied_saved_vars.push_back(ev.key);
        if (ev.kind == WorldEventKind::InventoryItem) remote_items.push_back(ev.key);
        if (ev.kind == WorldEventKind::EntityMessage) remote_messages.push_back(ev.key + " " + ev.value);
    }
    void mark_remote_entity_collected(const std::string& name) override { remote_collectibles.push_back(name); }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return true; }
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression& p) override { applied = p; }
    void teleport_beside(const Vec3&, float, bool taken) override { teleports += taken ? 1 : 100; }
    bool said(const std::string& part) const {
        for (const auto& m : hud) if (m.find(part) != std::string::npos) return true;
        return false;
    }
    bool execute_game_lua(const std::string& code) override {
        if (code == "__psycoop_cutscene_character = 1") show_character = true;
        if (code.find("then __psycoop_set_places(") != std::string::npos) places = code.substr(code.rfind('('));
        if (code == "__psycoop_fresh_story = 1" && level != "STMU") log.push_back("fresh");
        return true;
    }
    void set_cutscenes_enabled(bool on) override { cutscenes = on; }
    void allow_story_movie() override { movie_allowed = true; }
    std::vector<std::string> drain_local_collected_entities() override { return std::exchange(collected, {}); }
    std::vector<WorldEvent> drain_local_world_events() override { return std::exchange(events, {}); }
    bool is_lua_ready() const override { return true; }
    bool is_in_cutscene() const override { return in_scene; }
    bool is_game_menu_open() const override { return menu_open; }
    void warp_to_level(const std::string& l) override {
        log.push_back("load " + l);
        if (simulate_same_level_load && level == l) {
            if (std::exchange(ignore_next_reload, false)) return;
            next_level = l;
            next_level_reads = 1;
        }
        level = l;
    }
    void stage_story(const std::vector<WorldEvent>& story) override {
        for (const auto& ev : story) log.push_back("save " + ev.key);
    }
    void play_story_intro_video() override {
        log.push_back("movie");
        if (movie) movie();
    }
};

using Log = std::vector<std::string>;

struct Player {
    Game game;
    CoopNetworkManager net;
    Player() {
        net.set_lan_broadcast_enabled(false);
        net.configure_world_entry(true, true, "CAMA");
        game.state.health = 10;
    }
    ~Player() { net.stop(); }
    bool joins(Player& host, const char* name) {
        net.configure_world_entry(true, true, "");
        return net.start_client("127.0.0.1", host.net.local_port(), name);
    }
};

void run(std::vector<Player*> players, int ticks, float dt = 0.04f) {
    for (int i = 0; i < ticks; ++i) {
        for (auto* p : players) p->net.tick(p->game, dt);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

void test_mode_map_reload() {
    Player host, guest;
    host.game.level = "CAMA";
    guest.game.level = "CAMA";
    REQUIRE(host.net.start_host(0, "Raz"));
    REQUIRE(guest.joins(host, "Lili"));
    run({&host, &guest}, 120);
    REQUIRE(host.net.publish_world_event({WorldEventKind::SavedVar, "CA", "bSeen", "1", true}));
    SavedProgression campaign;
    campaign.unlocked_powers = kPsiMarksmanship;
    host.net.publish_saved_progression(campaign);
    run({&host, &guest}, 100);
    host.game.log.clear();
    guest.game.log.clear();
    host.game.applied_saved_vars.clear();
    guest.game.applied_saved_vars.clear();
    host.game.simulate_same_level_load = guest.game.simulate_same_level_load = true;
    host.net.set_gamemode("freeroam");
    host.net.set_unlock_all_powers(true);
    run({&host, &guest}, 100);
    for (auto* player : {&host, &guest}) {
        REQUIRE((player->game.log == Log{"fresh", "load CAMA"}));
        REQUIRE(player->game.applied_saved_vars.empty());
        player->game.log.clear();
    }
    host.game.events.push_back({WorldEventKind::SavedVar, "CA", "bParty", "1", true});
    REQUIRE(host.net.publish_collected_entity("CAMA", "PartyCollectible"));
    REQUIRE(host.net.publish_world_event({WorldEventKind::GoalActivate, "CAMA", "PartyGoal", "", false}));
    run({&host, &guest}, 60);
    host.net.set_gamemode("tag");
    run({&host, &guest}, 100);
    REQUIRE(host.game.log.empty() && guest.game.log.empty());
    host.net.set_gamemode("coop");
    run({&host, &guest}, 100);
    for (auto* player : {&host, &guest}) {
        REQUIRE((player->game.log == Log{"save bSeen", "fresh", "load CAMA"}));
        REQUIRE(player->net.saved_progression().unlocked_powers == kPsiMarksmanship);
        REQUIRE(!player->net.entity_store().find("CAMA", hash_entity_name("PartyCollectible")));
        REQUIRE(!player->net.publish_world_event({WorldEventKind::SavedVar, "CA", "bSeen", "1", true}));
    }
    REQUIRE(host.net.publish_world_event({WorldEventKind::GoalActivate, "CAMA", "PartyGoal", "", false}));
}

void test_late_join_campaign_restore() {
    Player host, late;
    host.game.level = late.game.level = "CAMA";
    REQUIRE(host.net.start_host(0, "Raz"));
    run({&host}, 100);
    REQUIRE(host.net.publish_world_event({WorldEventKind::SavedVar, "CA", "bCampaign", "1", true}));
    SavedProgression campaign;
    campaign.unlocked_powers = kPsiTelekinesis;
    host.net.publish_saved_progression(campaign);
    REQUIRE(host.net.publish_collected_entity("CAMA", "CampaignOnly"));
    run({&host}, 30);
    host.game.simulate_same_level_load = true;
    host.net.set_gamemode("freeroam");
    host.net.set_unlock_all_powers(true);
    run({&host}, 100);
    REQUIRE(host.net.publish_collected_entity("CAMA", "PartyOnly"));
    REQUIRE(host.net.publish_world_event({WorldEventKind::SavedVar, "CA", "bPartyOnly", "1", true}));
    REQUIRE(late.joins(host, "Lili"));
    for (int i = 0; i < 200 && !late.net.is_connected(); ++i) run({&host, &late}, 1);
    REQUIRE(late.net.is_connected());
    late.game.simulate_same_level_load = true;
    late.game.log.clear();
    late.game.applied_saved_vars.clear();
    host.net.set_gamemode("coop");
    run({&host, &late}, 150);
    REQUIRE((late.game.log == Log{"save bCampaign", "fresh", "load CAMA"}));
    REQUIRE(late.net.saved_progression().unlocked_powers == kPsiTelekinesis);
    REQUIRE(late.net.entity_store().find("CAMA", hash_entity_name("CampaignOnly")));
    REQUIRE(!late.net.entity_store().find("CAMA", hash_entity_name("PartyOnly")));
    REQUIRE(!late.net.publish_world_event({WorldEventKind::SavedVar, "CA", "bCampaign", "1", true}));
}

void test_rejoin_campaign_restore() {
    Player host, guest;
    host.game.level = guest.game.level = "CAMA";
    guest.net.set_host_reconnect_timeout_sec(60.0f);
    REQUIRE(host.net.start_host(0, "Raz"));
    REQUIRE(guest.joins(host, "Lili"));
    run({&host, &guest}, 120);
    REQUIRE(host.net.publish_world_event({WorldEventKind::SavedVar, "CA", "bCampaign", "1", true}));
    SavedProgression campaign;
    campaign.unlocked_powers = kPsiTelekinesis;
    host.net.publish_saved_progression(campaign);
    REQUIRE(host.net.publish_collected_entity("CAMA", "CampaignOnly"));
    run({&host, &guest}, 80);
    host.game.simulate_same_level_load = guest.game.simulate_same_level_load = true;
    host.net.set_gamemode("freeroam");
    host.net.set_unlock_all_powers(true);
    run({&host, &guest}, 100);
    REQUIRE(host.net.publish_collected_entity("CAMA", "PartyOnly"));

    // Let each side detect the lost link, then allow the guest to reconnect.
    run({&host}, 48, 0.25f);
    run({&guest}, 48, 0.25f);
    REQUIRE(guest.net.is_reconnecting_to_host());
    for (int i = 0; i < 200 && !guest.net.is_connected(); ++i) run({&host, &guest}, 1);
    run({&host, &guest}, 120);
    REQUIRE(guest.net.is_connected());
    guest.game.log.clear();
    guest.game.applied_saved_vars.clear();
    host.net.set_gamemode("coop");
    run({&host, &guest}, 150);
    REQUIRE((guest.game.log == Log{"save bCampaign", "fresh", "load CAMA"}));
    REQUIRE(guest.net.saved_progression().unlocked_powers == kPsiTelekinesis);
    REQUIRE(guest.net.entity_store().find("CAMA", hash_entity_name("CampaignOnly")));
    REQUIRE(!guest.net.entity_store().find("CAMA", hash_entity_name("PartyOnly")));
}

void test_mode_map_reload_retry() {
    Player host;
    host.game.level = "CAMA";
    REQUIRE(host.net.start_host(0, "Raz"));
    run({&host}, 100);
    host.game.log.clear();
    host.game.simulate_same_level_load = true;
    host.game.menu_open = true;
    host.net.set_gamemode("freeroam");
    run({&host}, 100);
    REQUIRE(host.game.log.empty());
    host.game.menu_open = false;
    host.game.ignore_next_reload = true;
    run({&host}, 150);
    REQUIRE((host.game.log == Log{"fresh", "load CAMA", "fresh", "load CAMA"}));
}

void test_new_story() {
    {
        Player host;
        REQUIRE(host.net.start_host(0, "Raz"));
        run({&host}, 3);
        REQUIRE((host.game.log == Log{"movie", "load CAKC"}));
    }
    {
        Player host; // without the movie
        host.net.configure_coop_options(false, false, "");
        REQUIRE(host.net.start_host(0, "Raz"));
        run({&host}, 3);
        REQUIRE((host.game.log == Log{"load CAKC"}));
    }
    {
        Player host; // a world picked with every area open isn't the start of the story
        host.net.configure_world_entry(true, true, "MMI1");
        host.net.configure_story_wait(true);
        host.net.configure_coop_options(true, true, "");
        REQUIRE(host.net.start_host(0, "Raz"));
        run({&host}, 3);
        REQUIRE((host.game.log == Log{"load MMI1"}));
        REQUIRE(!host.net.story_waiting());
    }
    {
        Player host; // nor is another mode
        host.net.set_gamemode("freeroam");
        REQUIRE(host.net.start_host(0, "Raz"));
        run({&host}, 3);
        REQUIRE((host.game.log == Log{"load CAMA"}));
    }
}

void test_saved_story() {
    const auto dir = std::filesystem::temp_directory_path() / "psycoop_test_scenes";
    std::filesystem::remove_all(dir);
    {
        Player host; // leaves during the movie, before there's anything to save
        host.net.configure_coop_options(true, false, "slot1", dir.string());
        REQUIRE(host.net.start_host(0, "Raz"));
    }
    REQUIRE(!CoopSaveStore::exists(dir.string(), "slot1"));
    {
        Player host;
        host.net.configure_coop_options(true, false, "slot1", dir.string());
        REQUIRE(host.net.start_host(0, "Raz"));
        run({&host}, 3);
        REQUIRE(host.game.log.front() == "movie");
        WorldEvent seen;
        seen.scope = "CA";
        seen.key = "bFordIntroPlayed";
        seen.value = "1";
        seen.is_number = true;
        host.net.publish_world_event(seen);
        host.game.level = "CAJA";
        run({&host}, 3);
        // It saves every minute too, without a change of area
        seen.key = "bSeenLater";
        host.net.publish_world_event(seen);
        const auto kept = [&] {
            CoopSaveData now;
            return CoopSaveStore::load(dir.string(), "slot1", now) ? now.world_events.size() : 0;
        };
        const auto before = kept();
        run({&host}, 61, 1.0f);
        REQUIRE(kept() == before + 1);
        host.game.level = "STMU"; // back to the menu, and then out
        run({&host}, 1);
    }
    CoopSaveData saved;
    REQUIRE(CoopSaveStore::load(dir.string(), "slot1", saved) && saved.last_level == "CAJA");
    Player host;
    host.net.configure_coop_options(true, false, "slot1", dir.string());
    REQUIRE(host.net.start_host(0, "Raz"));
    run({&host}, 3);
    REQUIRE((host.game.log == Log{"save bFordIntroPlayed", "save bSeenLater", "load CAJA"}));
    REQUIRE(host.net.story_has_slot() && host.net.story_saved_at() > 0); // it saved on arriving
    // Someone who joins has the story before the level loads too
    Player guest;
    REQUIRE(guest.joins(host, "Lili"));
    run({&host, &guest}, 60);
    REQUIRE((guest.game.log == Log{"save bFordIntroPlayed", "save bSeenLater", "load CAJA"}));
    std::filesystem::remove_all(dir);
}

void test_join_during_movie() {
    Player host, guest;
    REQUIRE(host.net.start_host(0, "Raz"));
    REQUIRE(guest.joins(host, "Lili"));
    // The guest isn't kept waiting: it sees the movie too, and starts
    host.game.movie = [&] {
        REQUIRE(host.net.playing_movie());
        for (int i = 0; i < 900; ++i) {
            host.net.tick_without_game(0.1f);
            guest.net.tick(guest.game, 0.1f);
            if (i % 10 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        REQUIRE(guest.net.is_connected());
        REQUIRE((guest.game.log == Log{"movie", "load CAKC"}) && guest.game.movie_allowed);
    };
    run({&host}, 1);
    REQUIRE(!host.net.playing_movie());
    REQUIRE((host.game.log == Log{"movie", "load CAKC"}));
    run({&host, &guest}, 60);
    REQUIRE((guest.game.log == Log{"movie", "load CAKC"}) && !guest.net.waiting_for_host_level());
    // Once the host is in the story, a new player goes straight there
    Player late;
    REQUIRE(late.joins(host, "Boyd"));
    run({&host, &guest, &late}, 60);
    REQUIRE((late.game.log == Log{"load CAKC"}));
}

void test_waiting_room() {
    Player host, guest;
    host.net.configure_story_wait(true);
    REQUIRE(host.net.start_host(0, "Raz"));
    run({&host}, 3);
    REQUIRE((host.game.log == Log{"load CAMA"}) && host.net.story_waiting() && host.net.locked_map() == "CAMA");
    REQUIRE(!host.game.cutscenes);
    REQUIRE(guest.joins(host, "Lili"));
    run({&host, &guest}, 60);
    REQUIRE((guest.game.log == Log{"load CAMA"}) && guest.net.story_waiting() && !guest.game.cutscenes);

    // Nothing done here is part of the story
    host.game.collected = {"Arrowhead1"};
    guest.game.collected = {"Arrowhead2"};
    guest.game.events = {{WorldEventKind::SavedVar, "CA", "bFordIntroPlayed", "1", true}};
    run({&host, &guest}, 30);
    REQUIRE(host.net.entity_store().list_for_level("CAMA").empty() && host.net.world_event_count() == 0);
    REQUIRE(!host.net.save_coop_progress(&host.game));

    // One ready player isn't enough, and changing your mind stops the countdown
    REQUIRE(host.net.toggle_local_ready(host.game));
    run({&host, &guest}, 200);
    REQUIRE(host.net.story_waiting() && host.net.countdown_seconds_left() <= 0);
    REQUIRE(guest.net.toggle_local_ready(guest.game));
    run({&host, &guest}, 50);
    REQUIRE(host.net.countdown_seconds_left() > 0 && guest.net.countdown_seconds_left() > 0);
    REQUIRE(!guest.net.toggle_local_ready(guest.game));
    run({&host, &guest}, 200);
    REQUIRE(host.net.story_waiting() && host.net.countdown_seconds_left() == -1);
    REQUIRE(guest.net.toggle_local_ready(guest.game));

    // Everyone gets the movie at the same time, and nobody waits for the host's to end
    bool guest_saw_it = false;
    host.game.movie = [&] {
        for (int i = 0; i < 100; ++i) {
            host.net.tick_without_game(0.04f);
            guest.net.tick(guest.game, 0.04f);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        guest_saw_it = guest.game.level == "CAKC";
    };
    run({&host, &guest}, 300);
    const Log story{"load CAMA", "movie", "fresh", "load CAKC"};
    REQUIRE(guest_saw_it && host.game.log == story && guest.game.log == story);
    REQUIRE(!host.net.story_waiting() && !guest.net.story_waiting() && guest.net.locked_map().empty());
    REQUIRE(host.game.cutscenes && guest.game.cutscenes);
    REQUIRE(!host.net.local_ready() && !guest.net.local_ready());

    // From here it counts
    guest.game.collected = {"Arrowhead3"};
    run({&host, &guest}, 30);
    REQUIRE(host.net.entity_store().list_for_level("CAKC").size() == 1);
}

void test_start_without_everyone() {
    Player host, guest;
    host.net.configure_story_wait(true);
    host.net.configure_coop_options(false, false, "", "");
    REQUIRE(host.net.start_host(0, "Raz"));
    REQUIRE(guest.joins(host, "Lili"));
    run({&host, &guest}, 80);
    REQUIRE(!guest.net.start_story_now() && host.net.start_story_now());
    run({&host, &guest}, 300);
    const Log story{"load CAMA", "fresh", "load CAKC"}; // without the movie
    REQUIRE(host.game.log == story && guest.game.log == story);

    // Another mode ends the wait
    Player other;
    other.net.configure_story_wait(true);
    REQUIRE(other.net.start_host(0, "Raz"));
    run({&other}, 3);
    other.net.set_gamemode("tag");
    run({&other}, 3);
    REQUIRE(!other.net.story_waiting() && !other.net.start_story_now());
}

void test_host_leaves_waiting_room() {
    Player host, guest, third;
    for (auto* p : {&host, &guest, &third}) p->net.configure_story_wait(true);
    REQUIRE(host.net.start_host(0, "Raz"));
    REQUIRE(guest.joins(host, "Lili"));
    run({&host, &guest}, 80);
    run({&host, &guest}, 60);
    host.net.stop();
    run({&guest}, 60);
    REQUIRE(guest.net.role() == NetworkRole::Host && guest.net.story_waiting());
    REQUIRE(guest.net.toggle_local_ready(guest.game));
    run({&guest}, 300);
    REQUIRE((guest.game.log == Log{"load CAMA", "movie", "fresh", "load CAKC"}));
    {
        Player first, second; // the countdown ends with the host who started it
        for (auto* p : {&first, &second}) p->net.configure_story_wait(true);
        REQUIRE(first.net.start_host(0, "Raz"));
        REQUIRE(second.joins(first, "Lili"));
        run({&first, &second}, 140);
        first.net.set_hub_warp_portal(true, &first.game); // opens every world, but not from the waiting room
        run({&first, &second}, 20);
        for (auto* p : {&first, &second}) {
            REQUIRE(!p->net.goto_world("MMI1", p->game) && !p->net.enter_collective_unconscious(p->game));
            REQUIRE(!p->net.drop_world_portal("MMI1", p->game) && p->game.level == "CAMA");
        }
        first.net.start_story_now(&first.game);
        run({&first, &second}, 20);
        REQUIRE(second.net.countdown_seconds_left() > 0);
        first.net.stop();
        run({&second}, 120);
        REQUIRE(second.net.role() == NetworkRole::Host && second.net.story_waiting());
        REQUIRE(second.net.countdown_seconds_left() <= 0);
    }
}

void test_without_skip_intro() {
    Player host, guest; // the guest's game loads no level by itself, and walks in from New Game
    host.net.configure_story_wait(true);
    REQUIRE(host.net.start_host(0, "Raz"));
    guest.net.configure_world_entry(false, true, "");
    REQUIRE(guest.net.start_client("127.0.0.1", host.net.local_port(), "Lili"));
    run({&host, &guest}, 60);
    REQUIRE(guest.net.is_connected() && guest.game.log.empty());
    guest.game.level = "CAMA";
    run({&host, &guest}, 60);
    host.net.start_story_now(&host.game);
    run({&host, &guest}, 300);
    REQUIRE((guest.game.log == Log{"movie", "fresh", "load CAKC"}));
}

void test_campaign_party() {
    const auto dir = std::filesystem::temp_directory_path() / "brain_tumbler_campaign_party";
    std::filesystem::remove_all(dir);
    const auto powers = kPsiLevitation | kPsiTelekinesis;
    {
        Player host, guest;
        host.net.configure_coop_options(true, false, "slot1", dir.string());
        host.net.configure_cutscene_character(false); // on unless a player turns it off
        REQUIRE(host.net.start_host(0, "Raz"));
        run({&host}, 4);
        REQUIRE(guest.joins(host, "Lili"));
        run({&host, &guest}, 50);
        REQUIRE(guest.game.level == "CAKC" && guest.game.show_character && !host.game.show_character);
        REQUIRE(guest.game.applied.unlocked_powers == kPsiNone);
        REQUIRE(!guest.net.return_to_main_hub(guest.game));
        REQUIRE(!guest.net.drop_world_portal("CAMA", guest.game));
        REQUIRE(guest.game.level == "CAKC");
        host.game.earned.unlocked_powers = kPsiLevitation;
        guest.game.earned.unlocked_powers = kPsiTelekinesis;
        guest.game.collected.push_back("Figment01");
        WorldEvent item{};
        item.kind = WorldEventKind::InventoryItem;
        item.scope = "CAKC";
        item.key = "CobwebDuster";
        item.value = "global.collectibles.CobwebDuster";
        guest.game.events.push_back(item);
        run({&host, &guest}, 45);
        REQUIRE(host.net.saved_progression().unlocked_powers == powers);
        REQUIRE(guest.net.saved_progression().unlocked_powers == powers);
        REQUIRE((host.game.applied.unlocked_powers & kPsiTelekinesis) != 0);
        REQUIRE((guest.game.applied.unlocked_powers & kPsiLevitation) != 0);
        REQUIRE(host.game.remote_items == Log{"CobwebDuster"});
        REQUIRE(host.game.remote_collectibles == Log{"Figment01"});
        guest.game.in_scene = true;
        host.game.level = "CAJA";
        run({&host, &guest}, 50);
        REQUIRE(guest.game.level == "CAKC");
        REQUIRE(!host.net.teleport_to_teammate(host.game));
        REQUIRE(!host.net.teleport_to_player("Lili", host.game));
        REQUIRE(host.game.level == "CAJA");
        host.game.level = "CAMA";
        guest.game.in_scene = false;
        run({&host, &guest}, 60);
        REQUIRE(guest.game.level == "CAMA" && guest.game.log.back() == "load CAMA");
        REQUIRE(guest.game.applied.unlocked_powers == powers);
        guest.game.level = "MMI1"; // a guest took a different exit
        guest.game.events.push_back(WorldEvent{WorldEventKind::SavedVar, "MM", "bWrongWay", "1"});
        run({&host, &guest}, 60);
        REQUIRE(guest.game.level == "CAMA" && host.net.world_event_count() == 1);
        host.game.level = "CAKC";
        run({&host, &guest}, 60);
        REQUIRE(guest.game.level == "CAKC");
        REQUIRE(host.net.save_coop_progress(&host.game));
        // A side trip to another mode must never put a full party kit into the story slot.
        host.net.set_gamemode("freeroam");
        host.net.set_unlock_all_powers(true, &host.game);
        host.net.set_gamemode("coop");
        REQUIRE(!host.net.story_has_slot() && !host.net.save_coop_progress(nullptr, true));
    }
    {
        Player host, late;
        host.net.configure_coop_options(true, false, "slot1", dir.string());
        REQUIRE(host.net.start_host(0, "Raz"));
        run({&host}, 4);
        REQUIRE(host.game.log == Log{"load CAKC"});
        REQUIRE(late.joins(host, "Sasha"));
        run({&host, &late}, 60);
        REQUIRE(late.game.level == "CAKC" && late.game.applied.unlocked_powers == powers);
        REQUIRE(!late.game.remote_items.empty() && late.game.remote_items.back() == "CobwebDuster");
        REQUIRE(!late.game.remote_collectibles.empty() && late.game.remote_collectibles.back() == "Figment01");
    }
    std::filesystem::remove_all(dir);
}

// Story changes reach everyone however many come at once, and old ones aren't announced as news.
void test_many_story_changes() {
    Player host, guest;
    REQUIRE(host.net.start_host(0, "Raz"));
    run({&host}, 4);
    for (int i = 0; i < 40; ++i) host.net.publish_world_event({WorldEventKind::GoalActivate, "", "OldGoal" + std::to_string(i), ""});
    REQUIRE(guest.joins(host, "Lili"));
    run({&host, &guest}, 80);
    const auto told = [&](const std::string& text) {
        int n = 0;
        for (const auto& line : guest.game.hud) n += line.find(text) != std::string::npos;
        return n;
    };
    REQUIRE(guest.net.world_event_count() == 40 && told("Objective") == 0 && told("Caught up") == 1);
    host.net.publish_world_event({WorldEventKind::GoalActivate, "", "BoydsMind_02", ""});
    run({&host, &guest}, 20);
    REQUIRE(told("Objective: Boyds Mind 02") == 1);

    for (int i = 0; i < 100; ++i) {
        guest.game.events.push_back({WorldEventKind::SavedVar, "CA", "bFlag" + std::to_string(i), "1", true});
    }
    for (int i = 0; i < 1500 && host.net.world_event_count() < 141; ++i) {
        run({&host, &guest}, 1);
        std::this_thread::sleep_for(std::chrono::milliseconds(10)); // the limit goes by the real clock
    }
    REQUIRE(host.net.world_event_count() == 141);

    // With no room left, broken objects make way for the story, and doors only after them
    host.net.publish_world_event({WorldEventKind::EntityMessage, "CAKC", "Gate", "Open"});
    for (std::size_t i = 0; i < CoopSaveStore::kMaxWorldEvents; ++i) {
        host.net.publish_world_event({WorldEventKind::EntityDestroy, "CAKC", "Crate" + std::to_string(i), ""});
    }
    REQUIRE(host.net.world_event_count() == CoopSaveStore::kMaxWorldEvents);
    REQUIRE(host.net.publish_world_event({WorldEventKind::SavedVar, "CA", "bNew", "1", true}));
    REQUIRE(host.net.world_event_count() == CoopSaveStore::kMaxWorldEvents);
    guest.net.stop();
    Player late;
    late.game.level = "CAKC";
    REQUIRE(late.joins(host, "Milla"));
    run({&host, &late}, 400);
    REQUIRE(late.net.world_event_count() == CoopSaveStore::kMaxWorldEvents);
    REQUIRE(late.game.remote_messages == std::vector<std::string>{"Gate Open"});
    late.net.stop();
    host.net.stop();
}

// Exercise the network handoff for every registered map, including night variants.
// The stand-in checks level requests, not puzzles or the actual game assets.
void check_destinations(std::size_t first) {
    Player host, guest;
    REQUIRE(host.net.start_host(0, "Raz"));
    run({&host}, 4);
    REQUIRE(guest.joins(host, "Lili"));
    run({&host, &guest}, 50);
    const auto& worlds = WorldRegistry::builtins();
    for (auto i = first; i < worlds.size() && i < first + 8; ++i) {
        const auto& world = worlds[i];
        host.game.level = world.code;
        run({&host, &guest}, 12, 0.2f);
        REQUIRE(guest.game.level == world.code);
        REQUIRE(host.net.session().network_players()[1].level_code == world.code);
    }
}

void test_campaign_destinations() {
    // Simulated time runs faster than the real-time per-peer level change budget.
    for (std::size_t i = 0; i < WorldRegistry::builtins().size(); i += 8) check_destinations(i);
}

// The host's own load can take a while. The others see where it's going before that (#330).
void test_host_going_ahead() {
    Player host, guest;
    REQUIRE(host.net.start_host(0, "Raz"));
    run({&host}, 4);
    REQUIRE(guest.joins(host, "Lili"));
    run({&host, &guest}, 60);
    REQUIRE(guest.game.level == "CAKC");
    const auto loading = [&](int ticks) {   // the host's game draws nothing
        for (int i = 0; i < ticks; ++i) {
            host.net.tick_without_game(0.04f);
            run({&guest}, 1);
        }
    };
    const auto saves = [](const char* key, const char* area) { return WorldEvent{WorldEventKind::SavedVar, area, key, "1", true}; };
    guest.game.hud.clear();
    guest.game.log.clear();
    guest.game.in_scene = true;
    host.game.next_level = "BBA1";
    host.game.events = {saves("bLastMoment", "CA")};
    host.game.earned.unlocked_powers = kPsiLevitation;
    host.game.has.count[0] = 12;
    run({&host}, 1);                        // the last frame before the load
    loading(50);
    REQUIRE(guest.game.said("Raz is going to Basic Braining") && guest.game.said("after this scene") && guest.game.hud.size() >= 1);
    REQUIRE(guest.game.level == "CAKC");
    guest.game.in_scene = false;
    loading(25);
    // Loading at the same time, with everything from before
    REQUIRE((guest.game.log == Log{"save bLastMoment", "load BBA1"}));
    REQUIRE(guest.net.saved_progression().unlocked_powers == kPsiLevitation && guest.net.saved_progression().arrowheads == 12);
    // The level's first scene is over here, and the host still has to see it
    guest.game.events = {saves("bIntroPlayed", "BB")};
    loading(75);
    host.game.level = "BBA1", host.game.next_level.clear();
    REQUIRE(host.net.world_event_count() == 1);
    run({&host}, 1);
    REQUIRE(host.net.world_event_count() == 1);
    run({&host, &guest}, 60);
    REQUIRE(host.net.world_event_count() == 2 && guest.net.world_event_count() == 2);
    REQUIRE((guest.game.log == Log{"save bLastMoment", "load BBA1"}));
    REQUIRE(guest.game.level == "BBA1" && host.net.session().global_sync_table().get("nextLevel") == SyncValue{std::string()});

    // A guest who gets there first waits for the host. Before, it was sent back to the level the host was leaving.
    guest.game.log.clear();
    host.game.next_level = "CAMA";
    run({&host}, 1);
    guest.game.level = "CAMA";
    loading(100);
    REQUIRE(guest.game.level == "CAMA" && guest.game.log.empty());
    host.game.level = "CAMA", host.game.next_level.clear();
    run({&host, &guest}, 60);
    REQUIRE(guest.game.level == "CAMA" && guest.game.log.empty());

    // The host arrived during the guest's scene
    guest.game.hud.clear();
    guest.game.in_scene = true;
    host.game.level = "CAJA";
    run({&host, &guest}, 60);
    REQUIRE(guest.game.said("Raz is in ") && guest.game.said("after this scene") && guest.game.level == "CAMA");
    guest.game.in_scene = false;
    run({&host, &guest}, 60);
    REQUIRE(guest.game.level == "CAJA");

    // The game ignored the load, so the host stays, and the guest with it
    host.game.next_level = "MMI1";
    run({&host, &guest}, 60);
    REQUIRE(guest.game.level == "CAJA");
    guest.game.level = "MMI1";   // or comes back to it
    run({&host, &guest}, 60);
    REQUIRE(guest.game.level == "MMI1");
    run({&host, &guest}, 60, 0.2f);
    REQUIRE(guest.game.level == "CAJA");

    // The game calls a night level by its day name. Leaving one must not turn it into the day level for the others.
    host.net.broadcast_warp("CAMA_NIGHT", &host.game);
    host.game.level = "CAMA", host.game.next_level.clear();
    run({&host, &guest}, 60);
    REQUIRE(guest.game.level == "CAMA_NIGHT");
    host.game.next_level = "BBA1";
    run({&host, &guest}, 60);
    REQUIRE(host.net.session().network_players()[0].level_code == "CAMA_NIGHT" && guest.game.level == "CAMA_NIGHT");

    // From one night level to another. The host is in the night one too, though its game doesn't say so.
    host.game.next_level = "CAJA_NIGHT";
    run({&host, &guest}, 5);
    loading(25);
    REQUIRE(guest.game.level == "CAJA_NIGHT");
    guest.game.log.clear();
    host.game.level = "CAJA", host.game.next_level.clear();
    run({&host, &guest}, 60);
    REQUIRE(host.net.session().network_players()[0].level_code == "CAJA_NIGHT" && guest.game.log.empty());

    // The game's own script goes from a night level to the same one by day, and the guest follows
    host.game.next_level = "CAJA";
    run({&host, &guest}, 60);
    REQUIRE(host.net.session().network_players()[0].level_code == "CAJA_NIGHT" && guest.game.level == "CAJA_NIGHT");
    host.game.next_level.clear();
    run({&host, &guest}, 100);
    REQUIRE(host.net.session().network_players()[0].level_code == "CAJA" && guest.game.level == "CAJA");
}

void test_independent_travel() {
    for (bool override_on : {false, true}) {
        Player host, guest;
        host.net.set_gamemode(override_on ? "coop" : "freeroam");
        host.net.configure_coop_options(false, override_on, "");
        REQUIRE(host.net.start_host(0, "Raz"));
        run({&host}, 4);
        REQUIRE(guest.joins(host, "Lili"));
        run({&host, &guest}, 50);
        REQUIRE(guest.game.level == "CAMA");
        host.game.level = "CAJA";
        run({&host, &guest}, 100);
        REQUIRE(guest.game.level == "CAMA");
    }
}

void test_scene_and_teleports() {
    Player host, guest;
    REQUIRE(host.net.start_host(0, "Raz"));
    run({&host}, 3);
    host.game.in_scene = true;
    host.game.state.in_cutscene = true;
    REQUIRE(guest.joins(host, "Lili"));
    run({&host, &guest}, 60);
    REQUIRE(guest.game.level == "CAKC");
    guest.game.in_scene = true;
    REQUIRE(!guest.net.teleport_to_player("Raz", guest.game) && guest.game.teleports == 0);
    guest.game.in_scene = false; // skipped, while the host still watches
    REQUIRE(guest.net.teleport_to_player("Raz", guest.game) && guest.game.teleports == 1);
    // A player in another level can't be warped to during a scene either
    host.game.level = "CAMA";
    guest.game.in_scene = true;
    run({&host, &guest}, 60);
    REQUIRE(guest.net.session().network_players()[0].level_code == "CAMA" && guest.game.level == "CAKC");
    REQUIRE(!guest.net.teleport_to_player("Raz", guest.game) && !guest.net.teleport_to_teammate(guest.game));
    REQUIRE(guest.game.level == "CAKC");
    // Both games hear how many players need a place, and when a round sets its own
    GameModeManager gm;
    GameModeFxState host_fx, guest_fx;
    const auto places = [&](const std::string& want) {
        tick_gamemode_effects(host.net, gm, host.game, host_fx);
        tick_gamemode_effects(guest.net, gm, guest.game, guest_fx);
        return host.game.places == "(0" + want && guest.game.places == "(1" + want;
    };
    REQUIRE(places(", 1, 0) end"));
    host.net.session().global_sync_table().set("dedicatedServer", true);
    run({&host, &guest}, 20);
    tick_gamemode_effects(guest.net, gm, guest.game, guest_fx);
    REQUIRE(guest.game.places == "(0, 0, 0) end");   // a server takes no place
    host.net.session().global_sync_table().set("dedicatedServer", false);
    host.net.session().global_sync_table().set("gamemode", std::string("race"));
    host.net.session().global_sync_table().set("roundState", std::int64_t{2});
    run({&host, &guest}, 20);
    REQUIRE(places(", 1, 1) end"));
    guest.net.stop(); // leaves during the host's scene
    run({&host}, 5);
    REQUIRE(!host.net.session().network_players()[1].connected);
    tick_gamemode_effects(host.net, gm, host.game, host_fx);
    tick_gamemode_effects(guest.net, gm, guest.game, guest_fx);
    REQUIRE(host.game.places == "(0, 0, 1) end" && guest.game.places == "(0, 0, 0) end");
}

// The scripts themselves, with a small stand-in for the game
void run_lua(const std::string& body, const std::vector<const char*>& more_chunks = {}) {
    std::string script = R"(
        strfind, strlower, strsub, strlen = string.find, string.lower, string.sub, string.len
        done, objects, saved = "", {}, {CA = {}, Global = {}}
        Global = {cutsceneScript = {cutscenePlaying = 0}, player = {}}
        function Global:save(k, v, scope) saved[scope][k] = v end
        function Global:prepareNewGame() saved = {CA = {}, Global = {}} end
        function FindScriptObject(n) return objects[n] end
        function SendMessage(from, to, m) done = done .. to.Name .. m .. " " end
        function KillScript(o) done = done .. "kill" .. o.Name .. " " end
        function PausePlayerControls(on) paused = on end
        function ControlsArePaused() return paused end
        function GetCurrentLevelName() return "STMU" end
        function LoadNewLevel(l) done = done .. "load" .. l .. (saved.CA.bSeen or "?") .. " " end
        paused = 0
    )";
    lua_State* L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
    lua_pop(L, 2);
    const auto check = [&](const std::string& code) {
        if (luaL_dostring(L, code.c_str()) != LUA_OK) {
            std::fprintf(stderr, "%s\n", lua_tostring(L, -1));
            std::exit(1);
        }
    };
    check(script);
    for (const char* chunk : {kSharedLuaHelperChunk0, kSharedLuaHelperChunk0b, kSharedLuaHelperChunkScenes, kSharedLuaHelperChunk1a}) check(chunk);
    for (const char* chunk : more_chunks) check(chunk);
    check(R"(
        __psycoop_level_age = 100
        objects.Dogen = {Name = "Dogen", Type = "ca.characters.Dogen"}
        objects.Gate = {Name = "Gate", Type = "ca.props.Gate"}
        objects.Crate = {Name = "Crate", Type = "ca.props.Crate"}
        scene = Global.cutsceneScript
        function apply(...) __psycoop_apply_world_event(...) end
        -- One 30th of a second a tick
        function __psycoop_countdown(t) return t > 1 and t - 1 or 0 end
        function ticks(n) for i = 1, n do __psycoop_tick_scenes() end end
    )");
    check(body);
    lua_close(L);
}

void test_scripts() {
    run_lua(R"(
        -- What everyone shares: given to the game, changed by what others do, and left alone by their pickups
        local st = {arrowheads = 850, cardsInInv = 2, coresInInv = 0}
        __psycoop_set_purse(0, 5, 0, 0, 0) assert(__psycoop_purse_placed == 0)   -- no player yet
        Global.player.stats = st
        __psycoop_set_purse(1, 0, 0, 0, 0)
        assert(__psycoop_purse_placed == 1 and st.arrowheads == 850 and __psycoop_arrowheads == 850 and st.websInInv == nil)
        st.arrowheads = 50   -- spent since the last look
        __psycoop_set_purse(1, 10, 1, 0, 3)
        assert(st.arrowheads == 60 and __psycoop_arrowheads == 60 and st.cardsInInv == 3 and st.websInInv == 3)
        __psycoop_set_purse(1, -100, 0, 0, 0) assert(st.arrowheads == 0)
        __psycoop_set_purse(0, 7, 1, 1, 0) assert(st.arrowheads == 7 and st.cardsInInv == 1 and st.websInInv == 0)
        function CollectiblePickedUp() st.cardsInInv = st.cardsInInv + 1 end
        __psycoop_mark_collected("Crate") assert(st.cardsInInv == 1 and done == "killCrate ")
        __psycoop_poll_player_stats(Global.player) assert(__psycoop_purse_placed == 1 and __psycoop_cards == 1)
        Global.player.stats = {arrowheads = 0} __psycoop_poll_player_stats(Global.player)
        assert(__psycoop_purse_placed == 0)                                       -- a new game
    )", {kSharedLuaHelperChunk2b});
    run_lua(R"(
        -- Someone else's conversation stays theirs, and doors are still shared
        apply("SM", "CAKC", "Dogen", "Activate", 0) apply("SM", "CAKC", "Gate", "Activate", 0)
        assert(done == "GateActivate ")
        assert(__psycoop_starts_talk("Dogen", "Activate") == 1 and __psycoop_starts_talk(objects.Gate, "Activate") == 0)
        assert(__psycoop_starts_talk(objects.Dogen, "Open") == 0 and __psycoop_starts_talk("Nobody", "Activate") == 0)
        assert(__psycoop_is_syncable_destructible("Dogen", "ca.characters.Dogen") == 0)
    )");
    run_lua(R"(
        -- Changes wait for the scene, then happen in order. Saved values don't wait.
        scene.cutscenePlaying = 1 ticks(1)
        apply("SM", "CAKC", "Gate", "Open", 0) apply("KILL", "CAKC", "Crate", "", 0) __psycoop_mark_collected("Crate")
        apply("S", "CA", "bSeen", "1", 1)
        ticks(100) assert(done == "" and saved.CA.bSeen == 1)
        scene.cutscenePlaying = 0 ticks(20) assert(done == "")
        scene.cutscenePlaying = 1 ticks(5) scene.cutscenePlaying = 0 ticks(29) assert(done == "")   -- a second scene
        apply("SM", "CAKC", "Gate", "Close", 0)
        ticks(3) assert(done == "GateOpen killCrate killCrate GateClose ", done)
        apply("SM", "CAKC", "Gate", "Open", 0) assert(done == "GateOpen killCrate killCrate GateClose GateOpen ")
        scene.cutscenePlaying = 1 apply("SM", "CAKC", "Gate", "Open", 0) __psycoop_reset_scene_hold()
        scene.cutscenePlaying = 0 done = "" ticks(60) assert(done == "")                            -- another level
    )");
    run_lua(R"(
        -- A saved value or goal that changes back is shared again, but the same value isn't sent twice
        local function sent() local csv = __psycoop_world_events_csv __psycoop_world_events_csv = "" return csv end
        local function set(v) __psycoop_queue_world_event("S", "CA", "bDoor", v, 1) end
        set(1) set(1) set(0) set(1) assert(sent() == "S|CA|bDoor|1|1\nS|CA|bDoor|0|1\nS|CA|bDoor|1|1")
        for _, kind in ipairs({"GA", "GD", "GA", "GA"}) do __psycoop_queue_world_event(kind, "", "Find", "", 0) end
        assert(sent() == "GA||Find||0\nGD||Find||0\nGA||Find||0")
        apply("S", "CA", "bDoor", "0", 1) set(0) assert(sent() == "")                                -- someone else changed it
        set(1) assert(sent() == "S|CA|bDoor|1|1")
        -- Two games that each keep writing their own value stop in the end
        for i = 1, 500 do apply("S", "CA", "bDoor", "0", 1) set(1) end
        local _, lines = string.gsub(sent(), "bDoor", "") assert(lines > 40 and lines <= 50, lines)
        -- Once it has settled down, it's shared again
        local clock = 100 function GetGameTimeSecs() return clock end
        local function flip() apply("S", "CA", "bDoor", "0", 1) set(1) return sent() end
        for i = 1, 100 do clock = clock + 0.1 assert(flip() == "") end
        clock = clock + 11 assert(flip() ~= "") GetGameTimeSecs = nil
        __psycoop_queue_world_event("KILL", "CAKC", "Crate", "", 0) __psycoop_queue_world_event("KILL", "CAKC", "Crate", "", 0)
        assert(sent() == "KILL|CAKC|Crate||0")
    )");
    const std::string timers = kSharedLuaHelperChunk2b;
    const auto timers_at = timers.find("function __psycoop_count_steps");
    const auto timers_end = timers.find("function __psycoop_poll_local");
    REQUIRE(timers_at < timers_end && timers_end != std::string::npos);
    run_lua(timers.substr(timers_at, timers_end - timers_at) + R"(
        -- 20 seconds are 20 seconds at any frame rate, with two runs a frame
        floor = function(n) return n // 1 end
        for _, fps in ipairs({20, 30, 60, 144}) do
            local clock, left, frames = 0, 600, 0
            function GetGameTimeSecs() return clock end
            __psycoop_steps_clock, __psycoop_steps_left = nil, nil
            while left > 0 do
                clock, frames = clock + 1 / fps, frames + 1
                for run = 1, 2 do __psycoop_count_steps() left = __psycoop_countdown(left) end
            end
            assert(frames / fps > 19.8 and frames / fps < 20.2, fps .. " " .. frames / fps)
        end
        clock = nil GetGameTimeSecs = nil __psycoop_count_steps() assert(__psycoop_countdown(5) == 4)
    )");
    run_lua(R"(
        -- A scene that was cut short gives the controls back, but nobody else's pause is undone
        __psycoop_ended_scene_ticks = 30 paused = 1 ticks(29) assert(paused == 1) ticks(1) assert(paused == 0)
        paused = 1 ticks(60) assert(paused == 1)
        __psycoop_ended_scene_ticks = 30 __psycoop_controls_held = 1 ticks(40) assert(paused == 1)
        __psycoop_controls_held = nil
        function scene:endCutscene() self.cutscenePlaying = 0 end                                   -- /unstuck
        scene.cutscenePlaying = 1 __psycoop_leave_scene() assert(scene.cutscenePlaying == 0) ticks(60) assert(paused == 0)
    )");
    run_lua(R"(
        -- In competitive modes nobody can talk to characters, until the mode changes
        local said, near = 0, {}
        objects.Dogen.onActivate = function() said = said + 1 end
        local own = objects.Dogen.onActivate
        objects.Gate.onActivate = own
        near = {objects.Dogen, objects.Gate}
        Global.player = Global.player or {}
        function GetPosition() return 0, 0, 0 end
        function ForEachEntityInRadius(x, y, z, r, cb) for _, e in ipairs(near) do cb(e) end end
        __psycoop_tick_talk() assert(objects.Dogen.onActivate == own)
        __psycoop_no_talk = 1 __psycoop_tick_talk() __psycoop_tick_talk()
        objects.Dogen:onActivate() assert(said == 0)
        objects.Gate:onActivate() assert(said == 1)                      -- doors still work
        __psycoop_no_talk = 0 __psycoop_tick_talk()
        objects.Dogen:onActivate() assert(said == 2 and objects.Dogen.onActivate == own)
    )");
    run_lua(R"(
        -- The story is saved after the new game starts and before the level loads, also when it's tried again
        __psycoop_stage_story("CA", "bSeen", "1", 1) __psycoop_stage_story("CA", "lastSubLevel", "X", 0)
        __psycoop_warp_to_level("CAJA") __psycoop_warp_to_level("CAJA")
        assert(done == "loadCAJA1 loadCAJA1 ", done) assert(saved.CA.lastSubLevel == nil)
    )");
    run_lua(R"(
        -- From the waiting room the story is a new game. Any other warp keeps what the group has done.
        function GetCurrentLevelName() return "CAMA" end
        saved.CA.bSeen = 1
        __psycoop_warp_to_level("CAJA") assert(done == "loadCAJA1 ", done)
        __psycoop_fresh_story = 1 __psycoop_warp_to_level("CAKC") assert(done == "loadCAJA1 loadCAKC? ", done)
        saved.CA.bSeen = 1 __psycoop_warp_to_level("CAJA") assert(done == "loadCAJA1 loadCAKC? loadCAJA1 ", done)
    )");
}

// Runs the combat scripts with a host, one other player and whatever `body` puts in the level.
void run_combat(const std::string& body) {
    // The shared script is Lua 4.0, where `in` takes a table. Only its enemy check is needed here.
    std::string tweaks = kSharedTweaksLua;
    const auto first = tweaks.find("function PsyCoopTweakIsBoss"), last = tweaks.find("function PsyCoopTweakHitEnemy");
    REQUIRE(first < last && last != std::string::npos);
    tweaks = tweaks.substr(first, last - first);
    for (const std::string from : {" in {", " in e.modes do"}) {
        const std::string to = from == " in {" ? " in ipairs {" : " in pairs(e.modes) do";
        for (auto at = tweaks.find(from); at != std::string::npos; at = tweaks.find(from, at + to.size())) tweaks.replace(at, from.size(), to);
    }
    // What the combat scripts use from the passages between them
    const std::string pack = kSharedLuaHelperChunk4a;
    const auto animals = pack.find("function __psycoop_is_passive_animal"), end = pack.find("function __psycoop_wrap_ani");
    const auto calm = pack.find("function __psycoop_pacify_enemy");
    REQUIRE(animals < end && end < calm && calm != std::string::npos);

    lua_State* L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);
    luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1);
    lua_pop(L, 4);
    for (const std::string& code : {std::string(R"(
            strfind, strlower, strsub, floor, sqrt = string.find, string.lower, string.sub, math.floor, math.sqrt
            function sin(d) return math.sin(math.rad(d)) end
            function cos(d) return math.cos(math.rad(d)) end
            function GetPosition(e) return e.x, 0, e.z end
            function GetOrientation(e) return 0, e.ry, 0 end
            function SetOrientation(e, x, y, z) e.ry = y end
            function SetEntityAnimSpeedScale(e, scale) e.anim = scale end
            function EntityHasSkeleton() return 1 end
            function IsDead() return 0 end
            function ForEachEntityInRadius(x, y, z, r, cb) for _, e in ipairs(near) do cb(e) end end
            function __psycoop_tick_shared_tweaks() end
            function __psycoop_clean_field(s) return s end
            PsyCoopTweakPredators = {}
            function add(name, kind, x, z, e)
                e = e or {}
                e.Name, e.Type, e.x, e.z, e.ry = name, kind, x, z, 0
                table.insert(near, e)
                return e
            end
            raz = {Name = "Dart", x = -300, z = 0}
            guest = {Name = "PsyCoopPuppet_1", Type = "global.otherentities.Mover", x = 1500, z = 200}
            Global, near = {player = raz}, {raz, guest}
            __psycoop_level, __psycoop_puppets, __psycoop_puppet_names = "CAKC", {[1] = guest}, {}
            __psycoop_puppet_last_x, __psycoop_puppet_last_y, __psycoop_puppet_last_z = {[1] = guest.x}, {[1] = 0}, {[1] = guest.z}
        )"), tweaks, std::string(kSharedLuaHelperChunk4), pack.substr(animals, end - animals), pack.substr(calm),
        std::string(kSharedLuaHelperChunkRevive), std::string(kSharedLuaHelperChunk4b), std::string("__psycoop_set_area_host(1)"), body}) {
        if (luaL_dostring(L, code.c_str()) != LUA_OK) {
            std::fprintf(stderr, "%s\n", lua_tostring(L, -1));
            std::exit(1);
        }
    }
    lua_close(L);
}

void test_story_characters() {
    // Campers can be punched, but they aren't enemies. In the game they turn toward the next point of
    // their path and walk the way they face, so turning them would make them follow a player (#317).
    const std::string camper = R"(
        punched = 0
        home = {x = 0, z = 6000}
        kid = add("Elton", "ca.characters.Elton", 0, 0, {target = home,
            onNewMoveMelee = function() punched = punched + 1 end, onPsiBlast = function() end})
        function walk(e, to)
            local want = math.deg(math.atan(to.x - e.x, to.z - e.z))
            local turn = (want - e.ry + 180) % 360 - 180
            e.ry = e.ry + math.max(-5, math.min(5, turn))
            e.x, e.z = e.x + 10 * sin(e.ry), e.z + 10 * cos(e.ry)
        end
        function run()
            for i = 1, 900 do
                if math.abs(kid.x - home.x) + math.abs(kid.z - home.z) < 100 then return 1 end
                walk(kid, home)
                __psycoop_tick_boss_combat()
            end
        end
    )";
    run_combat(camper + R"(
        assert(run() == 1, "the camper went to " .. kid.x .. ", " .. kid.z)
        assert(kid.target == home)
        -- Hits on campers are still shared, and difficulty leaves them alone
        local shared = 0
        function __psycoop_queue_world_event(kind, level, name) if kind == "ED" and name == "Elton" then shared = shared + 1 end end
        __psycoop_remote_event = 0
        __psycoop_set_enemy_difficulty(100, 200, 200)
        kid:onNewMoveMelee()
        assert(punched == 1 and shared == 1 and not kid.anim)
    )");
    run_combat(camper + R"(
        -- When enemies don't attack, campers still go where they were going
        __psycoop_enemies_attack = 0
        kid.stateName = "ChaseTheOthers"
        assert(run() == 1 and kid.target == home and kid.stateName == "ChaseTheOthers")
    )");
    run_combat(R"(
        -- Enemies and bosses still go for the nearest player, whoever that is
        local hit = function() end
        censor = add("Censor1", "global.enemies.Censor", 1200, 200, {rTarget = raz, onNewMoveMelee = hit})
        boss = add("Dragon", "bv.characters.WrestlerDragon", 1200, 200, {rTarget = raz, maxHP = 10, HP = 10, takeDamage = hit})
        fighter = add("Tendon", "ni.characters.AttackTendon", 1200, 200, {rTarget = raz, takeDamage = hit})
        for i = 1, 60 do __psycoop_tick_boss_combat() end
        for _, e in ipairs({censor, boss, fighter}) do assert(e.rTarget == guest and e.ry > 45, e.Name) end
        assert(__psycoop_boss_hud_info == "Dragon|100|Player 1", __psycoop_boss_hud_info)
        __psycoop_set_enemy_difficulty(100, 100, 150)
        assert(censor.anim == 1.5 and boss.anim == 1.5 and fighter.anim == 1.5)
        __psycoop_enemies_attack = 0
        for i = 1, 60 do __psycoop_tick_boss_combat() end
        for _, e in ipairs({censor, boss, fighter}) do assert(e.rTarget == nil, e.Name) end
    )");
}

// Several games at once, each running the scripts with its own copy of Raz in the same small level.
void run_places(const std::string& body) {
    lua_State* L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);
    luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1);
    lua_pop(L, 4);
    lua_newtable(L);
    int n = 0;
    for (const char* chunk : {kSharedLuaHelperChunk0, kSharedLuaHelperChunk0b, kSharedLuaHelperChunkScenes, kSharedLuaHelperChunk1,
                              kSharedLuaHelperChunk1a, kSharedLuaHelperChunk1b, kSharedLuaHelperChunk2, kSharedLuaHelperChunk2b,
                              kSharedLuaHelperChunk3, kSharedLuaHelperChunk3b, kSharedLuaHelperChunkPlaces}) {
        lua_pushstring(L, chunk);
        lua_rawseti(L, -2, ++n);
    }
    lua_setglobal(L, "chunks");
    for (const std::string& code : {std::string(R"(
        -- The level: how high the floor is, what stands on it, and who is in the way
        function height(x, z) return 0 end
        function level_floor(x, z) return true end
        boxes, people = {}, {}
        spot = {x = 1000, z = -500}
        local function blocked(list, x, y, z, r)
            for _, b in ipairs(list) do
                if x > b[1] - r and x < b[2] + r and z > b[3] - r and z < b[4] + r
                   and y > (b[5] or 0) - r and y < (b[6] or 500) + r then return true end
            end
        end
        local function collide(x, y, z, x2, y2, z2, flags, r)
            if x == x2 and z == z2 then
                local h = height(x, z)
                if not h or h > y or h < y2 then return 0, x2, y2, z2, 0, 0, 0 end
                return 1, x, h, z, 0, level_floor(x, z) and 1 or 0.99, 0
            end
            for i = 0, 50 do
                local px, py, pz = x + (x2 - x) * i / 50, y + (y2 - y) * i / 50, z + (z2 - z) * i / 50
                if blocked(boxes, px, py, pz, r) or flags == 0 and blocked(people, px, py, pz, r) or (height(px, pz) or -1e9) > py - r then
                    return 1, px, py, pz, 1, 0, 0
                end
            end
            return 0, x2, y2, z2, 0, 0, 0
        end
        now, frame, games = 0, 1 / 60, {}
        function start(slot)
            local g = {slot = slot, moves = 0, x = spot.x, y = 0, z = spot.z, fx = 0, fz = 1, scene = {cutscenePlaying = 0}, level = "CAKC"}
            local e = {next = next, type = type, tostring = tostring, tonumber = tonumber, rawget = rawget, format = string.format,
                strfind = string.find, strlower = string.lower, strupper = string.upper, strsub = string.sub, strlen = string.len,
                floor = math.floor, sqrt = math.sqrt, abs = math.abs, gsub = string.gsub,
                sin = function(d) return math.sin(math.rad(d)) end, cos = function(d) return math.cos(math.rad(d)) end,
                saved = {Global = {}}, CheckForCollision = collide}
            g.raz = {stats = {}, IsStanding = function() return g.running and 0 or 1 end}
            e.Global = {cutsceneScript = g.scene, player = g.raz}
            e.IsDead = function() return 0 end
            e.GetGameTimeSecs = function() return now end
            e.GetCurrentLevelName = function() return g.level end
            e.ControlsArePaused = function() return g.paused and 1 or 0 end
            e.GetControlHandler = function() return g.handler or 0 end
            e.GetPosition = function(o) if o == g.raz then return g.x, g.y, g.z end return 0, 0, 0 end
            e.GetEntityForwardVector = function() return g.fx, 0, g.fz end
            e.SetPosition = function(o, x, y, z)
                if o ~= g.raz then return end
                assert(g.scene.cutscenePlaying == 0 and not g.paused, "moved at the wrong time")
                g.moves, g.x, g.y, g.z = g.moves + 1, x, height(x, z), z
            end
            for i, c in ipairs(chunks) do assert(load(c, "chunk" .. i, "t", e))() end
            e.__psycoop_local_slot = slot
            g.e = e
            games[#games + 1] = g
            return g
        end
        function party(n) games = {} for slot = 0, n - 1 do start(slot) end tell(0) end
        function tell(round)
            for i, g in ipairs(games) do if g.e.__psycoop_set_places then g.e.__psycoop_set_places(i - 1, #games - 1, round) end end
        end
        function wait(sec)
            local stop = now + sec
            while now < stop do
                now = now + frame
                for _, g in ipairs(games) do
                    for k in pairs(g.e.__psycoop_puppets) do g.e.__psycoop_puppets[k] = nil end   -- some may have left
                    for _, o in ipairs(games) do
                        if o ~= g then
                            local there = o.level == g.level
                            g.e.__psycoop_puppets[o.slot] = there and o or nil
                            g.e.__psycoop_puppet_last_x[o.slot] = there and o.x or nil
                            g.e.__psycoop_puppet_last_y[o.slot] = there and o.y or nil
                            g.e.__psycoop_puppet_last_z[o.slot] = there and o.z or nil
                        end
                    end
                end
                for _, g in ipairs(games) do
                    g.e.__psycoop_poll_local()
                    g.e.__psycoop_poll_local()   -- more than once a frame, like in the game
                end
            end
        end
        function begin(g) g.scene.cutscenePlaying = 1 g.moves = 0 g.x = spot.x + 9000 end   -- acted out elsewhere
        function finish(g) g.scene.cutscenePlaying = 0 g.x, g.y, g.z = spot.x, height(spot.x, spot.z), spot.z end
        function replay(g) begin(g) wait(0.2) finish(g) end
        function scene(sec) for _, g in ipairs(games) do begin(g) end wait(sec) for _, g in ipairs(games) do finish(g) end end
        function closest()
            local best = 1e9
            for i, a in ipairs(games) do
                for j = i + 1, #games do
                    if a.level == games[j].level then best = math.min(best, math.sqrt((a.x - games[j].x) ^ 2 + (a.z - games[j].z) ^ 2)) end
                end
            end
            return best
        end
        function apart(what)
            assert(closest() > 90, what .. ": " .. closest() .. " apart")
            for _, g in ipairs(games) do
                assert(g.moves == (g.slot == 0 and 0 or 1), what .. ": player " .. g.slot .. " moved " .. g.moves .. " times")
                assert(math.abs(g.x - spot.x) < 440 and g.z >= spot.z - 1 and g.z < spot.z + 440, what .. ": too far, or behind")
            end
        end
    )"), body}) {
        if (luaL_dostring(L, code.c_str()) != LUA_OK) {
            std::fprintf(stderr, "%s\n", lua_tostring(L, -1));
            std::exit(1);
        }
    }
    lua_close(L);
}

// Hosting or joining straight from the launcher shows a message on the game's very first frame, before there's a
// level. WorldCoordsToScreen crashes the game then, because it has no camera to draw with yet (#350).
void test_first_frame() {
    run_places(R"(
        for _, save in ipairs({{}, {lastSubLevel = "CAKC"}}) do   -- a save can name a level before the game has one
            local g = start(0)
            local e, drawn, camera, measured = g.e, {}, false, false
            g.level, e.saved.ST = "", save
            e.GetCameraPosition = function() return 0, 100, -1000000 end
            e.GetCameraViewVector = function() return 0, 0, 1 end
            e.GetCameraRightVector = function() return 1, 0, 0 end
            e.WorldCoordsToScreen = function(x, y, z)
                assert(camera, "the game crashed: no camera yet")
                measured = true
                return 320, 240
            end
            e.DisplayText = function(text) drawn[text] = true return 1 end
            e.RemoveText = function() end
            e.__psycoop_hud_msg("Hosting")
            e.__psycoop_show_ping(1, 0, 0, 0, "Ping")
            e.__psycoop_poll_local() e.__psycoop_poll_local()
            assert(not next(drawn))
            camera, g.level = true, "CAKC"
            e.__psycoop_poll_local()
            assert(drawn.Hosting and measured)   -- still shown once the level is there
        end
    )");
}

// After a scene every game puts Raz on the same spot (#320)
void test_places() {
    run_places(R"(
        for fps, sizes in pairs({[15] = {2, 4, 16}, [60] = {2, 3, 16}, [144] = {2}}) do
            frame = 1 / fps
            for _, n in ipairs(sizes) do
                local name = n .. " players at " .. fps .. " fps, "
                party(n) scene(3) wait(2) apart(name .. "a scene right after loading")
                party(n) wait(0.3) scene(3) wait(2) apart(name .. "a scene a little later")
                party(n) wait(5) apart(name .. "no scene")
                scene(3) wait(2) apart(name .. "a later scene")
                scene(3) wait(0.7)
                for _, g in ipairs(games) do assert(g.moves == 0, "moved between two scenes") end
                scene(1) wait(2) apart(name .. "one scene after another")
                wait(10) apart(name .. "standing still")
            end
        end
    )");
    run_places(R"(
        -- Everyone skips or watches as they like, and someone joins or comes back to life later
        party(4) wait(5)
        for _, g in ipairs(games) do begin(g) end
        wait(1) finish(games[3]) wait(20) assert(games[3].moves == 0)       -- nobody is there yet
        finish(games[1]) wait(2) finish(games[2]) finish(games[4]) wait(2) apart("skipped at different times")
        start(4) tell(0) wait(2) apart("joined late")
        replay(games[2]) wait(2) apart("respawned")
        -- Another level, and back
        for _, g in ipairs(games) do g.level = "CAMA" g.moves = 0 g.x, g.z = spot.x, spot.z end
        wait(2) apart("another level")
        games[5].level = "CAKC" wait(1) games[5].level = "CAMA" games[5].moves = 0 games[5].x, games[5].z = spot.x, spot.z
        wait(2) apart("came back")
    )");
    run_places(R"(
        -- Walls, a ledge, a hole, water, a slope, someone in the way
        local function check(what, ok)
            for _, n in ipairs({2, 4}) do
                party(n) wait(1) scene(1) wait(2) apart(what)
                for _, g in ipairs(games) do assert(g.slot == 0 or ok(g.x - spot.x, g.z - spot.z), what .. ": " .. g.x .. ", " .. g.z) end
            end
        end
        boxes = {{spot.x + 60, spot.x + 80, spot.z - 900, spot.z + 900}}
        check("a wall", function(x) return x < 25 end)
        boxes = {{spot.x + 60, spot.x + 80, spot.z - 900, spot.z + 900, 0, 80}}
        check("a fence", function(x) return x < 25 end)
        boxes = {{spot.x + 60, spot.x + 80, spot.z - 900, spot.z + 900, 110, 200}}
        check("a low beam", function(x) return x < 25 end)
        boxes = {}
        height = function(x) if x > spot.x + 135 then return -400 end return 0 end
        check("near a ledge", function(x) return x <= 30 end)
        height = function(x) if x > spot.x + 70 then return -400 end return 0 end
        check("a ledge", function(x) return x <= 30 end)
        height = function(x) if x < spot.x - 30 and x > spot.x - 60 then return nil end return 0 end
        check("a gap", function(x) return x > -1 end)
        height = function(x) if x > spot.x then return math.max(-20, (spot.x - x) * 0.2) end return 0 end
        level_floor = function(x) return x <= spot.x or x > spot.x + 100 end
        check("water", function(x) return x < 100 end)
        height, level_floor = function(x) return (x - spot.x) * 0.3 end, function() return false end
        check("a slope", function() return true end)
        height, level_floor = function() return 0 end, function() return true end
        people = {{spot.x + 100, spot.x + 120, spot.z - 10, spot.z + 10}}
        check("a camper", function(x, z) return x < 100 or z > 90 end)
        people = {}
        -- Little room, and only the last of 16 players is still there with the host
        height = function(x, z) if math.abs(x - spot.x) > 160 or z > spot.z + 50 then return nil end return 0 end
        party(16) wait(1) games = {games[1], games[16]} tell(0) scene(1) wait(2) apart("a high player number")
        -- No room at all: they stay where the game put them
        height = function(x, z) if math.abs(x - spot.x) > 60 or math.abs(z - spot.z) > 60 then return nil end return 0 end
        party(4) scene(1) wait(3)
        for _, g in ipairs(games) do assert(g.moves == 0 and g.x == spot.x and g.z == spot.z) end
        height = function() return nil end
        scene(1) wait(3) assert(games[2].moves == 0)
    )");
    run_places(R"(
        -- Not while the game has the controls, in the middle of a move, or after walking off
        party(2) wait(2)
        local g = games[2]
        replay(g) g.paused = true wait(5) assert(g.moves == 0) g.paused = nil wait(1) assert(g.moves == 1)
        replay(g) g.handler = 15 wait(5) assert(g.moves == 0) g.handler = 0 wait(1) assert(g.moves == 1)
        replay(g) g.running = true wait(1) assert(g.moves == 0)
        g.x = g.x + 50 wait(1) g.x = spot.x g.running = nil wait(5) assert(g.moves == 0)
        -- A teammate who only runs past
        replay(g) games[1].x = spot.x + 500 wait(5)
        games[1].x = spot.x + 20 wait(0.2) games[1].x = spot.x - 500 wait(5) assert(g.moves == 0)
        -- Alone, after everyone left, and in a competitive round, scenes change nothing
        games[1].x = spot.x
        party(1) scene(1) wait(3) assert(games[1].moves == 0)
        party(2) wait(2) tell(1) scene(1) wait(3) assert(games[2].moves == 0)
        party(2) tell(1) wait(2) apart("the start of a round")
        party(2) tell(1) scene(1) wait(2) apart("a round that opens with a scene")
        scene(1) wait(3) assert(games[2].moves == 0)
        for _, g in ipairs(games) do g.e.__psycoop_set_places(0, 0, 0) end
        scene(1) wait(3) assert(games[2].moves == 0)
    )");
    run_places(R"(
        -- /tp, /bring and the Team Checkpoint: everyone at once, to a player or to the same point
        for _, n in ipairs({3, 16}) do
            party(n) wait(2)
            for _, g in ipairs(games) do
                if g.slot > 0 then g.x = g.x + 5000 end
            end
            wait(1)
            for _, g in ipairs(games) do
                if g.slot > 0 then g.e.__psycoop_teleport_beside(spot.x, 0, spot.z, 0, 1) end
            end
            for _, g in ipairs(games) do g.moves = g.slot == 0 and 0 or 1 end
            wait(3) apart("/tp for " .. n)
            for _, g in ipairs(games) do g.x = g.x + 5000 end
            wait(1)
            for _, g in ipairs(games) do g.e.__psycoop_teleport_beside(spot.x, 0, spot.z, 0, 0) assert(g.x == spot.x) g.moves = 0 end
            wait(3) apart("the Team Checkpoint for " .. n)
            -- The host goes to a guest who is alone, and has their own place there too
            for _, g in ipairs(games) do g.x = g.x + 5000 * g.slot end
            wait(1)
            local host, guest = games[1], games[2]
            host.e.__psycoop_teleport_beside(guest.x, 0, guest.z, 90, 1)
            assert(math.abs(host.x - guest.x) + math.abs(host.z - guest.z) > 100)
            wait(3) assert(closest() > 90)
        end
    )");
    run_places(R"(
        -- Player Collision pushes two players on the same spot apart, not both the same way
        party(2) wait(1)
        for _, g in ipairs(games) do g.x, g.z = spot.x, spot.z g.e.__psycoop_set_player_collision(1) end
        wait(1) assert(closest() > 90, closest())
    )");
}

#if defined(__linux__) && !defined(__SANITIZE_ADDRESS__)
// Runs `work` on a stack like the one the game gives a script, with 512 KB of other memory below it.
// Returns how much of that memory was written over.
std::size_t run_on_script_stack(const std::function<void()>& work) {
    constexpr std::size_t kScript = 24 * 1024, kBelow = 512 * 1024;
    static const std::function<void()>* next = nullptr;
    std::vector<unsigned char> memory(kBelow + kScript, 0xA5);
    ucontext_t back, script;
    REQUIRE(getcontext(&script) == 0);
    script.uc_stack.ss_sp = memory.data();
    script.uc_stack.ss_size = memory.size();
    script.uc_link = &back;
    next = &work;
    makecontext(&script, [] { (*next)(); }, 0);
    REQUIRE(swapcontext(&back, &script) == 0);
    std::size_t untouched = 0;
    while (untouched < kBelow && memory[untouched] == 0xA5) ++untouched;
    return kBelow - untouched;
}
#endif

#if defined(_MSC_VER) && defined(_M_IX86)
// Moves the thread to another stack the way the game does for its scripts, without telling Windows
bool on_own_stack_seen = true;
void __cdecl look_at_the_stack() { on_own_stack_seen = on_this_threads_stack(); }
__declspec(noinline) void call_on_stack(void* top, void(__cdecl* work)()) {
    __asm {
        mov eax, top
        mov ecx, work
        mov esi, esp
        mov esp, eax
        call ecx
        mov esp, esi
    }
}
#endif

void test_frames_from_a_script() {
    // A movie that a script plays draws its frames from the script's own stack of 24 KB (#323)
    const char here = 0;
    const FirstFrameStack usual(&here);
    REQUIRE(usual.is_here(&here));
    const char some[3] = {};
    REQUIRE(is_on_stack(some + 1, some, some + 2) && !is_on_stack(some + 2, some, some + 2) && !is_on_stack(some, some + 1, some + 2));
#if defined(_WIN32)
    REQUIRE(on_this_threads_stack());
#if defined(_MSC_VER) && defined(_M_IX86)
    // Multiplayer and the graphics library both ask this before they do anything in a frame (#323, #335)
    std::vector<unsigned char> script(64 * 1024);
    call_on_stack(reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(script.data() + script.size()) & ~std::uintptr_t{15}),
                  look_at_the_stack);
    REQUIRE(!on_own_stack_seen && on_this_threads_stack());
#endif
#endif
#if defined(__linux__) && !defined(__SANITIZE_ADDRESS__)
    Player host, guest;
    REQUIRE(host.net.start_host(0, "Raz"));
    run({&host}, 3);
    REQUIRE(guest.joins(host, "Lili"));
    run({&host, &guest}, 60);
    bool usual_place = true;
    const std::size_t over = run_on_script_stack([&] {
        const char there = 0;
        usual_place = usual.is_here(&there);
        with_room_to_run([&] { host.net.tick_without_game(0.05f); });
    });
    REQUIRE(!usual_place && over == 0);
    // Work that needs more than the script has. The count sees it when it runs there, and not when it's given room.
    const auto needs_64_kb = [] {
        volatile char room[64 * 1024];
        for (std::size_t i = 0; i < sizeof(room); ++i) room[i] = 1;
    };
    REQUIRE(run_on_script_stack(needs_64_kb) > 0);
    REQUIRE(run_on_script_stack([&] { with_room_to_run(needs_64_kb); }) == 0);
    run({&host, &guest}, 60);
    REQUIRE(host.net.session().network_players()[1].connected && guest.net.is_connected());
#endif
}

void test_player_without_a_body() {
    // The game crashes if a backpack is put on someone whose model didn't load
    for (const char* found : {"", "characters/dartnew.plb", "characters/someone.plb"}) {
        run_lua(std::string("found = '") + found + R"('
            attached, visible = 0, 0
            function SpawnScript(class, name) return {Name = name} end
            function LoadMesh(e, path) if path == found then e.body = path return 1 end end
            function AttachKnapsackToPlayer(e) assert(e.body, "no body") attached = attached + 1 end
            function LoadAnim(e, anim) assert(e.body, "no body") return 1 end
            function __psycoop_make_visual_only() end
            function __psycoop_sync_actor_fx() end
            function __psycoop_load_raz_anim_smart(e) assert(e.body, "no body") end
            __psycoop_ensure_puppet(1, "characters/someone.plb", "", 0, 1, 1, 1, "idle.jan", "", "", "", "", "", "", 1.0)
            local puppet = __psycoop_puppets[1]
            assert(puppet and __psycoop_puppet_ready == 1)
            assert(attached == (found == "characters/dartnew.plb" and 1 or 0))
            __psycoop_update_puppet(1, 0, 0, 0, 0, 0, 0, "anims/dartnew/walk.jan", 0)
        )", {kSharedLuaHelperChunk3});
    }
}

void test_log() {
    CrashNote note;
    note.begin("\n    __psycoop_set_puppet_name(1, 'Somebody')");
    REQUIRE(note.running() && std::string(note.call()) == "__psycoop_set_puppet_name");
    note.end();
    note.begin("__psycoop_password = 'secret'");
    REQUIRE(std::string(note.call()) == "__psycoop_password ");
    note.begin(std::string(500, 'x').c_str());
    REQUIRE(std::string(note.call()).size() == 79);
    note.end();
    REQUIRE(!note.running() && std::string(note.level()).empty());
    note.set_level("A_LEVEL_WITH_A_VERY_LONG_NAME");
    REQUIRE(std::string(note.level()) == "A_LEVEL_WITH_A_VERY_LON");
    CrashRepeats repeats;   // one the game got over must not hide a later one at the same place
    REQUIRE(repeats.worth_a_line(0x1000, 500) && !repeats.worth_a_line(0x1000, 900));
    REQUIRE(repeats.worth_a_line(0x2000, 900) && repeats.worth_a_line(0x2000, 1900));
    REQUIRE(repeats.worth_a_line(0x1000, 1950) && !repeats.worth_a_line(0x2000, 1960) && !repeats.worth_a_line(0x1000, 1970));   // taking turns
    int lines = 4;
    for (std::uint32_t i = 0; i < 500; ++i) lines += repeats.worth_a_line(0x3000 + i, 2000);
    REQUIRE(lines == 50);
    REQUIRE(is_crash_code(0xC0000005) && is_crash_code(0xC00000FD) && !is_crash_code(0xE06D7363) && !is_crash_code(0x80000003));

    // Hosting from the menu starts after the log does
    LogTag tag;
    REQUIRE(tag.text("standby", 0) == "[" + log_time(0) + " standby] ");
    tag.set(NetworkRole::Host);
    REQUIRE(tag.text("standby", 0) == "[" + log_time(0) + " host] ");
    tag.set(NetworkRole::Client);
    REQUIRE(tag.text("standby", 0) == "[" + log_time(0) + " client] ");
}

} // namespace

// Opening every door in the Collective Unconscious must not leave the story finished anywhere else: the camp's
// bears and cougars come out by day then, for whoever loads the level after that
void test_open_doors_keep_the_story() {
    std::string script = R"(
        strfind, strlower, strsub, strlen, strupper = string.find, string.lower, string.sub, string.len, string.upper
        saved, objects, levels = {CA = {}, Global = {bBBCompleted = 1, bSAEntered = 0}}, {}, {}
        Global = {player = {}}
        function Global:save(k, v, scope) saved[scope][k] = v end
        function Global:saveGlobal(k, v) saved.Global[k] = v end
        function Global:loadGlobal(k) return saved.Global[k] end
        function FindScriptObject(n) return objects[n] end
        function finished(mind) return saved.Global["b" .. mind .. "Completed"] end
        -- A level's script reads the story while it loads
        function LoadNewLevel(l) levels[#levels + 1] = l .. ":" .. (finished("BB") or "-") .. (finished("MC") or "-") end
    )";
    for (std::string chunk : {std::string(kSharedLuaHelperChunk0), std::string(kSharedLuaHelperChunk0b), std::string(kSharedLuaHelperChunkScenes),
                              std::string(kSharedLuaHelperChunk3b), std::string(kSharedLuaHelperChunkExits)}) {
        // Lua 5.4 has no arg table in functions that take "..."
        const std::string from = "function(...)";
        for (auto at = chunk.find(from); at != std::string::npos; at = chunk.find(from, at + from.size())) {
            chunk.insert(at + from.size(), " local arg = {n = select('#', ...), ...}");
        }
        script += "\ndo " + chunk + "\nend\n";
    }
    script += R"(
        __psycoop_install_world_event_hooks()
        __psycoop_level, __psycoop_level_age, __psycoop_world_events_csv = "CAMA", 100, ""
        local opened = 0
        objects.CU_MCdoor = {open = function() opened = opened + 1 end}

        -- A mode that opens every door leaves the story alone at camp, and tells nobody that it's finished
        __psycoop_set_unlock_cu_doors(1)
        assert(finished("BB") == 1 and finished("MC") == nil and saved.Global.bSAEntered == 0 and opened == 0)
        LoadNewLevel("CAGP") assert(levels[1] == "CAGP:1-")

        -- The doors' own level loads with every mind finished
        LoadNewLevel("CASA") assert(levels[2] == "CASA:11")
        __psycoop_level = "CASA"
        __psycoop_set_unlock_cu_doors(0) __psycoop_set_unlock_cu_doors(1) assert(opened == 1)
        __psycoop_mark_item_tutorials_seen()
        assert(__psycoop_world_events_csv == "" and saved.Global.bGotBacon == 1)

        -- One that's really finished meanwhile stays so, here and for a friend's news
        Global:saveGlobal("bMICompleted", 1) assert(strfind(__psycoop_world_events_csv, "bMICompleted", 1, true))
        __psycoop_apply_world_event("S", "Global", "bLOCompleted", "1", 1)

        -- Back at camp the story is what it was
        LoadNewLevel("CAMA") assert(levels[3] == "CAMA:1-")
        assert(finished("MI") == 1 and finished("LO") == 1 and finished("TH") == nil and saved.Global.bSAEntered == 0)
        for k in next, saved.Global do assert(not strfind(k, "psycoopWas", 1, true), k) end

        -- Without the rule, the doors are the story's own
        __psycoop_level = "CAMA" __psycoop_set_unlock_cu_doors(0)
        LoadNewLevel("CASA") assert(levels[4] == "CASA:1-")

        -- The rule goes off while they're among the doors, and the level loads again
        __psycoop_set_unlock_cu_doors(1) LoadNewLevel("CASA") assert(levels[5] == "CASA:11")
        __psycoop_level = "CASA" __psycoop_set_unlock_cu_doors(0)
        LoadNewLevel("CASA") assert(levels[6] == "CASA:1-")
    )";
    lua_State* L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
    lua_pop(L, 2);
    if (luaL_dostring(L, script.c_str()) != LUA_OK) {
        std::fprintf(stderr, "%s\n", lua_tostring(L, -1));
        std::exit(1);
    }
    lua_close(L);
}

// Others on the same spot are shown beside this player, on the brain and during a scene
void test_aside() {
    const std::string script = std::string(R"(
        sqrt, floor, next = math.sqrt, math.floor, next
        height, wall, person = function(x, z) return 0 end, nil, nil
        now, me, forward = 0, {x = 0, y = 0, z = 0}, {0, 1}
        Global = {player = me, cutsceneScript = {cutscenePlaying = 0}}
        __psycoop_puppets, __psycoop_puppet_last_x, __psycoop_puppet_last_y, __psycoop_puppet_last_z = {}, {}, {}, {}
        function __psycoop_scene_playing() return Global.cutsceneScript.cutscenePlaying end
        function __psycoop_fx_now() return now end
        function GetPosition(e) return e.x, e.y, e.z end
        function GetEntityForwardVector() return forward[1], 0, forward[2] end
        function CheckForCollision(x, y, z, x2, y2, z2, flags)
            if x == x2 and z == z2 then
                local h = height(x, z)
                if not h or h > y or h < y2 then return 0 end
                return 1, x, h, z, 0, 0.99, 0
            end
            local function crosses(at) return at and (x - at) * (x2 - at) < 0 end
            if crosses(wall) or flags == 0 and crosses(person) then return 1 end
            return 0
        end
    )") + kSharedLuaHelperChunkPlaces + kSharedLuaHelperChunkAside + R"(
        local real, shown = {}, {}
        local function frames(n, fps)
            local most = 0
            for i = 1, n do
                now = now + 1 / (fps or 60)
                for id = 0, 15 do
                    local p = real[id]
                    if p then
                        local x, y, z = __psycoop_aside(id, p[1], p[2], p[3])
                        __psycoop_puppets[id] = p
                        __psycoop_puppet_last_x[id], __psycoop_puppet_last_y[id], __psycoop_puppet_last_z[id] = p[1], p[2], p[3]
                        if shown[id] then most = math.max(most, math.sqrt((x - shown[id][1]) ^ 2 + (z - shown[id][3]) ^ 2)) end
                        shown[id] = {x, y, z}
                    end
                end
            end
            return most
        end
        local function all_at(x, y, z, n) for id = 1, n do real[id] = {x, y, z} end end
        local function apart(what)
            for id, a in pairs(shown) do
                assert(math.sqrt((a[1] - me.x) ^ 2 + (a[3] - me.z) ^ 2) > 60, what .. ": in this player")
                for other, b in pairs(shown) do
                    assert(id == other or math.sqrt((a[1] - b[1]) ^ 2 + (a[3] - b[3]) ^ 2) > 60, what .. ": in each other")
                end
            end
        end
        local function same(id, x, z) return math.abs(shown[id][1] - x) < 1 and math.abs(shown[id][3] - z) < 1 end
        local function clear() real, shown, __psycoop_puppets, __psycoop_aside_at = {}, {}, {}, {} end

        -- In a level without a scene, everyone is shown where they are
        __psycoop_level = "CAMA" all_at(0, 0, 0, 3) frames(30)
        for id = 1, 3 do assert(same(id, 0, 0)) end

        -- On the brain, with everyone at one door. Nobody is in front, and heights follow the brain.
        clear() __psycoop_level = "STMU"
        height = function(x, z) return -(x * x + z * z) / 1000 end
        all_at(0, 0, 0, 8) frames(5) apart("eight at a door")
        for id = 1, 8 do assert(shown[id][3] <= 0.01 and math.abs(shown[id][2] - height(shown[id][1], shown[id][3])) < 0.1) end
        -- Turning on the spot, and someone leaving, move nobody else
        forward = {1, 0} real[1], shown[1], __psycoop_puppets[1] = nil, nil, nil
        assert(frames(60) < 0.01) apart("after one left")
        -- Someone walks up from far away and steps aside smoothly, and back out when leaving
        clear() forward, real[3] = {0, 1}, {0, 0, -400} frames(5) assert(same(3, 0, -400))
        local jump = 0
        for z = -400, 0, 4 do real[3][3] = z jump = math.max(jump, frames(1)) end
        jump = math.max(jump, frames(60)) apart("walked up")
        for z = 0, -400, -4 do real[3][3] = z jump = math.max(jump, frames(1)) end
        frames(60) assert(jump < 20 and same(3, 0, -400), jump)
        -- Without anything to hit under Raz, they keep his height
        clear() height = function() return nil end all_at(0, 50, 0, 2) frames(5) apart("no floor") assert(shown[1][2] == 50)

        -- During a scene: at a stop, after a cut, beside a wall, a ledge and a camper
        height = function() return 0 end
        for _, fps in ipairs({15, 60, 144}) do
            clear() __psycoop_level, Global.cutsceneScript.cutscenePlaying = "CAKC", 1
            me.x, me.z = 0, 0 all_at(0, 0, 0, 15) frames(5, fps) apart("a scene")
            me.x, me.z = 5000, 0 all_at(5000, 0, 0, 15) frames(2, fps) apart("after a cut")
        end
        clear() me.x = 0 wall = 40 all_at(0, 0, 0, 4) frames(5)
        for id = 1, 4 do assert(shown[id][1] < 40) end
        clear() wall, person = nil, 40 all_at(0, 0, 0, 4) frames(5)
        for id = 1, 4 do assert(shown[id][1] < 40) end
        clear() person, height = nil, function(x) return x < 60 and x > -60 and 0 or -400 end
        all_at(0, 0, 0, 2) frames(5) assert(same(1, 0, 0) and same(2, 0, 0))
        -- The scene is over, and each player goes to their own place
        clear() height = function() return 0 end all_at(0, 0, 0, 2) frames(30) apart("before the end")
        Global.cutsceneScript.cutscenePlaying = 0 assert(frames(60) < 1) apart("just after the end")
        real[1], real[2] = {110, 0, 0}, {-110, 0, 0} frames(180)
        assert(same(1, 110, 0) and same(2, -110, 0) and next(__psycoop_aside_at) == nil)
    )";
    lua_State* L = luaL_newstate();
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);
    lua_pop(L, 3);
    if (luaL_dostring(L, script.c_str()) != LUA_OK) {
        std::fprintf(stderr, "%s\n", lua_tostring(L, -1));
        std::exit(1);
    }
    lua_close(L);
}

int main() {
    {
        ModeLevelTransition transition;
        using Change = ModeLevelTransition::Change;
        REQUIRE(transition.observe(true, false) == Change::None);
        REQUIRE(transition.observe(true, true) == Change::None);
        REQUIRE(transition.observe(false, false) == Change::None);
        REQUIRE(transition.observe(false, true) == Change::LeaveStory);
        REQUIRE(transition.observe(false, true) == Change::None);
        REQUIRE(transition.observe(true, true) == Change::ReturnToStory);
        transition.reset();
        REQUIRE(transition.observe(false, true) == Change::None);
        REQUIRE(transition.observe(false, true) == Change::None);
    }
    test_aside();
    test_open_doors_keep_the_story();
    test_mode_map_reload();
    test_late_join_campaign_restore();
    test_rejoin_campaign_restore();
    test_mode_map_reload_retry();
    test_new_story();
    test_saved_story();
    test_join_during_movie();
    test_waiting_room();
    test_start_without_everyone();
    test_host_leaves_waiting_room();
    test_without_skip_intro();
    test_campaign_party();
    test_campaign_destinations();
    test_host_going_ahead();
    test_independent_travel();
    test_scene_and_teleports();
    test_many_story_changes();
    test_scripts();
    test_story_characters();
    test_first_frame();
    test_places();
    test_frames_from_a_script();
    test_player_without_a_body();
    test_log();
    std::puts("test_coop_scenes passed");
}
