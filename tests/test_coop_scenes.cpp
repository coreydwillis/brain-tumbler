// Where the co-op story starts, and joining or leaving while the host is in the menu, in the opening
// movie or in a cutscene.
#include "adapter/engine_adapter.h"
#include "adapter/lua_bridge_script.h"
#include "core/coop_save_store.h"
#include "net/network_manager.h"
#include "mods/world_registry.h"

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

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
    std::vector<std::string> log; // what the game was asked to do, in order
    std::function<void()> movie;
    bool in_scene = false;
    PlayerState state{};
    int teleports = 0;
    bool cutscenes = true, movie_allowed = false;
    std::vector<std::string> collected;
    std::vector<WorldEvent> events;
    std::vector<std::string> hud, remote_messages;

    bool initialize() override { return true; }
    void show_hud_message(const std::string& text) override { hud.push_back(text); }
    void shutdown() override {}
    std::string get_current_level_code() const override { return level; }
    PlayerState read_local_player_state() const override { return state; }
    SavedProgression earned{}, applied{};
    std::vector<std::string> remote_items, remote_collectibles;
    bool show_character = false;
    SavedProgression read_local_saved_progression() const override { return earned; }
    void apply_remote_world_event(const WorldEvent& ev) override {
        if (ev.kind == WorldEventKind::InventoryItem) remote_items.push_back(ev.key);
        if (ev.kind == WorldEventKind::EntityMessage) remote_messages.push_back(ev.key + " " + ev.value);
    }
    void mark_remote_entity_collected(const std::string& name) override { remote_collectibles.push_back(name); }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return true; }
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression& p) override { applied = p; }
    void teleport_local_player(const Vec3&) override { ++teleports; }
    bool execute_game_lua(const std::string& code) override {
        if (code == "__psycoop_cutscene_character = 1") show_character = true;
        if (code == "__psycoop_fresh_story = 1" && level != "STMU") log.push_back("fresh");
        return true;
    }
    void set_cutscenes_enabled(bool on) override { cutscenes = on; }
    void allow_story_movie() override { movie_allowed = true; }
    std::vector<std::string> drain_local_collected_entities() override { return std::exchange(collected, {}); }
    std::vector<WorldEvent> drain_local_world_events() override { return std::exchange(events, {}); }
    bool is_lua_ready() const override { return true; }
    bool is_in_cutscene() const override { return in_scene; }
    void warp_to_level(const std::string& l) override { log.push_back("load " + l); level = l; }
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
    guest.net.stop(); // leaves during the host's scene
    run({&host}, 5);
    REQUIRE(!host.net.session().network_players()[1].connected);
}

// The scripts themselves, with a small stand-in for the game
void run_lua(const std::string& body) {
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
    check(R"(
        __psycoop_level_age = 100
        objects.Dogen = {Name = "Dogen", Type = "ca.characters.Dogen"}
        objects.Gate = {Name = "Gate", Type = "ca.props.Gate"}
        objects.Crate = {Name = "Crate", Type = "ca.props.Crate"}
        scene = Global.cutsceneScript
        function apply(...) __psycoop_apply_world_event(...) end
        function ticks(n) for i = 1, n do __psycoop_tick_scenes() end end
    )");
    check(body);
    lua_close(L);
}

void test_scripts() {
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
        std::string(kSharedLuaHelperChunk4b), std::string("__psycoop_set_area_host(1)"), body}) {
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

} // namespace

int main() {
    test_new_story();
    test_saved_story();
    test_join_during_movie();
    test_waiting_room();
    test_start_without_everyone();
    test_host_leaves_waiting_room();
    test_without_skip_intro();
    test_campaign_party();
    test_campaign_destinations();
    test_independent_travel();
    test_scene_and_teleports();
    test_many_story_changes();
    test_scripts();
    test_story_characters();
    std::puts("test_coop_scenes passed");
}
