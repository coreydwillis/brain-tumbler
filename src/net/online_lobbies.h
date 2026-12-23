#pragma once

#include "net/packet.h"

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
    unsigned version = 0; // the room's protocol version
    std::string mode;  // the host's game mode name, such as "coop". Empty when the room didn't send a usable one.
    std::string level; // the level the host is in, such as "CAMA"
    std::string host;  // the host player's name
    unsigned ping_ms = 0; // from this player to the PsyNet server and on to the host. 0 when it isn't known.
    bool compatible() const { return version == kProtocolVersion; }
};

struct OnlineLobbyList {
    bool reachable = false;
    unsigned ping_ms = 0; // how long the server took to answer. 0 when it didn't.
    std::vector<OnlineLobby> rooms;
};

// Resolves the directory and reads its public Psychonauts rooms. Call off the game thread.
OnlineLobbyList query_online_lobbies(const std::string& host, std::uint16_t port);

} // namespace psycoop
