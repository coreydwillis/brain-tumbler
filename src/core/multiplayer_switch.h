#pragma once

// Starts and stops multiplayer while the game runs, as often as the player likes.
//
// A script in the game asks for it with a global: BrainTumblerMultiplayer = 1 starts it, 0 stops it. Both ways the
// start menu is loaded again. Loading a level clears Lua's globals, so nothing from one side is left for the other:
// multiplayer's helpers, menu and rules on the way out, and single player's options and doors on the way in.
//
// The shared brain asks with "join", "profile" or "host" instead, and only opens a panel, so the menu stays as it is.
// Backing out stops multiplayer on the same menu. After playing a level, it stops by loading the menu again.
// The shared brain also shows the character picked for multiplayer while multiplayer is stopped.
//
// BRAIN_TUMBLER_MULTIPLAYER says what the game starts with: 1 for multiplayer, or asleep for single player with
// multiplayer ready. It's kept up to date afterwards, because the launcher's library reads it to know whether single
// player's options apply (psytweaks.h).

#include "adapter/engine_adapter.h"
#include "core/menu_settings.h"
#include "mods/collision_box.h"
#include "mods/character_registry.h"

#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace psycoop {

inline constexpr char kMultiplayerVariable[] = "BRAIN_TUMBLER_MULTIPLAYER";

inline std::string multiplayer_variable() {
#if defined(_WIN32)
    char value[16] = {};
    const DWORD size = GetEnvironmentVariableA(kMultiplayerVariable, value, sizeof(value));
    return size < sizeof(value) ? value : "";
#else
    const char* value = std::getenv(kMultiplayerVariable);
    return value ? value : "";
#endif
}

inline bool starts_asleep() { return multiplayer_variable() == "asleep"; }

// The launcher asked for one start menu for every mode, whether or not multiplayer is awake yet
inline bool uses_shared_brain() {
    auto has_shared_tweak = [](const char* name) {
#if defined(_WIN32)
        char buf[512] = {};
        const DWORD n = GetEnvironmentVariableA(name, buf, sizeof(buf));
        const std::string val = (n > 0 && n < sizeof(buf)) ? std::string(buf, n) : std::string();
#else
        const char* raw = std::getenv(name);
        const std::string val = raw ? raw : "";
#endif
        const std::string wrapped = "," + val + ",";
        return wrapped.find(",shared_brain,") != std::string::npos;
    };
    return has_shared_tweak("PSY_TWEAKS") || has_shared_tweak("BT_SHARED_BRAIN");
}

inline bool starts_shared_brain() { return starts_asleep() && uses_shared_brain(); }

inline void set_multiplayer_variable(bool on) {
    const char* value = on ? "1" : "asleep";
#if defined(_WIN32)
    SetEnvironmentVariableA(kMultiplayerVariable, value);
#else
    setenv(kMultiplayerVariable, value, 1);
#endif
}

class MultiplayerSwitch {
public:
    // The first frame. Multiplayer that the game was started with needs no new start menu.
    void begin(bool on) {
        state_ = on ? State::On : State::Off;
        set_multiplayer_variable(on);
    }

    // Where the player's picked character is remembered. Tests point it somewhere else.
    void set_character_file(std::string path) { character_file_ = std::move(path); }
    void set_default_character(std::string name) { default_character_ = std::move(name); }

    bool on() const { return state_ == State::On; }
    // Fully stopped: the player is in a start menu of their own again, or never left single player.
    bool off() const { return state_ == State::Off; }

    // Once a frame, before the rest of multiplayer's work. Nothing else may ask the game for anything unless on() is
    // true afterwards. `start` and `stop` turn the platform's side on and off, and `stop` still has the game as
    // multiplayer left it. `menu_open` says whether the game's journal or pause menu is open.
    template <typename MenuOpen, typename Start, typename Stop>
    void tick(EngineAdapter& game, float dt, MenuOpen&& menu_open, Start&& start, Stop&& stop) {
        if (!game.is_lua_ready()) return;
        if (state_ == State::On || state_ == State::Off) {
            // The game loads nothing while its journal is open, so the request waits until it's closed. The start menu
            // is a menu of its own, so there it doesn't count.
            if (menu_open() && game.ask_game(kLevel, kAnswer) != "STMU") return;
            if (state_ == State::On && in_place_) {
                const std::string level = game.get_current_level_code();
                if (!level.empty() && level != "STMU") in_place_ = false;
            }
            const std::string wanted = game.ask_game(kWanted, kAnswer);
            const int panel = wanted == "join" ? 1 : wanted == "profile" ? 2 : wanted == "host" ? 3 : 0;
            if (state_ == State::Off && panel) {
                set_multiplayer_variable(true);
                state_ = State::On;
                in_place_ = true;
                game.ask_game(kStarted, kAnswer);
                start();
                open_panel(game, panel);
                return;
            } else if (state_ == State::Off && wanted == "1") {
                set_multiplayer_variable(true); // from here on, single player's options stay out of the new menu
                state_ = State::Starting;
            } else if (state_ == State::On && wanted == "0" && in_place_) {
                stop();
                game.restore_game_settings();
                set_multiplayer_variable(false);
                state_ = State::Off;
                in_place_ = false;
                dressed_ = false; // stopping may have put Raz back
                return;
            } else if (state_ == State::On && wanted == "0") {
                stop();
                state_ = State::Stopping;
            } else {
                if (state_ == State::Off && uses_shared_brain()) {
                    game.ask_game(kSolid, kAnswer);
                    show_character(game, dt);
                }
                return;
            }
            dressed_ = false;
            game.restore_game_settings();
            load_menu(game);
            return;
        }
        if (game.ask_game(kMenuIsNew, kAnswer) != "yes") {
            // The game ignores this when it comes just as a menu appears, and a level goes to the menu first
            again_sec_ -= dt;
            if (again_sec_ <= 0.0f) load_menu(game);
            return;
        }
        if (state_ == State::Starting) {
            state_ = State::On;
            start();
        } else {
            game.ask_game(kForgetRoom, kAnswer);
            set_multiplayer_variable(false);
            state_ = State::Off;
        }
    }

private:
    enum class State { Off, Starting, On, Stopping };

    // Scripts for Lua 4.0. They run without multiplayer's helpers.
    static constexpr char kAnswer[] = "BrainTumblerAnswer";
    static constexpr char kLevel[] =
        "BrainTumblerAnswer = strupper(GetCurrentLevelName and GetCurrentLevelName() or '')";
    static constexpr char kWanted[] =
        "BrainTumblerAnswer = BrainTumblerMultiplayer and tostring(BrainTumblerMultiplayer) or '' BrainTumblerMultiplayer = nil";
    // Return to Title keeps Lua's globals, and only loading a level clears them. So a player who is in a level goes to
    // the start menu first, and the menu is then loaded again.
    static constexpr char kLoadMenu[] =
        "BrainTumblerReloading = 1 "
        "local level = strupper(GetCurrentLevelName and GetCurrentLevelName() or '') "
        "local go = __psycoop_orig_load_level or LoadNewLevel "
        "if level == 'STMU' then if go then go('STMU') end "
        "elseif level ~= '' and ReturnToStartMenu then ReturnToStartMenu() end";
    static constexpr char kMenuIsNew[] =
        "BrainTumblerAnswer = '' "
        "if not BrainTumblerReloading and Global and Global.levelScript and GetCurrentLevelName and "
        "strupper(GetCurrentLevelName() or '') == 'STMU' then BrainTumblerAnswer = 'yes' end";
    // Nothing from a room may be left for a save
    static constexpr char kForgetRoom[] = "if Global and Global.prepareNewGame then Global:prepareNewGame() end";
    // While it's off, the launcher's script runs even with multiplayer's helpers loaded, and keeps Raz out of the objects on the shared brain. Elsewhere it does nothing.
    static constexpr char kSolid[] = "BrainTumblerAnswer = '' BrainTumblerStopped = 1 if PsyBrainSolid then PsyBrainSolid() end";
    static constexpr char kStarted[] = "BrainTumblerAnswer = '' BrainTumblerStopped = nil";
    static constexpr char kDoorBox[] = "BrainTumblerAnswer = '' BrainTumblerDoorBox = 1";
    static constexpr char kMarkDressed[] = "BrainTumblerDressed = 1";
    static constexpr char kIsDressed[] = "BrainTumblerAnswer = BrainTumblerDressed and 'yes' or ''";
    static constexpr float kAgainSec = 1.0f;

    // Tells multiplayer's menu which panel the player picked on the shared brain
    void open_panel(EngineAdapter& game, int panel) {
        const char* select[] = {"", "BrainTumblerEntry = 1", "BrainTumblerEntry = 2", "BrainTumblerEntry = 3"};
        game.ask_game(select[panel], kAnswer);
    }

    // Once a second, puts the picked character on a brain that doesn't have it yet. Then, each frame, lets it follow
    // Raz. A level clears the mark on the menu, and nothing of multiplayer's may run in one that doesn't have it, so
    // the level is asked for without multiplayer's helpers.
    void show_character(EngineAdapter& game, float dt) {
        check_sec_ -= dt;
        if (!dressed_ && check_sec_ > 0.0f) return;
        if (game.ask_game(kLevel, kAnswer) != "STMU") {
            game.restore_game_settings(); // single player loads its files as the game had it
            dressed_ = false;
            check_sec_ = kAgainSec;
            return;
        }
        // The step under the Join door is a file of ours. A level clears the script's mark, so it's set again.
        if (collision_box::door_box_ready) {
            game.allow_loose_files();
            game.ask_game(kDoorBox, kAnswer);
        }
        if (dressed_ && game.ask_game(kIsDressed, kAnswer) == "yes") {
            game.get_current_level_code(); // runs the helpers' pass over Raz, which moves the model with him
            return;
        }
        dressed_ = false;
        if (check_sec_ > 0.0f) return;
        check_sec_ = kAgainSec;
        // The choice made in the menu, or else the launcher's
        MenuChoices saved;
        load_menu_choices(character_file_, saved);
        const auto picked = CharacterRegistry::find_by_short_name(
            saved.character.empty() ? default_character_ : saved.character);
        if (!picked || picked->id == CharacterId::Raz) return;
        // The helpers' first pass in a level clears out any stand-in, so it runs before this one is made
        game.get_current_level_code();
        if (game.set_local_character(picked->id)) {
            game.ask_game(kMarkDressed, kAnswer);
            dressed_ = true;
        }
    }

    void load_menu(EngineAdapter& game) {
        again_sec_ = kAgainSec;
        game.ask_game(kLoadMenu, kAnswer);
    }

    bool in_place_ = false; // started from the shared brain, which is still loaded
    bool dressed_ = false;  // the stopped shared brain shows the picked character
    float check_sec_ = 0.0f;
    std::string character_file_ = menu_settings_path();
    std::string default_character_;
    State state_ = State::Off;
    float again_sec_ = 0.0f;
};

// Makes an object as good as new, for the ones that can't be copied
template <typename T>
void renew(T& object) {
    std::destroy_at(&object);
    ::new (static_cast<void*>(&object)) T();
}

} // namespace psycoop
