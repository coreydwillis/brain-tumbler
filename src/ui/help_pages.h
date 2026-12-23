#pragma once

// The Help shown on the brain menu and in the quick menu. The only copy of this text in the game.

#include "mods/gamemode_manager.h"

#include <string>
#include <vector>

namespace psycoop {

struct HelpLine {
    std::string text;
    std::string badge; // a key or a short label at the right
    std::string about; // shown above the list while the line is picked
};

struct HelpPage {
    std::string title;
    std::string tab; // the short name on the quick menu's tabs
    std::vector<HelpLine> lines;
};

inline const std::vector<HelpPage>& help_pages() {
#if defined(__APPLE__)
    static const char* k[] = {"OPT+2", "OPT+3 OR /", "B", "OPT+4", "OPT+5", "OPT+6", "OPT+7", "OPT+8", "OPT+9", "OPT+0", "OPT+DEL"};
#else
    static const char* k[] = {"F2", "F3 OR /", "B", "F4", "F5", "F6", "F7", "F8", "TAB OR F9", "F10", "F12"};
#endif
    static const std::vector<HelpPage> pages = [] {
        std::vector<HelpPage> out = {
            {"How to Play Together", "HOW TO PLAY",
             {{"Join a Game: pick a room from the online list, a local game,", "", ""},
              {"or type a room code, an invite or an address.", "", ""},
              {"Host a Game: pick a mode and world, then Start Hosting.", "", ""},
              {"Online rooms get a code like CAMP-482 to share with friends.", "", ""},
              {"Profile: your character, name, Options and this Help.", "", ""},
              {"Leave a game any time to come back to the brain.", "", ""}}},
            {"Hotkeys", "KEYS",
             {{"Quick menu and character browser", k[0], ""},
              {"Quick menu on a controller", "L3 + R3", "Press both sticks in. Chat and emotes are in the menu."},
              {"Chat and commands", k[1], ""},
              {"Emote wheel", k[2], ""},
              {"Quick emote and rally", k[3], ""},
              {"Drop a waypoint ping", k[4], ""},
              {"Next character", k[5], ""},
              {"Warp to a teammate", k[6], ""},
              {"Bring everyone to you (host)", k[7], ""},
              {"Players, ping and scores", k[8], ""},
              {"Start or restart a round (host)", k[9], ""},
              {"Leave the game (press twice)", k[10], ""}}},
            {"Chat Commands", "COMMANDS",
             {{"Type /help in chat for every command.", "", ""},
              {"/char <name> or /char random", "CHARACTER", ""},
              {"/tp <player>, /unstuck", "MOVING", ""},
              {"/mode <name>, /vote <mode>", "MODES", ""},
              {"/ready, /readycheck", "ROUNDS", ""},
              {"/w <player> <message>, /players", "PLAYERS", ""},
              {"/invite", "SHARE", ""},
              {"/radar, /compacthud, /photo", "HUD", ""},
              {"/kick, /ban, /lock (host)", "HOST", ""}}},
        };
        HelpPage modes{"What Each Mode Is", "MODES", {}};
        const auto& all = GameModeManager::builtin_modes();
        for (std::size_t row = 0; row < all.size(); ++row) {
            const auto& mode = all[GameModeManager::mode_at_row(row)];
            modes.lines.push_back({mode.name, "", mode.blurb});
        }
        out.push_back(std::move(modes));
        return out;
    }();
    return pages;
}

} // namespace psycoop
