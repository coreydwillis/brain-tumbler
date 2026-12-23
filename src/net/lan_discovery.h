#pragma once

#include "net/packet.h"

#include <cstdint>
#include <string>
#include <vector>

namespace psycoop {

constexpr std::uint16_t kDefaultDiscoveryPort = 27778;

struct DiscoveredLobby {
    std::string host_ip;
    std::uint16_t game_port = 27777;
    std::string host_name;
    std::string gamemode;
    std::string host_level;
    std::uint8_t player_count = 1;
    std::uint8_t max_players = 16;
    bool has_password = false;
    std::string server_name;
    std::uint16_t version = kProtocolVersion;
};

// Lightweight UDP LAN lobby beacon (mirrors Minecraft LAN / sm64coopdx local discovery).
// Uses a human-readable line protocol so both C++ clients and the Python GTK4 launcher
// can discover active lobbies without extra dependencies.
class LanDiscovery {
public:
    LanDiscovery();
    ~LanDiscovery();

    LanDiscovery(const LanDiscovery&) = delete;
    LanDiscovery& operator=(const LanDiscovery&) = delete;

    // Host side: open broadcast-enabled UDP socket
    bool open_broadcaster();
    bool broadcast_lobby(const DiscoveredLobby& info,
                         std::uint16_t discovery_port = kDefaultDiscoveryPort,
                         const std::string& target_ip = "");

    // Returns directed IPv4 broadcast addresses for all active non-loopback interfaces
    static std::vector<std::string> get_interface_broadcast_addresses();

    // Client / Launcher side: bind to discovery_port to listen for host beacons
    bool open_listener(std::uint16_t discovery_port = kDefaultDiscoveryPort);
    bool poll_lobby(DiscoveredLobby& out);

    void close();
    std::uint16_t bound_port() const { return bound_port_; }

    static std::string serialize_beacon(const DiscoveredLobby& info);
    static bool parse_beacon(const std::string& payload, const std::string& sender_ip, DiscoveredLobby& out);

private:
    std::intptr_t sock_ = -1;
    std::uint16_t bound_port_ = 0;
};

} // namespace psycoop
