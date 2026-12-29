// Starting and stopping multiplayer in a running game, with a stand-in for the game that treats its scripts like the real
// one: loading a level clears Lua's globals, and Return to Title keeps them.
#include <algorithm>
#include "core/multiplayer_start.h"
#include "core/server_console.h"
#include "mods/lua_mod_host.h"

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

using namespace psycoop;
#define REQUIRE(x) do { if (!(x)) { std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {

struct Game final : EngineAdapter {
    lua_State* L = nullptr;
    std::string level;
    int ignore_loads = 0;   // the game ignores the first ones after a menu appears
    int loads = 0, restored = 0, forgotten = 0;
    std::vector<CharacterId> characters;       // each one put on the brain
    bool set_local_character(CharacterId id) override { characters.push_back(id); return true; }
    std::vector<std::string> options_in_menu;   // whose options were on in each new menu
    bool helpers = false, lua_ready = true, journal = false;

    explicit Game(const std::string& at) { load(at); }
    ~Game() override { lua_close(L); }

    void load(const std::string& to) {
        if (L) lua_close(L);
        L = luaL_newstate();
        luaL_requiref(L, "_G", luaopen_base, 1);
        luaL_requiref(L, "string", luaopen_string, 1);
        level = to;
        helpers = false;
        run("strupper = string.upper Global = {levelScript = {}} forgotten = 0 "
            "function Global:prepareNewGame() forgotten = forgotten + 1 end "
            "function GetCurrentLevelName() return level end "
            "function LoadNewLevel(to) next_level = to end "
            "function ReturnToStartMenu() returning = 1 end");
        run(("level = '" + level + "'").c_str());
        ++loads;
        options_in_menu.push_back(multiplayer_variable());
    }
    void run(const char* code) {
        if (luaL_dostring(L, code)) {
            std::fprintf(stderr, "%s\n%s\n", lua_tostring(L, -1), code);
            std::exit(1);
        }
    }
    std::string text(const char* name) {
        lua_getglobal(L, name);
        const char* value = lua_tostring(L, -1);
        const std::string result = value ? value : "";
        lua_pop(L, 1);
        return result;
    }
    // What the game does after a frame
    void end_frame() {
        if (text("returning") == "1") {
            run("returning = nil level = 'STMU'");
            level = "STMU";
        } else if (const std::string to = text("next_level"); !to.empty()) {
            run("next_level = nil");
            if (journal) return;   // it loads nothing while the journal is open
            if (ignore_loads > 0) --ignore_loads;
            else load(to);
        }
    }

    bool initialize() override { return true; }
    void shutdown() override {}
    bool is_lua_ready() const override { return lua_ready; }
    mutable int polls = 0;                     // the helpers' pass, which moves the model with Raz
    std::string get_current_level_code() const override { ++polls; return level; }
    PlayerState read_local_player_state() const override { return {}; }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return true; }
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression&) override {}
    std::string ask_game(const char* script, const char* global) override {
        run(script);
        forgotten += std::atoi(text("forgotten").c_str());
        run("forgotten = 0");
        return text(global);
    }
    int loose = 0;                             // times our own files were allowed
    void allow_loose_files() override { ++loose; }
    void restore_game_settings() override { ++restored; }
    // Multiplayer loads its helpers the first time it asks for anything
    bool execute_game_lua(const std::string&) override {
        if (!helpers) run("__psycoop_helpers_loaded = 1 __psycoop_orig_load_level = LoadNewLevel LoadNewLevel = function() error('kept in the room') end");
        helpers = true;
        return true;
    }
};

struct Hud {
    std::string status = "?";
    bool menu = true;
    void set_status_line(const std::string& line) { status = line; }
    void set_mode_panel(const ModeHudPanel&) {}
    void set_roster_lines(const std::vector<std::string>&, bool) {}
    void set_chat_overlay(const ChatOverlayState&) {}
    void set_quick_menu(const QuickMenuOverlayState& state) { menu = state.open; }
};

struct Runtime {
    Game& adapter;
    CoopNetworkManager net;
    GameModeManager gamemode;
    ServerConsole console;
    DiscordPresence discord;
    CoopHotkeyState hotkeys;
    InGameOverlayController overlay;
    BrainMenu brain_menu;
    LuaModHost mods;
    GameModeFxState gamemode_fx;
    MultiplayerSwitch power;
    Hud hud;
    int starts = 0, stops = 0;
    std::vector<std::string> told;

    void frame(float dt = 0.1f) {
        power.tick(adapter, dt, [this] { return adapter.journal; }, [this] {
            ++starts;
            CoopConfig cfg;
            cfg.mode = "host";
            cfg.join_invite = "braintumbler://used";
            cfg.discord_presence = false;
            start_multiplayer(*this, config_for_later_start(cfg), {}, [](const std::string&) {},
                             [this](const std::string& line) { told.push_back(line); }, [](const CoopConfig&) {});
        }, [this] {
            ++stops;
            stop_multiplayer(*this, hud);
        });
        if (power.on()) net.tick(adapter, dt);
        adapter.end_frame();
    }
    void frames(int count) { for (int i = 0; i < count; ++i) frame(); }
};

void host(Runtime& s) {
    CoopConfig cfg;
    cfg.mode = "host";
    cfg.gamemode = "freeroam";
    cfg.discord_presence = false;
    cfg.port = 39217;
    apply_session_config(s, cfg);
    REQUIRE(start_session(s, cfg, [](const std::string&) {}, [](const std::string&) {}));
    REQUIRE(s.net.role() == NetworkRole::Host);
}

void set_tweaks(const char* value) {
#ifdef _WIN32
    _putenv_s("PSY_TWEAKS", value);
#else
    setenv("PSY_TWEAKS", value, 1);
#endif
}

// Only the menu with three multiplayer doors says to walk to one
void test_door_hint() {
    for (const char* tweaks : {"", "shared_brain"}) {
        set_tweaks(tweaks);
        Game game("STMU");
        Runtime s{game};
        s.power.begin(false);
        game.run("BrainTumblerMultiplayer = 'join'");
        s.frames(40);
        REQUIRE(s.power.on());
        const bool hinted = std::any_of(s.told.begin(), s.told.end(),
            [](const std::string& line) { return line.find("Walk to a door") != std::string::npos; });
        REQUIRE(hinted == !*tweaks);
    }
    set_tweaks("");
}

// Off, on, a room, off and on again, as often as the player likes
void test_starts_and_stops_again() {
    Game game("STMU");
    Runtime s{game};
    s.power.begin(false);
    REQUIRE(s.power.off() && multiplayer_variable() == "asleep");
    s.frames(20);
    REQUIRE(s.starts == 0 && game.loads == 1 && !game.helpers);   // asleep, it leaves the game alone

    // The shared brain's panels start and stop multiplayer on the menu that is already there
    for (int round = 1; round <= 3; ++round) {
        const char* entries[] = {"", "join", "profile", "host"};
        game.run((std::string("BrainTumblerMultiplayer = '") + entries[round] + "'").c_str());
        s.frame();
        REQUIRE(s.power.on() && s.starts == round && s.brain_menu.enabled() && s.net.role() == NetworkRole::Disconnected);
        REQUIRE(game.loads == 1 && multiplayer_variable() == "1" && pad_input().listening());
        REQUIRE(game.text("BrainTumblerEntry") == std::to_string(round));
        REQUIRE(game.text("BrainTumblerStopped").empty());
        overlay_mouse().set_capturing(true);
        game.run("BrainTumblerMultiplayer = 0");
        s.frame();
        REQUIRE(s.power.off() && s.stops == round && game.loads == 1 && multiplayer_variable() == "asleep");
        REQUIRE(!overlay_mouse().capturing() && !pad_input().listening() && !s.brain_menu.enabled());
        REQUIRE(game.restored == round && game.forgotten == 0);
    }
}

// The stopped shared brain shows the character picked in the menu, or else the launcher's, again after multiplayer
void test_shows_the_picked_character() {
#if defined(_WIN32)
    _putenv_s("PSY_TWEAKS", "shared_brain");
#else
    setenv("PSY_TWEAKS", "shared_brain", 1);
#endif
    const auto file = std::filesystem::temp_directory_path() / "psycoop_test_switch_character.ini";
    const auto lili = CharacterRegistry::find_by_short_name("Lili")->id;
    for (const bool saved : {false, true}) {
        std::filesystem::remove(file);
        if (saved) {
            MenuChoices choices;
            choices.character = "Lili";
            save_menu_choices(file.string(), choices);
        }
        Game game("STMU");
        Runtime s{game};
        s.power.set_character_file(file.string());
        s.power.set_default_character(saved ? "Raz" : "Lili");
        s.power.begin(false);
        // The step under the Join door is asked for only once its model has been written
        collision_box::door_box_ready = saved;
        s.frames(3);
        REQUIRE((game.loose > 0) == saved && (game.text("BrainTumblerDoorBox") == "1") == saved);
        REQUIRE(game.characters == std::vector<CharacterId>{lili});
        game.run("BrainTumblerMultiplayer = 'profile'");
        s.frame();
        game.run("BrainTumblerMultiplayer = 0");
        s.frame();
        s.frames(120);
        REQUIRE((game.characters == std::vector<CharacterId>{lili, lili}));
        const int polls = game.polls;
        s.frames(10);
        REQUIRE(game.polls >= polls + 10); // every frame, so the model follows Raz
        // The launcher's script runs again, although multiplayer's helpers may still be loaded
        REQUIRE(game.text("BrainTumblerStopped") == "1");
    }
    std::filesystem::remove(file);
    collision_box::door_box_ready = false;
#if defined(_WIN32)
    _putenv_s("PSY_TWEAKS", "");
#else
    unsetenv("PSY_TWEAKS");
#endif
}

// Off, on with a menu of its own, a room, off and on again, as often as the player likes
void test_reloads_for_its_own_menu() {
    Game game("STMU");
    Runtime s{game};
    s.power.begin(false);
    for (int round = 1; round <= 3; ++round) {
        game.run("BrainTumblerMultiplayer = 1");
        game.ignore_loads = round - 1;
        s.frame();
        REQUIRE(!s.power.on() && !s.power.off());
        s.frames(40);
        REQUIRE(s.power.on() && s.starts == round && s.brain_menu.enabled() && s.net.role() == NetworkRole::Disconnected);
        REQUIRE(game.options_in_menu.back() == "1");   // single player's options stayed out of this menu
        REQUIRE(pad_input().listening() && game.text("BrainTumblerReloading").empty());
        const int loads = game.loads;
        s.frames(20);
        REQUIRE(game.loads == loads);

        host(s);
        s.frames(5);
        REQUIRE(game.helpers);
        overlay_mouse().set_capturing(true);
        game.forgotten = 0;
        game.run("BrainTumblerMultiplayer = 0");
        s.frame();
        REQUIRE(s.stops == round && s.net.role() == NetworkRole::Disconnected && !s.power.off());
        REQUIRE(!overlay_mouse().capturing() && !pad_input().listening() && !s.brain_menu.enabled());
        REQUIRE(s.hud.status.empty() && !s.hud.menu);
        s.frames(40);
        REQUIRE(s.power.off() && !game.helpers && game.text("__psycoop_helpers_loaded").empty());
        REQUIRE(game.forgotten == 1 && multiplayer_variable() == "asleep");
        REQUIRE(game.restored == round * 2);
    }
}

// Return to Title keeps the globals, so a player in a level goes through it and the menu is loaded again
void test_from_a_level() {
    Game game("CABU");
    Runtime s{game};
    s.power.begin(true);
    REQUIRE(s.power.on() && multiplayer_variable() == "1");
    game.execute_game_lua("");
    game.run("BrainTumblerMultiplayer = 0");
    s.frame();
    REQUIRE(game.level == "STMU" && game.helpers);
    s.frames(3);
    REQUIRE(!s.power.off());   // that menu still has multiplayer's scripts
    s.frames(20);
    REQUIRE(s.power.off() && !game.helpers && game.loads == 2);
}

// The room keeps running until the journal is closed
void test_waits_for_the_journal() {
    Game game("CABU");
    Runtime s{game};
    s.power.begin(true);
    host(s);
    game.journal = true;
    game.run("BrainTumblerMultiplayer = 0");
    s.frames(20);
    REQUIRE(s.power.on() && s.stops == 0 && s.net.role() == NetworkRole::Host && game.level == "CABU");
    game.journal = false;
    s.frames(30);
    REQUIRE(s.power.off() && s.stops == 1);

    game.journal = true;   // the start menu is a menu of its own
    game.run("BrainTumblerMultiplayer = 1");
    s.frame();
    REQUIRE(!s.power.off());
}

// Asking for what it already does changes nothing, and it waits while the game has no Lua
void test_nothing_to_do() {
    Game game("STMU");
    Runtime s{game};
    s.power.begin(false);
    game.run("BrainTumblerMultiplayer = 0");
    s.frames(5);
    REQUIRE(s.power.off() && game.loads == 1 && game.text("BrainTumblerMultiplayer").empty());
    game.run("BrainTumblerMultiplayer = 1");
    game.lua_ready = false;
    s.frames(5);
    REQUIRE(s.power.off());
    game.lua_ready = true;
    s.frames(5);
    REQUIRE(s.power.on());
    game.run("BrainTumblerMultiplayer = 1");
    s.frames(5);
    REQUIRE(s.power.on() && s.starts == 1);
}

// Both sticks pressed in open the quick menu in multiplayer. In single player the game gets them.
void test_sticks() {
    for (const bool on : {true, false}) {
        pad_input().set_listening(on);
        XInputFilter filter;
        XInputFilter::Gamepad pad{};
        pad.buttons = 0x00C0;
        std::uint32_t packet = 1;
        filter.apply(false, packet, pad);
        REQUIRE(pad.buttons == (on ? 0 : 0x00C0));
    }
    pad_input().set_listening(true);
}

} // namespace

int main() {
    // The menu's settings go in a folder of their own
    const auto home = std::filesystem::temp_directory_path() / "test_multiplayer_switch";
    std::filesystem::remove_all(home);
    std::filesystem::create_directories(home);
#if defined(_WIN32)
    _putenv_s("LOCALAPPDATA", home.string().c_str());
    _putenv_s("APPDATA", home.string().c_str());
#else
    setenv("HOME", home.string().c_str(), 1);
    unsetenv("XDG_CONFIG_HOME");
    unsetenv("XDG_DATA_HOME");
#endif
    test_door_hint();
    test_starts_and_stops_again();
    test_reloads_for_its_own_menu();
    test_shows_the_picked_character();
    test_from_a_level();
    test_waits_for_the_journal();
    test_nothing_to_do();
    test_sticks();
    std::puts("Multiplayer starts and stops in a running game");
    return 0;
}
