#pragma once

#include "sync/sync_types.h"
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

namespace psycoop {

struct CoopConfig {
    std::string mode = "standby"; // "host", "client", or "standby"
    std::string host_ip = "127.0.0.1";
    std::uint16_t port = 27777;
    std::string player_name = "Raz";
    std::string character = "raz";
    std::string gamemode = "coop"; // "coop", "hide_and_seek", "tag"
};

inline std::string trim_copy(const std::string& s) {
    const std::size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return {};
    const std::size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

// Loads psycoopdx.ini if present, then overlays PSYCOOP_* environment variables
inline CoopConfig load_coop_config(const std::string& ini_path = "psycoopdx.ini") {
    CoopConfig cfg;

    std::ifstream in(ini_path);
    if (in.is_open()) {
        std::string line;
        while (std::getline(in, line)) {
            line = trim_copy(line);
            if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[') {
                continue;
            }
            const std::size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = trim_copy(line.substr(0, eq));
            const std::string val = trim_copy(line.substr(eq + 1));

            if (key == "mode") cfg.mode = val;
            else if (key == "host") cfg.host_ip = val;
            else if (key == "port") cfg.port = static_cast<std::uint16_t>(std::atoi(val.c_str()));
            else if (key == "name") cfg.player_name = val;
            else if (key == "character") cfg.character = val;
            else if (key == "gamemode") cfg.gamemode = val;
        }
    }

    if (const char* v = std::getenv("PSYCOOP_MODE")) cfg.mode = v;
    if (const char* v = std::getenv("PSYCOOP_HOST")) cfg.host_ip = v;
    if (const char* v = std::getenv("PSYCOOP_PORT")) cfg.port = static_cast<std::uint16_t>(std::atoi(v));
    if (const char* v = std::getenv("PSYCOOP_NAME")) cfg.player_name = v;
    if (const char* v = std::getenv("PSYCOOP_CHAR")) cfg.character = v;
    if (const char* v = std::getenv("PSYCOOP_GAMEMODE")) cfg.gamemode = v;

    return cfg;
}

} // namespace psycoop
