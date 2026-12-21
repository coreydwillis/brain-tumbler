#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace psycoop {

struct OnlineLobby {
    std::string room_code;
    std::string name;
    unsigned players = 0;
    unsigned capacity = 0;
    bool has_password = false;
    bool compatible = false;
    std::string mode;  // the host's game mode name, such as "coop". Empty when the room didn't send a usable one.
    std::string level; // the level the host is in, such as "CAMA"
    std::string host;  // the host player's name
};

struct OnlineLobbyList {
    bool reachable = false;
    std::vector<OnlineLobby> rooms;
};

// Resolves the directory and reads its public Psychonauts rooms. Call off the game thread.
OnlineLobbyList query_online_lobbies(const std::string& host, std::uint16_t port);

} // namespace psycoop
