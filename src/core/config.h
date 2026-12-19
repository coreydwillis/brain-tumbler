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
    bool skip_intro = true;        // Skip opening logos/menus and warp directly into start_level
    bool keep_cutscenes = false;   // true = Story Co-op (keep cutscenes); false = Free-Roam Co-op
    std::string start_level = "CAMA"; // Default starting world (Whispering Rock Campground)
    std::string relay_host;           // Optional PsyNet open-source online relay hostname/IP
    std::uint16_t relay_port = 27779; // Default PsyCoopRelayServer UDP port
    std::string room_code;            // Online room code registered with/joined via PsyNet relay
    std::string server_name;          // Optional public lobby display name in Online Server Browser
    std::string lobby_password;       // Optional password (hashed via SHA-256 before UDP handshake)
    bool public_listing = true;       // Show room in PsyNet public server browser when using relay
    bool unlock_all_powers = false;   // Server-wide option: unlock all 8 PSI abilities for everyone
    bool hub_warp_portal = true;      // Spawn a direct-warp Psychic Portal in Whispering Rock Main Grounds
};

inline bool parse_bool_str(const std::string& val, bool fallback) {
    if (val == "1" || val == "true" || val == "yes" || val == "on") return true;
    if (val == "0" || val == "false" || val == "no" || val == "off") return false;
    return fallback;
}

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
            else if (key == "name" || key == "player_name") cfg.player_name = val;
            else if (key == "character") cfg.character = val;
            else if (key == "gamemode") cfg.gamemode = val;
            else if (key == "skip_intro") cfg.skip_intro = parse_bool_str(val, cfg.skip_intro);
            else if (key == "keep_cutscenes") cfg.keep_cutscenes = parse_bool_str(val, cfg.keep_cutscenes);
            else if (key == "start_level") cfg.start_level = val;
            else if (key == "relay_host") cfg.relay_host = val;
            else if (key == "relay_port") cfg.relay_port = static_cast<std::uint16_t>(std::atoi(val.c_str()));
            else if (key == "room_code") cfg.room_code = val;
            else if (key == "server_name") cfg.server_name = val;
            else if (key == "password" || key == "lobby_password") cfg.lobby_password = val;
            else if (key == "public_listing" || key == "public") cfg.public_listing = parse_bool_str(val, cfg.public_listing);
            else if (key == "unlock_all_powers" || key == "all_powers") cfg.unlock_all_powers = parse_bool_str(val, cfg.unlock_all_powers);
            else if (key == "hub_warp_portal" || key == "warp_portal") cfg.hub_warp_portal = parse_bool_str(val, cfg.hub_warp_portal);
        }
    }

    if (const char* v = std::getenv("PSYCOOP_MODE")) cfg.mode = v;
    if (const char* v = std::getenv("PSYCOOP_HOST")) cfg.host_ip = v;
    if (const char* v = std::getenv("PSYCOOP_PORT")) cfg.port = static_cast<std::uint16_t>(std::atoi(v));
    if (const char* v = std::getenv("PSYCOOP_NAME")) cfg.player_name = v;
    if (const char* v = std::getenv("PSYCOOP_CHAR")) cfg.character = v;
    if (const char* v = std::getenv("PSYCOOP_CHARACTER")) cfg.character = v;
    if (const char* v = std::getenv("PSYCOOP_GAMEMODE")) cfg.gamemode = v;
    if (const char* v = std::getenv("PSYCOOP_SKIP_INTRO")) cfg.skip_intro = parse_bool_str(v, cfg.skip_intro);
    if (const char* v = std::getenv("PSYCOOP_KEEP_CUTSCENES")) cfg.keep_cutscenes = parse_bool_str(v, cfg.keep_cutscenes);
    if (const char* v = std::getenv("PSYCOOP_START_LEVEL")) cfg.start_level = v;
    if (const char* v = std::getenv("PSYCOOP_RELAY_HOST")) cfg.relay_host = v;
    if (const char* v = std::getenv("PSYCOOP_RELAY_PORT")) cfg.relay_port = static_cast<std::uint16_t>(std::atoi(v));
    if (const char* v = std::getenv("PSYCOOP_ROOM_CODE")) cfg.room_code = v;
    if (const char* v = std::getenv("PSYCOOP_SERVER_NAME")) cfg.server_name = v;
    if (const char* v = std::getenv("PSYCOOP_PASSWORD")) cfg.lobby_password = v;
    if (const char* v = std::getenv("PSYCOOP_PUBLIC")) cfg.public_listing = parse_bool_str(v, cfg.public_listing);
    if (const char* v = std::getenv("PSYCOOP_UNLOCK_ALL_POWERS")) cfg.unlock_all_powers = parse_bool_str(v, cfg.unlock_all_powers);
    if (const char* v = std::getenv("PSYCOOP_HUB_PORTAL")) cfg.hub_warp_portal = parse_bool_str(v, cfg.hub_warp_portal);

    return cfg;
}

} // namespace psycoop
