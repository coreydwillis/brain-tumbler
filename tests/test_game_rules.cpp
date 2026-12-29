// The rules screen and the rules pop-up (src/ui/game_rules.h), with a real host and guest on loopback.
#include "adapter/engine_adapter.h"
#include "mods/gamemode_manager.h"
#include "net/network_manager.h"
#include "ui/game_rules.h"
#include "ui/ingame_overlay_controller.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

using namespace psycoop;
#define REQUIRE(x) do { if (!(x)) { std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {

struct Game final : EngineAdapter {
    std::string level = "CAMA";
    bool cutscene = false;
    PlayerState state{};

    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return level; }
    PlayerState read_local_player_state() const override { return state; }
    SavedProgression read_local_saved_progression() const override { return {}; }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return true; }
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression&) override {}
    void teleport_local_player(const Vec3& p) override { state.position = p; }
    void warp_to_level(const std::string& l) override { level = l; }
    bool is_in_cutscene() const override { return cutscene; }
    bool is_lua_ready() const override { return true; }
    bool execute_game_lua(const std::string&) override { return true; }
};

struct Player {
    CoopNetworkManager net;
    GameModeManager gm;
    Game game;
    InGameOverlayController overlay;
    ChatOverlayState chat;
    QuickMenuOverlayState menu;

    void frame(const OverlayKeySnapshot& keys = {}, float dt = 0.05f) {
        net.tick(game, 0.04f);
        gm.tick(net, 0.04f, &game);
        overlay.tick(keys, dt, net, gm, game, chat, menu);
    }
    void press(bool OverlayKeySnapshot::*key) {
        OverlayKeySnapshot keys;
        keys.*key = true;
        frame(keys);
        frame();
    }
    void type(const std::string& text) {
        press(&OverlayKeySnapshot::f3);
        for (char c : text) {
            OverlayKeySnapshot keys;
            if (c == '/') keys.slash = true;
            else if (c == ' ') keys.space = true;
            else keys.letters[static_cast<std::size_t>(c - 'a')] = true;
            frame(keys);
            frame();
        }
        press(&OverlayKeySnapshot::enter);
    }
    bool popup() const { return menu.open && menu.notice; }
    // The value beside a row that's shown, or "-" when there's no such row
    std::string value(const std::string& label) const {
        for (std::size_t i = 0; i < menu.items.size(); ++i) if (menu.items[i] == label) return menu.shortcuts[i];
        return "-";
    }
};

struct Room {
    Player host, guest;
    Room() {
        host.net.set_lan_broadcast_enabled(false);
        host.net.configure_shared_options(shared_option_values(CoopConfig{}));
        REQUIRE(host.net.start_host(0, "Host"));
        host.gm.set_mode(host.net, GameMode::FreeRoam);
        join();
    }
    ~Room() { guest.net.stop(); host.net.stop(); }
    void join() {
        REQUIRE(guest.net.start_client("127.0.0.1", host.net.local_port(), "Guest"));
        run(1.0f);
        REQUIRE(guest.net.is_connected());
    }
    void run(float seconds) {
        for (float t = 0.0f; t < seconds; t += 0.05f) {
            host.frame();
            guest.frame();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    void press(Player& p, bool OverlayKeySnapshot::*key) { p.press(key); run(0.1f); }
};

void test_text() {
    for (const auto& m : GameModeManager::builtin_modes()) {
        CoopConfig cfg;
        cfg.gamemode = m.id;
        for (const auto& def : GameModeManager::mode_settings()) cfg.mode_settings[def.key] = def.standard;
        REQUIRE(how_to_play(cfg).size() >= 2);
        // With the usual settings the pop-up shows every sentence
        cfg.round_time_sec = 300;
        cfg.score_goal = 100;
        cfg.initial_seekers = 1;
        std::size_t rows = 0;
        for (const auto& line : how_to_play(cfg)) rows += wrap_rules_text(line, kPopupWidth).size();
        if (rows > kPopupHowRows) std::fprintf(stderr, "%s: %zu rows\n", std::string(m.id).c_str(), rows);
        REQUIRE(rows <= kPopupHowRows);
        // Also with every setting at its ends, as the longest lines come from there
        for (const bool most : {false, true}) {
            for (const auto& def : GameModeManager::mode_settings()) cfg.mode_settings[def.key] = most ? def.max : def.min;
            cfg.round_time_sec = most ? 600 : 30;
            cfg.revive_sec = most ? 5 : 0;
            for (const auto& line : how_to_play(cfg)) {
                if (line.size() > 62 || line.find("  ") != std::string::npos) std::fprintf(stderr, "%s\n", line.c_str());
                REQUIRE(line.size() <= 62); // longer ones don't fit the menu
            }
        }
    }
    // How a story starts isn't a rule to play by, and guests can't tell what the host picked
    for (const auto& r : menu_rules()) {
        const std::string key = r.key;
        if (key == "show_story_intro" || key == "wait_for_players" || key == "coop_save_slot") REQUIRE(!is_player_rule(r));
    }
    CoopConfig cfg;
    cfg.gamemode = "king_of_the_mind";
    cfg.score_goal = 300;
    cfg.round_time_sec = 90;
    cfg.mode_settings = {{"koth_move", 45.0f}, {"koth_teams", 1.0f}};
    std::string all;
    for (const auto& line : how_to_play(cfg)) all += line + "\n";
    REQUIRE(all.find("First to 300 points wins. After 1:30, most points wins.") != std::string::npos);
    REQUIRE(all.find("every 45 seconds") != std::string::npos && all.find("red against blue") != std::string::npos);
    cfg.mode_settings["koth_teams"] = 0.0f;
    REQUIRE(how_to_play(cfg).size() == 5);

    REQUIRE((wrap_rules_text("one two  three", 7) == std::vector<std::string>{"one two", "three"}));
    REQUIRE(wrap_rules_text("", 7).empty());
    REQUIRE(wrap_rules_text("unbreakable", 4).size() == 1);

    // "(0 Is Never)" and game units are put in words
    for (const auto& r : menu_rules()) {
        const std::string key = r.key;
        CoopConfig c;
        if (key == "modeset_hide_sight") REQUIRE(rule_badge(r, c) == "NEVER" && rule_label(r).find('(') == std::string::npos);
        if (key == "modeset_lava_rise") REQUIRE(rule_badge(r, c) == "FITS THE MAP");
        if (key == "modeset_zone_start") REQUIRE(rule_badge(r, c) == "28 m");
        c.gravity_pct = 110;
        if (key == "gravity_pct") REQUIRE(rule_badge(r, c) == "110%");
    }
}

void test_guest_reads_the_rules() {
    Room room;
    // The Hangout with its normal rules has nothing to say
    room.run(3.0f);
    REQUIRE(!room.guest.popup() && !room.host.popup());

    GameModeRules rules;
    rules.round_time_sec = 240.0f;
    rules.score_goal = 150;
    room.host.gm.configure_rules(rules);
    REQUIRE(room.host.gm.handle_chat_command(room.host.net, &room.host.game, "/mode koth"));
    REQUIRE(room.host.gm.handle_chat_command(room.host.net, &room.host.game, "/modeset koth_move 60"));
    room.run(2.5f);
    // Both see the same pop-up, which leaves the player and the keys alone
    for (Player* p : {&room.host, &room.guest}) {
        REQUIRE(p->popup() && p->menu.title == "King of the Mind");
        REQUIRE(p->menu.items.front() == "Stand in the golden beacon to score.");
        REQUIRE(p->value("Beacon Moves Every") == "60s" && p->value("Round Length") == "4:00" && p->value("Target Score") == "150");
        REQUIRE(!p->overlay.locks_controls() && !p->overlay.hides_game_keys() && p->menu.selected_index == -1);
        for (const auto& row : p->menu.items) REQUIRE(row.size() <= kPopupWidth + 2);
        REQUIRE(p->menu.items.size() <= 14); // what fits on Windows without scrolling
    }
    // It goes away by itself, and doesn't come back when the round starts with the same rules
    room.run(16.0f);
    REQUIRE(!room.guest.popup());
    REQUIRE(room.host.gm.start_active_mode_round(room.host.net, &room.host.game));
    room.run(1.0f);
    REQUIRE(room.host.gm.round_in_progress(room.guest.net) && !room.guest.popup());

    // The next round has silly rules, so it's shown again
    REQUIRE(room.host.gm.stop_round(room.host.net, &room.host.game));
    room.host.gm.apply_chaos_mutator(room.host.net, &room.host.game, 1);
    room.run(1.0f);
    REQUIRE(!room.guest.popup());
    REQUIRE(room.host.gm.start_active_mode_round(room.host.net, &room.host.game));
    room.run(0.5f);
    REQUIRE(room.guest.popup() && room.guest.value("Chaos Rules") == "MOON GIANTS");

    // F2 takes it away. Read the Rules is on the first page, for a guest too.
    room.press(room.guest, &OverlayKeySnapshot::f2);
    REQUIRE(room.guest.menu.open && !room.guest.menu.notice);
    int presses = 0;
    while (room.guest.menu.items[static_cast<std::size_t>(room.guest.menu.selected_index)] != "Read the Rules...") {
        REQUIRE(++presses < 30);
        room.press(room.guest, &OverlayKeySnapshot::down);
    }
    room.press(room.guest, &OverlayKeySnapshot::enter);
    REQUIRE(room.guest.menu.title == "RULES  |  King of the Mind" && room.guest.overlay.locks_controls());
    REQUIRE(room.guest.value("Chaos Rules") == "MOON GIANTS" && room.guest.value("Party Playlist") == "OFF");
    REQUIRE((room.guest.menu.tabs == std::vector<std::string>{"HOW TO PLAY", "CHANGED", "THIS MODE", "EVERYONE"}));
    room.press(room.guest, &OverlayKeySnapshot::right);
    REQUIRE(room.guest.value("Gravity") == "Moon" && room.guest.value("Player Size") == "160%");
    REQUIRE(room.guest.value("Friendly Fire") == "-"); // it comes with this mode's rounds
    room.press(room.guest, &OverlayKeySnapshot::right);
    REQUIRE(room.guest.value("Beacon Moves Every") == "60s" && room.guest.value("Red and Blue Teams") == "OFF");
    room.press(room.guest, &OverlayKeySnapshot::right);
    REQUIRE(room.guest.value("Friendly Fire") == "ON" && room.guest.value("Gravity") == "Moon");
    REQUIRE(room.guest.value("Always-On Host") == "-" && room.guest.value("Rules Pop-Up") == "-");
    // It follows the host while it's open
    room.host.net.set_friendly_fire(false, &room.host.game);
    room.run(0.5f);
    REQUIRE(room.guest.value("Friendly Fire") == "OFF");
    room.press(room.guest, &OverlayKeySnapshot::escape);
    REQUIRE(room.guest.menu.open && room.guest.menu.title.rfind("MULTIPLAYER", 0) == 0);
    room.press(room.guest, &OverlayKeySnapshot::escape);
    REQUIRE(!room.guest.menu.open && !room.guest.popup());

    // From chat, Esc closes it
    room.guest.type("/rules");
    room.run(0.2f);
    REQUIRE(room.guest.menu.title == "RULES  |  King of the Mind");
    room.press(room.guest, &OverlayKeySnapshot::escape);
    REQUIRE(!room.guest.menu.open);
}

// Friendly fire that a mode turns on for its rounds isn't something the host changed
void test_round_friendly_fire() {
    for (const char* mode : {"lava", "br", "brain", "koth", "crown"}) {
        Room room;
        REQUIRE(room.host.gm.handle_chat_command(room.host.net, &room.host.game, std::string("/mode ") + mode));
        REQUIRE(room.host.gm.start_active_mode_round(room.host.net, &room.host.game));
        room.run(0.5f);
        for (int i = 0; i < 15 && !room.guest.net.friendly_fire(); ++i) room.run(1.0f); // Battle Royale waits for the sky drop
        REQUIRE(room.guest.net.friendly_fire());
        const CoopConfig cfg = rules_in_use(room.guest.net, room.guest.gm);
        REQUIRE(normal_rules(cfg).friendly_fire);
    }
}

void test_wildlife_defaults() {
    Room room;
    auto& host = room.host;
    REQUIRE(!host.net.attack_passive_animals() && host.net.peaceful_aggressive_animals());
    host.gm.set_mode(host.net, GameMode::HideAndSeek, &host.game);
    REQUIRE(!host.net.attack_passive_animals() && host.net.peaceful_aggressive_animals());
    host.gm.set_mode(host.net, GameMode::Coop, &host.game);
    REQUIRE(host.net.attack_passive_animals() && !host.net.peaceful_aggressive_animals());
    host.gm.set_mode(host.net, GameMode::BattleRoyale, &host.game);
    REQUIRE(!host.net.attack_passive_animals() && host.net.peaceful_aggressive_animals());
    host.net.set_attack_passive_animals(true, &host.game);
    host.net.set_peaceful_aggressive_animals(false, &host.game);
    host.gm.set_mode(host.net, GameMode::MentalRace, &host.game);
    REQUIRE(host.net.attack_passive_animals() && !host.net.peaceful_aggressive_animals());
}

void test_wildlife_explicit_defaults() {
    Room room;
    auto& host = room.host;
    host.gm.set_mode(host.net, GameMode::Coop, &host.game);
    // Choosing the current default is still an explicit host choice.
    host.net.set_attack_passive_animals(true);
    host.net.set_peaceful_aggressive_animals(false);
    host.gm.set_mode(host.net, GameMode::FreezeTag, &host.game);
    REQUIRE(host.net.attack_passive_animals() && !host.net.peaceful_aggressive_animals());
}

void test_host_choices() {
    Room room;
    room.host.net.set_rules_popup(false, &room.host.game);
    REQUIRE(room.host.gm.handle_chat_command(room.host.net, &room.host.game, "/mode lava"));
    room.run(3.0f);
    REQUIRE(!room.host.popup() && !room.guest.popup());

    // Off, the host can still show it once. A guest can't.
    REQUIRE(room.guest.gm.handle_chat_command(room.guest.net, &room.guest.game, "/rules show"));
    REQUIRE(room.guest.gm.handle_chat_command(room.guest.net, &room.guest.game, "/rules popup on"));
    room.run(0.5f);
    REQUIRE(!room.host.popup() && !room.guest.popup() && !room.guest.net.rules_popup());
    REQUIRE(room.host.gm.handle_chat_command(room.host.net, &room.host.game, "/rules show"));
    room.run(0.5f);
    REQUIRE(room.host.popup() && room.guest.popup());
    // Friendly fire comes with this mode's rounds, so it isn't something the host changed
    REQUIRE(room.host.gm.start_active_mode_round(room.host.net, &room.host.game));
    room.run(0.5f);
    REQUIRE(room.guest.popup() && room.guest.value("Friendly Fire") == "-");

    // It waits for a cutscene to end
    room.guest.game.cutscene = true;
    room.run(16.0f);
    REQUIRE(!room.guest.popup() && !room.host.popup());
    room.guest.game.cutscene = false;
    room.run(0.2f);
    REQUIRE(room.guest.popup());

    // On again. Someone who joins sees it, and one that was shown before they joined doesn't count.
    REQUIRE(room.host.gm.handle_chat_command(room.host.net, &room.host.game, "/rules popup on"));
    room.guest.net.stop();
    room.run(0.5f);
    REQUIRE(!room.guest.popup());
    room.join();
    room.run(2.0f);
    REQUIRE(room.guest.popup());
    room.guest.net.stop();
    room.run(0.5f);
    room.host.net.set_rules_popup(false, &room.host.game);
    room.join();
    room.run(3.0f);
    REQUIRE(!room.guest.popup());
}

void test_playlist_boss() {
    Room room;
    REQUIRE(room.host.gm.set_mode_by_id(room.host.net, "boss_rush", &room.host.game));
    const auto read = [&] { return how_to_play(room.host.net, room.host.gm, rules_in_use(room.host.net, room.host.gm)); };
    REQUIRE(read()[0] == "Fight the bosses back to back as a team.");
    room.host.gm.set_party_playlist(room.host.net, &room.host.game, true, false);
    const auto lines = read();
    REQUIRE(lines[0] == "Beat one random boss as a team." && lines[1].find("10 minutes") != std::string::npos);
    room.host.gm.handle_chat_command(room.host.net, nullptr, "/modeset boss_count 1");   // still a run with no time limit
    room.host.gm.start_boss_rush(room.host.net, &room.host.game);   // a full run, started by hand
    REQUIRE(read()[1].find("10 minutes") == std::string::npos);
}

void test_mod_mode() {
    Room room;
    CustomMode mode;
    mode.id = "mod_snipe";
    mode.name = "Sniper";
    mode.blurb = "Hit people from far away.";
    mode.run = [](CustomMode::Event, CoopNetworkManager&, EngineAdapter*, float) { return true; };
    REQUIRE(room.host.gm.add_custom_mode(mode));
    REQUIRE(room.host.gm.set_mode_by_id(room.host.net, "mod_snipe", &room.host.game));
    room.run(2.5f);
    REQUIRE(room.guest.popup() && room.guest.menu.title == "Sniper");
    REQUIRE(room.guest.menu.items.front() == "Hit people from far away.");

    // A mod doesn't have to describe its mode
    mode.id = "mod_plain";
    mode.name = "Plain";
    mode.blurb = "";
    REQUIRE(room.host.gm.add_custom_mode(mode));
    REQUIRE(room.host.gm.set_mode_by_id(room.host.net, "mod_plain", &room.host.game));
    room.run(2.5f);
    REQUIRE(room.guest.popup() && room.guest.menu.title == "Plain");
    REQUIRE(room.guest.menu.items.front() == "This mod doesn't say how to play.");
}

} // namespace

int main() {
    test_text();
    test_guest_reads_the_rules();
    test_round_friendly_fire();
    test_wildlife_defaults();
    test_wildlife_explicit_defaults();
    test_host_choices();
    test_playlist_boss();
    test_mod_mode();
    std::puts("game rules: all passed");
    return 0;
}
