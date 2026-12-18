#pragma once

// MIT-licensed, zero-dependency UDP matchmaking & NAT hole-punching relay server
// for online Psychonauts multiplayer without manual router port forwarding (#5).
//
// Control protocol (UTF-8 pipe-delimited):
//   Host   -> Relay: PSYRELAY1|REGISTER|<room_code>|<players>|<max>|<gamemode>|<level>|<host_name>
//   Relay  -> Host : PSYRELAY1|REGISTERED|<room_code>|<public_ip>|<public_port>
//   Host   -> Relay: PSYRELAY1|UNREGISTER|<room_code>
//   Client -> Relay: PSYRELAY1|LIST
//   Relay  -> Client: PSYRELAY1|LOBBY|<room_code>|<ip>|<port>|<players>|<max>|<gamemode>|<level>|<host_name>
//   Client -> Relay: PSYRELAY1|JOIN|<room_code>
//   Relay  -> Client: PSYRELAY1|PEER|<room_code>|<host_ip>|<host_port>
//   Relay  -> Host  : PSYRELAY1|PUNCH|<room_code>|<client_ip>|<client_port>
//
// Symmetric-NAT fallback forwarding:
//   Peer -> Relay: 'P','S','Y','R' | u8 code_len | code | <raw game packet>

#include "net/udp_transport.h"

#include <chrono>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace psycoop {

struct RelayRoom {
    std::string room_code;
    Endpoint host_endpoint{};
    std::uint8_t player_count = 1;
    std::uint8_t max_players = 16;
    std::string gamemode = "coop";
    std::string host_level = "CAMA";
    std::string host_name = "Host";
    std::vector<Endpoint> clients;
    std::chrono::steady_clock::time_point last_heartbeat{};
};

class PsyCoopRelayServer {
public:
    static constexpr std::uint16_t kDefaultPort = 27779;

    bool start(std::uint16_t port = kDefaultPort) {
        return transport_.bind(port);
    }

    void stop() {
        transport_.close();
        rooms_.clear();
    }

    std::uint16_t local_port() const { return transport_.local_port(); }
    std::size_t active_room_count() const { return rooms_.size(); }

    void set_room_ttl_seconds(float ttl_sec) { room_ttl_sec_ = ttl_sec; }

    // Processes all queued UDP datagrams and evicts expired rooms.
    std::size_t poll_once() {
        std::size_t processed = 0;
        ReceivedDatagram dgram;
        while (transport_.poll_receive(dgram)) {
            ++processed;
            handle_datagram(dgram);
        }
        evict_stale_rooms();
        return processed;
    }

private:
    static void send_text(UdpTransport& tx, const Endpoint& to, const std::string& text) {
        std::vector<std::uint8_t> bytes(text.begin(), text.end());
        tx.send_to(to, bytes);
    }

    static std::vector<std::string> split_fields(const std::string& line) {
        std::vector<std::string> out;
        std::size_t start = 0;
        while (start <= line.size()) {
            const std::size_t bar = line.find('|', start);
            if (bar == std::string::npos) {
                out.push_back(line.substr(start));
                break;
            }
            out.push_back(line.substr(start, bar - start));
            start = bar + 1;
        }
        return out;
    }

    void handle_datagram(const ReceivedDatagram& dgram) {
        // Check UTF-8 control messages ("PSYRELAY1|...") BEFORE binary 'P','S','Y','R' packets
        // so "PSYRELAY1|" never collides with the 4-byte 'P','S','Y','R' binary prefix.
        const bool is_control =
            dgram.payload.size() >= 10 &&
            std::memcmp(dgram.payload.data(), "PSYRELAY1|", 10) == 0;

        // Binary symmetric-NAT fallback packet: 'P','S','Y','R' | u8 code_len (<=64) | code | payload
        if (!is_control && dgram.payload.size() >= 6 &&
            dgram.payload[0] == 'P' && dgram.payload[1] == 'S' &&
            dgram.payload[2] == 'Y' && dgram.payload[3] == 'R') {
            const std::size_t code_len = dgram.payload[4];
            if (code_len == 0 || code_len > 64 || dgram.payload.size() < 5 + code_len) return;
            const std::string code(reinterpret_cast<const char*>(dgram.payload.data() + 5), code_len);
            auto it = rooms_.find(code);
            if (it == rooms_.end()) return;
            auto& room = it->second;
            if (dgram.from == room.host_endpoint) {
                for (const auto& client : room.clients) {
                    transport_.send_to(client, dgram.payload);
                }
            } else {
                add_client_unique(room, dgram.from);
                transport_.send_to(room.host_endpoint, dgram.payload);
            }
            return;
        }

        if (!is_control) {
            return;
        }

        const std::string text(reinterpret_cast<const char*>(dgram.payload.data()), dgram.payload.size());
        const auto parts = split_fields(text);
        if (parts.size() < 2 || parts[0] != "PSYRELAY1") {
            return;
        }

        const std::string& cmd = parts[1];
        if (cmd == "REGISTER" && parts.size() >= 8) {
            const std::string& code = parts[2];
            if (code.empty() || code.size() > 64) return;
            RelayRoom& room = rooms_[code];
            room.room_code = code;
            room.host_endpoint = dgram.from;
            room.player_count = static_cast<std::uint8_t>(std::atoi(parts[3].c_str()));
            room.max_players = static_cast<std::uint8_t>(std::atoi(parts[4].c_str()));
            room.gamemode = parts[5];
            room.host_level = parts[6];
            room.host_name = parts[7];
            room.last_heartbeat = std::chrono::steady_clock::now();

            send_text(transport_, dgram.from,
                      "PSYRELAY1|REGISTERED|" + code + "|" + dgram.from.ip + "|" + std::to_string(dgram.from.port));
            return;
        }

        if (cmd == "UNREGISTER" && parts.size() >= 3) {
            auto it = rooms_.find(parts[2]);
            if (it != rooms_.end() && it->second.host_endpoint == dgram.from) {
                rooms_.erase(it);
            }
            return;
        }

        if (cmd == "LIST") {
            for (const auto& [_, room] : rooms_) {
                std::ostringstream oss;
                oss << "PSYRELAY1|LOBBY|" << room.room_code << "|"
                    << room.host_endpoint.ip << "|" << room.host_endpoint.port << "|"
                    << static_cast<unsigned>(room.player_count) << "|"
                    << static_cast<unsigned>(room.max_players) << "|"
                    << room.gamemode << "|" << room.host_level << "|" << room.host_name;
                send_text(transport_, dgram.from, oss.str());
            }
            return;
        }

        if (cmd == "JOIN" && parts.size() >= 3) {
            auto it = rooms_.find(parts[2]);
            if (it == rooms_.end()) {
                send_text(transport_, dgram.from, "PSYRELAY1|NOTFOUND|" + parts[2]);
                return;
            }
            auto& room = it->second;
            add_client_unique(room, dgram.from);
            // Coordinate simultaneous NAT hole-punching between Client and Host
            send_text(transport_, dgram.from,
                      "PSYRELAY1|PEER|" + room.room_code + "|" +
                      room.host_endpoint.ip + "|" + std::to_string(room.host_endpoint.port));
            send_text(transport_, room.host_endpoint,
                      "PSYRELAY1|PUNCH|" + room.room_code + "|" +
                      dgram.from.ip + "|" + std::to_string(dgram.from.port));
        }
    }

    static void add_client_unique(RelayRoom& room, const Endpoint& ep) {
        for (const auto& existing : room.clients) {
            if (existing == ep) return;
        }
        if (room.clients.size() < 32) {
            room.clients.push_back(ep);
        }
    }

    void evict_stale_rooms() {
        const auto now = std::chrono::steady_clock::now();
        for (auto it = rooms_.begin(); it != rooms_.end();) {
            const float age = std::chrono::duration<float>(now - it->second.last_heartbeat).count();
            if (age > room_ttl_sec_) {
                it = rooms_.erase(it);
            } else {
                ++it;
            }
        }
    }

    UdpTransport transport_;
    std::unordered_map<std::string, RelayRoom> rooms_;
    float room_ttl_sec_ = 30.0f;
};

} // namespace psycoop
