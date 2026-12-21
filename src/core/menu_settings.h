#pragma once

// What the in-game menu remembers between launches: the player's name and character, and the last
// Host choices. Kept in a small file of its own in the player's settings folder, so it works when
// the game folder can't be written and doesn't touch the launcher's psycoopdx.ini.
// See "Saved Choices" in docs/in-game-menu.md.

#include "core/config.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace psycoop {

// The choices the menu saves. Everything else still comes from psycoopdx.ini or the launcher.
struct MenuChoices {
    std::string player_name;
    std::string character;
    std::string gamemode;
    std::string start_level;
    std::string server_name;
    bool keep_cutscenes = false;
    bool play_online = false;
    bool public_listing = true;
    // Host rules, as psycoopdx.ini keys and values. BrainMenu checks each one when reading.
    std::vector<std::pair<std::string, std::string>> rules;
};

inline std::string menu_settings_path() {
    namespace fs = std::filesystem;
    fs::path dir;
#if defined(_WIN32)
    if (const char* appdata = std::getenv("APPDATA")) dir = fs::path(appdata) / "PsyCoopDX";
#elif defined(__APPLE__)
    if (const char* home = std::getenv("HOME")) dir = fs::path(home) / "Library" / "Application Support" / "PsyCoopDX";
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg) dir = fs::path(xdg) / "psycoopdx";
    else if (const char* home = std::getenv("HOME")) dir = fs::path(home) / ".config" / "psycoopdx";
#endif
    if (dir.empty()) return {};
    return (dir / "in-game-menu.ini").string();
}

// Keeps only printable text, without the characters the settings file uses, and at most `max` bytes
inline std::string clean_menu_text(const std::string& raw, std::size_t max) {
    std::string out;
    for (unsigned char c : raw) {
        if (c < 0x20 || c == 0x7f || c == '=' || c == '#' || c == ';' || c == '[' || c == ']') continue;
        if (out.size() >= max) break;
        out.push_back(static_cast<char>(c));
    }
    return trim_copy(out);
}

// Fills `out` from the file. False when there is no file, which leaves `out` as it was.
inline bool load_menu_choices(const std::string& path, MenuChoices& out) {
    if (path.empty()) return false;
    std::ifstream in(path);
    if (!in.is_open()) return false;
    std::string line;
    while (std::getline(in, line)) {
        line = trim_copy(line);
        const std::size_t eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        const std::string key = trim_copy(line.substr(0, eq));
        const std::string val = trim_copy(line.substr(eq + 1));
        if (key == "name") out.player_name = clean_menu_text(val, 32);
        else if (key == "character") out.character = clean_menu_text(val, 48);
        else if (key == "gamemode") out.gamemode = clean_menu_text(val, 48);
        else if (key == "start_level") out.start_level = clean_menu_text(val, 16);
        else if (key == "server_name") out.server_name = clean_menu_text(val, 48);
        else if (key == "keep_cutscenes") out.keep_cutscenes = parse_bool_str(val, out.keep_cutscenes);
        else if (key == "play_online") out.play_online = parse_bool_str(val, out.play_online);
        else if (key == "public_listing") out.public_listing = parse_bool_str(val, out.public_listing);
        else if (out.rules.size() < 64) out.rules.emplace_back(clean_menu_text(key, 48), clean_menu_text(val, 48));
    }
    return true;
}

inline bool save_menu_choices(const std::string& path, const MenuChoices& c) {
    if (path.empty()) return false;
    std::error_code ec;
    const std::filesystem::path p(path);
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out.is_open()) return false;
        out << "# Written by the PsyCoopDX in-game menu\n"
            << "name = " << clean_menu_text(c.player_name, 32) << "\n"
            << "character = " << clean_menu_text(c.character, 48) << "\n"
            << "gamemode = " << clean_menu_text(c.gamemode, 48) << "\n"
            << "start_level = " << clean_menu_text(c.start_level, 16) << "\n"
            << "keep_cutscenes = " << (c.keep_cutscenes ? "1" : "0") << "\n"
            << "server_name = " << clean_menu_text(c.server_name, 48) << "\n"
            << "play_online = " << (c.play_online ? "1" : "0") << "\n"
            << "public_listing = " << (c.public_listing ? "1" : "0") << "\n";
        for (const auto& [key, val] : c.rules) out << clean_menu_text(key, 48) << " = " << clean_menu_text(val, 48) << "\n";
        if (!out.good()) return false;
    }
    std::filesystem::rename(tmp, p, ec);
    if (ec) {
        // Some Windows runtimes won't rename over an existing file
        std::error_code ignored;
        std::filesystem::remove(p, ignored);
        ec.clear();
        std::filesystem::rename(tmp, p, ec);
    }
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return false;
    }
    return true;
}

} // namespace psycoop
