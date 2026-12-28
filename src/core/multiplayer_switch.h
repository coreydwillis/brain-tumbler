#pragma once

// Starts and stops multiplayer while the game runs, as often as the player likes.
//
// A script in the game asks for it with a global: BrainTumblerMultiplayer = 1 starts it, 0 stops it. Both ways the
// start menu is loaded again. Loading a level clears Lua's globals, so nothing from one side is left for the other:
// multiplayer's helpers, menu and rules on the way out, and single player's options and doors on the way in.
//
// BRAIN_TUMBLER_MULTIPLAYER says what the game starts with: 1 for multiplayer, or asleep for single player with
// multiplayer ready. It's kept up to date afterwards, because the launcher's library reads it to know whether single
// player's options apply (psytweaks.h).

#include "adapter/engine_adapter.h"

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
            const std::string wanted = game.ask_game(kWanted, kAnswer);
            if (state_ == State::Off && (wanted == "1" || wanted == "join" || wanted == "profile" || wanted == "host")) {
                // Reloading STMU discards the script that made the request. Carry only a known panel across it.
                entry_ = wanted == "join" ? 1 : wanted == "profile" ? 2 : wanted == "host" ? 3 : 0;
                set_multiplayer_variable(true); // from here on, single player's options stay out of the new menu
                state_ = State::Starting;
            } else if (state_ == State::On && wanted == "0") {
                stop();
                state_ = State::Stopping;
            } else {
                return;
            }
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
            if (entry_) {
                const char* select[] = {"", "BrainTumblerEntry = 1", "BrainTumblerEntry = 2", "BrainTumblerEntry = 3"};
                game.ask_game(select[entry_], kAnswer);
                entry_ = 0;
            }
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
    static constexpr float kAgainSec = 1.0f;

    void load_menu(EngineAdapter& game) {
        again_sec_ = kAgainSec;
        game.ask_game(kLoadMenu, kAnswer);
    }

    int entry_ = 0;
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
