#pragma once

// MIT-licensed, zero-dependency UDP matchmaking & NAT hole-punching relay server
// for online Psychonauts multiplayer without manual router port forwarding (#5).
//
// PsyNet 2 registers with REGISTER2 and lists with LIST2. It uses PSY2
// unicast routes and never publishes host addresses in the browser.
// Legacy control protocol (UTF-8 pipe-delimited):
//   Host   -> Relay: PSYRELAY1|REGISTER|<room_code>|<players>|<max>|<gamemode>|<level>|<host_name>
//   Relay  -> Host : PSYRELAY1|REGISTERED|<room_code>|<public_ip>|<public_port>
//   Host   -> Relay: PSYRELAY1|UNREGISTER|<room_code>
//   Client -> Relay: PSYRELAY1|PING
//   Relay  -> Client: PSYRELAY1|PONG|<public_rooms>|<total_rooms>|<server_label>
//   Client -> Relay: PSYRELAY1|LIST
//   Relay  -> Client: PSYRELAY1|LOBBY|<room_code>|<ip>|<port>|<players>|<max>|<gamemode>|<level>|<host_name>|<has_pw>|<server_name>
//   Relay  -> Client: PSYRELAY1|LIST_END|<sent_count>
//   Client -> Relay: PSYRELAY1|JOIN|<room_code>
//   Relay  -> Client: PSYRELAY1|PEER|<room_code>|<host_ip>|<host_port>
//   Relay  -> Host  : PSYRELAY1|PUNCH|<room_code>|<client_ip>|<client_port>
//
// Symmetric-NAT fallback forwarding:
//   Peer -> Relay: 'P','S','Y','R' | u8 code_len | code | <raw game packet>

#include "net/content_filter.h"
#include "net/udp_transport.h"

#include <algorithm>
#include <chrono>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <random>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace psycoop {

struct RelayClientEntry {
    Endpoint endpoint{};
    std::chrono::steady_clock::time_point last_seen{};
};

struct RelayRoom {
    std::string room_code;
    Endpoint host_endpoint{};
    std::uint8_t player_count = 1;
    std::uint8_t max_players = 16;
    std::string gamemode = "coop";
    std::string host_level = "CAMA";
    std::string host_name = "Host";
    std::string server_name;
    bool is_public = true;
    bool has_password = false;
    std::vector<RelayClientEntry> clients;
    bool psynet2 = false;
    std::unordered_map<std::string, RelayClientEntry> routes;
    std::chrono::steady_clock::time_point last_heartbeat{};
};

class PsyCoopRelayServer {
public:
    static constexpr std::uint16_t kDefaultPort = 27779;
    static constexpr std::size_t kMaxRooms = 256;
    static constexpr std::size_t kMaxRoomsPerIp = 8;
    static constexpr std::size_t kMaxListResults = 32;
    static constexpr std::size_t kDefaultControlRatePerSec = 40;
    static constexpr std::size_t kDefaultRelayRatePerSec = 400;
    static constexpr std::size_t kMaxControlPacketBytes = 512;
    static constexpr std::size_t kMaxRelayPacketBytes = 2048;

    bool start(std::uint16_t port = kDefaultPort) {
        started_at_ = std::chrono::steady_clock::now();
        relayed_packets_ = 0;
        rate_limited_drops_ = 0;
        relay_rate_limited_drops_ = 0;
        oversized_drops_ = 0;
        ip_rate_windows_.clear();
        relay_rate_windows_.clear();
        list_proofs_.clear();
        return transport_.bind(port);
    }

    void stop() {
        transport_.close();
        rooms_.clear();
        ip_rate_windows_.clear();
        relay_rate_windows_.clear();
        list_proofs_.clear();
    }

    std::uint16_t local_port() const { return transport_.local_port(); }
    std::size_t active_room_count() const { return rooms_.size(); }
    std::uint64_t relayed_packet_count() const { return relayed_packets_; }
    std::uint64_t rate_limited_drop_count() const { return rate_limited_drops_; }
    std::uint64_t relay_rate_limited_drop_count() const { return relay_rate_limited_drops_; }
    std::uint64_t oversized_drop_count() const { return oversized_drops_; }

    void set_room_ttl_seconds(float ttl_sec) { room_ttl_sec_ = ttl_sec; }
    void set_control_rate_limit(std::size_t max_per_sec) {
        max_control_per_sec_ = std::max<std::size_t>(1, max_per_sec);
    }
    void set_relay_rate_limit(std::size_t max_per_sec) {
        max_relay_per_sec_ = std::max<std::size_t>(1, max_per_sec);
    }
    void set_server_label(const std::string& label) {
        server_label_ = sanitize_field(label, 48);
    }
    const std::string& server_label() const { return server_label_; }
    void set_motd(const std::string& motd) {
        motd_ = sanitize_field(motd, 120);
    }
    const std::string& motd() const { return motd_; }
    void set_max_rooms(std::size_t max_rooms) {
        max_rooms_ = std::max<std::size_t>(1, std::min<std::size_t>(1024, max_rooms));
    }
    bool load_blocklist_file(const std::string& path) {
        blocklist_path_ = path;
        std::error_code ec;
        const auto mtime = std::filesystem::last_write_time(path, ec);
        if (!ec) {
            blocklist_mtime_ = mtime;
            blocklist_has_mtime_ = true;
        } else {
            blocklist_has_mtime_ = false;
        }
        return content_filter_.load_from_file(path);
    }
    void set_require_list_proof(bool value) { require_list_proof_ = value; }
    void set_allow_legacy(bool value) { allow_legacy_ = value; }
    void set_private_only(bool value) { private_only_ = value; }
    void load_blocklist_text(const std::string& text) { content_filter_.load_from_text(text); }
    std::size_t blocklist_size() const { return content_filter_.size(); }

    bool load_ip_banlist_file(const std::string& path) {
        banlist_path_ = path;
        std::error_code ec;
        const auto mtime = std::filesystem::last_write_time(path, ec);
        if (!ec) {
            banlist_mtime_ = mtime;
            banlist_has_mtime_ = true;
        } else {
            banlist_has_mtime_ = false;
        }
        std::ifstream in(path);
        if (!in.is_open()) return false;
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        load_ip_banlist_text(text);
        return true;
    }

    void load_ip_banlist_text(const std::string& text) {
        banned_ips_.clear();
        std::size_t pos = 0;
        while (pos < text.size()) {
            const std::size_t nl = text.find('\n', pos);
            std::string line = (nl == std::string::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
            const std::size_t hash = line.find('#');
            if (hash != std::string::npos) line = line.substr(0, hash);
            const std::size_t first = line.find_first_not_of(" \t\r\n");
            if (first != std::string::npos) {
                const std::size_t last = line.find_last_not_of(" \t\r\n");
                std::string entry = line.substr(first, last - first + 1);
                const std::size_t sp = entry.find_first_of(" \t");
                if (sp != std::string::npos) entry = entry.substr(0, sp);
                if (!entry.empty()) {
                    banned_ips_.insert(entry);
                }
            }
            if (nl == std::string::npos) break;
            pos = nl + 1;
        }
    }

    void ban_ip(const std::string& ip) {
        const std::size_t first = ip.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return;
        const std::size_t last = ip.find_last_not_of(" \t\r\n");
        banned_ips_.insert(ip.substr(first, last - first + 1));
    }

    void unban_ip(const std::string& ip) {
        banned_ips_.erase(ip);
    }

    std::size_t banned_ip_count() const { return banned_ips_.size(); }

    // Builds an RFC 8259 JSON status snapshot for web dashboards & Discord bots (#68).
    std::string build_status_json() const {
        std::size_t public_count = 0;
        std::size_t total_players = 0;
        for (const auto& [_, room] : rooms_) {
            if (room.is_public) ++public_count;
            total_players += room.player_count;
        }
        const auto uptime = std::max<long long>(
            0,
            static_cast<long long>(std::chrono::duration_cast<std::chrono::seconds>(
                                       std::chrono::steady_clock::now() - started_at_)
                                       .count()));
        std::ostringstream oss;
        oss << "{\n"
            << "  \"server_name\": \"" << escape_json(server_label_) << "\",\n"
            << "  \"motd\": \"" << escape_json(motd_) << "\",\n"
            << "  \"port\": " << transport_.local_port() << ",\n"
            << "  \"uptime_sec\": " << uptime << ",\n"
            << "  \"public_rooms\": " << public_count << ",\n"
            << "  \"total_rooms\": " << rooms_.size() << ",\n"
            << "  \"max_rooms\": " << max_rooms_ << ",\n"
            << "  \"total_players\": " << total_players << ",\n"
            << "  \"relayed_packets\": " << relayed_packets_ << ",\n"
            << "  \"rate_limited_drops\": " << (rate_limited_drops_ + relay_rate_limited_drops_) << ",\n"
            << "  \"banned_ips\": " << banned_ips_.size() << ",\n"
            << "  \"rooms\": [";
        bool first = true;
        for (const auto& [_, room] : rooms_) {
            if (!room.is_public) continue;
            if (!first) oss << ",";
            first = false;
            oss << "\n    {"
                << "\"code\": \"" << escape_json(room.room_code) << "\", "
                << "\"name\": \"" << escape_json(room.server_name) << "\", "
                << "\"host\": \"" << escape_json(room.host_name) << "\", "
                << "\"gamemode\": \"" << escape_json(room.gamemode) << "\", "
                << "\"level\": \"" << escape_json(room.host_level) << "\", "
                << "\"players\": " << static_cast<unsigned>(room.player_count) << ", "
                << "\"max_players\": " << static_cast<unsigned>(room.max_players) << ", "
                << "\"has_password\": " << (room.has_password ? "true" : "false")
                << "}";
        }
        if (!first) oss << "\n  ";
        oss << "]\n}\n";
        return oss.str();
    }

    bool write_status_json_file(const std::string& path) const {
        if (path.empty()) return false;
        const std::filesystem::path dst(path);
        const std::filesystem::path tmp(path + ".tmp");
        std::error_code ec;
        if (dst.has_parent_path()) {
            std::filesystem::create_directories(dst.parent_path(), ec);
        }
        {
            std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
            if (!ofs.is_open()) return false;
            const std::string body = build_status_json();
            ofs.write(body.data(), static_cast<std::streamsize>(body.size()));
            if (!ofs.good()) return false;
        }
        std::filesystem::rename(tmp, dst, ec);
        if (ec) {
            std::error_code ec2;
            std::filesystem::remove(dst, ec2);
            ec.clear();
            std::filesystem::rename(tmp, dst, ec);
        }
        if (ec) {
            std::error_code ec3;
            std::filesystem::remove(tmp, ec3);
            return false;
        }
        return true;
    }

    // Processes all queued UDP datagrams and evicts expired rooms.
    std::size_t poll_once() {
        check_hot_reload();
        std::size_t processed = 0;
        ReceivedDatagram dgram;
        while (processed < 256 && transport_.poll_receive(dgram)) {
            ++processed;
            handle_datagram(dgram);
        }
        evict_stale_rooms();
        return processed;
    }

private:
    void send_text(UdpTransport& tx, const Endpoint& to, const std::string& text) {
        const auto now = std::chrono::steady_clock::now();
        if (now - control_send_window_ >= std::chrono::seconds(1)) {
            control_send_window_ = now;
            control_send_bytes_ = 0;
        }
        // Include IPv4 and UDP headers in the directory-wide response budget.
        constexpr std::size_t max_bytes = 128 * 1024;
        constexpr std::size_t packet_overhead = 28;
        if (text.size() + packet_overhead > max_bytes - control_send_bytes_) return;
        control_send_bytes_ += text.size() + packet_overhead;
        tx.send_to(to, {text.begin(), text.end()});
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

    static bool read_player_count(std::string_view input, unsigned& value) {
        const auto result = std::from_chars(input.data(), input.data() + input.size(), value);
        return result.ec == std::errc{} && result.ptr == input.data() + input.size() && value <= 16;
    }

    static bool is_valid_room_code(const std::string& code) {
        if (code.empty() || code.size() > 32) return false;
        for (unsigned char c : code) {
            const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                            (c >= '0' && c <= '9') || c == '-' || c == '_';
            if (!ok) return false;
        }
        return true;
    }

    static std::string sanitize_field(const std::string& in, std::size_t max_len) {
        std::string out;
        out.reserve(std::min(in.size(), max_len));
        for (unsigned char c : in) {
            if (out.size() >= max_len) break;
            if (c < 0x20 || c == 0x7F || c == '|') continue;
            out.push_back(static_cast<char>(c));
        }
        return out;
    }

    static std::string escape_json(const std::string& in) {
        std::string out;
        out.reserve(in.size() + 8);
        for (unsigned char c : in) {
            if (c == '"') out += "\\\"";
            else if (c == '\\') out += "\\\\";
            else if (c == '\b') out += "\\b";
            else if (c == '\f') out += "\\f";
            else if (c == '\n') out += "\\n";
            else if (c == '\r') out += "\\r";
            else if (c == '\t') out += "\\t";
            else if (c < 0x20 || c == 0x7F) continue;
            else out.push_back(static_cast<char>(c));
        }
        return out;
    }

    // PSY2 | type | code length | code | opaque 16-byte connection id | payload.
    // Every connection gets its own route. Never broadcast encrypted frames.
    void route_v2(const ReceivedDatagram& d) {
        const auto& p = d.payload;
        if (p.size() < 23 || p.size() > kMaxRelayPacketBytes + 128 ||
            p[5] > 32 || p.size() < 22u + p[5]) return;
        const bool request = p[4] == 'Q';
        if (request && p.size() != 22u + p[5]) return;
        if (request ? !check_control_rate_limit(d.from) : !check_relay_rate_limit(d.from)) return;
        std::string code(p.begin()+6, p.begin()+6+p[5]);
        if (!is_valid_room_code(code)) return;
        auto it = rooms_.find(code);
        if (it == rooms_.end() || !it->second.psynet2) {
            if (request) send_text(transport_, d.from, "PSYRELAY1|NOTFOUND|" + code);
            return;
        }
        auto& room = it->second;
        std::string id(p.begin()+6+p[5], p.begin()+22+p[5]);
        auto& routes = room.routes;
        auto now = std::chrono::steady_clock::now();
        if (d.from == room.host_endpoint) {
            if (p[4] != 'K' && p[4] != 'D') return;
            auto route = routes.find(id);
            if (route == routes.end()) return;
            transport_.send_to(route->second.endpoint, p);
        } else {
            if (request && !routes.count(id) && routes.size() < 32)
                routes.emplace(id, RelayClientEntry{d.from, now});
            auto route = routes.find(id);
            if (route == routes.end() || !(route->second.endpoint == d.from)) return;
            if (!request && p[4] != 'R' && p[4] != 'D') return;
            route->second.last_seen = now;
            transport_.send_to(room.host_endpoint, p);
        }
        ++relayed_packets_;
    }

    struct ListProof {
        std::string token;
        std::chrono::steady_clock::time_point expires;
    };

    bool allow_listing(const Endpoint& from, const std::vector<std::string>& parts) {
        if (!require_list_proof_) return parts.size() == 2;
        const std::string key = from.ip + ":" + std::to_string(from.port);
        const auto now = std::chrono::steady_clock::now();
        auto existing = list_proofs_.find(key);
        if (parts.size() == 3) {
            if (existing == list_proofs_.end() || existing->second.expires <= now ||
                existing->second.token != parts[2]) return false;
            list_proofs_.erase(existing);
            return true;
        }
        if (parts.size() != 2) return false;
        if (existing == list_proofs_.end() || existing->second.expires <= now) {
            if (list_proofs_.size() >= 512) {
                std::erase_if(list_proofs_, [now](const auto& entry) {
                    return entry.second.expires <= now;
                });
                if (list_proofs_.size() >= 512) return false;
            }
            try {
                std::ostringstream token;
                token << random_() << "-" << random_();
                existing = list_proofs_.insert_or_assign(key, ListProof{
                    token.str(), now + std::chrono::seconds(3)
                }).first;
            } catch (const std::exception&) {
                return false;
            }
        }
        send_text(transport_, from, "PSYRELAY1|LIST_CHALLENGE|" + existing->second.token);
        return false;
    }

    void handle_datagram(const ReceivedDatagram& dgram) {
        if (banned_ips_.count(dgram.from.ip) > 0) {
            return;
        }
        if (dgram.payload.size() >= 4 && std::memcmp(dgram.payload.data(), "PSY2", 4) == 0) {
            route_v2(dgram);
            return;
        }
        // Check UTF-8 control messages ("PSYRELAY1|...") BEFORE binary 'P','S','Y','R' packets
        // so "PSYRELAY1|" never collides with the 4-byte 'P','S','Y','R' binary prefix.
        const bool is_control =
            dgram.payload.size() >= 10 &&
            std::memcmp(dgram.payload.data(), "PSYRELAY1|", 10) == 0;

        // Binary symmetric-NAT fallback packet: 'P','S','Y','R' | u8 code_len (<=32) | code | payload
        if (!is_control && dgram.payload.size() >= 6 &&
            dgram.payload[0] == 'P' && dgram.payload[1] == 'S' &&
            dgram.payload[2] == 'Y' && dgram.payload[3] == 'R') {
            if (!allow_legacy_) return;
            if (dgram.payload.size() > kMaxRelayPacketBytes) {
                ++oversized_drops_;
                return;
            }
            if (!check_relay_rate_limit(dgram.from)) {
                return;
            }
            const std::size_t code_len = dgram.payload[4];
            if (code_len == 0 || code_len > 32 || dgram.payload.size() < 5 + code_len) return;
            const std::string code(reinterpret_cast<const char*>(dgram.payload.data() + 5), code_len);
            if (!is_valid_room_code(code)) return;
            auto it = rooms_.find(code);
            if (it == rooms_.end()) return;
            auto& room = it->second;
            if (room.psynet2) return;
            if (dgram.from == room.host_endpoint) {
                for (const auto& client : room.clients) {
                    transport_.send_to(client.endpoint, dgram.payload);
                    ++relayed_packets_;
                }
            } else {
                add_client_unique(room, dgram.from);
                transport_.send_to(room.host_endpoint, dgram.payload);
                ++relayed_packets_;
            }
            return;
        }

        if (!is_control) {
            return;
        }

        if (dgram.payload.size() > kMaxControlPacketBytes) {
            ++oversized_drops_;
            return;
        }

        if (!check_control_rate_limit(dgram.from)) {
            return;
        }

        const std::string text(reinterpret_cast<const char*>(dgram.payload.data()), dgram.payload.size());
        const auto parts = split_fields(text);
        if (parts.size() < 2 || parts[0] != "PSYRELAY1") {
            return;
        }

        const std::string& cmd = parts[1];
        if (!allow_legacy_ && (cmd == "REGISTER" || cmd == "JOIN" || cmd == "LIST")) return;
        if ((cmd == "REGISTER" || cmd == "REGISTER2") && parts.size() >= 8) {
            const std::string& code = parts[2];
            if (!is_valid_room_code(code)) return;

            if (cmd == "REGISTER2" &&
                (parts.size() != 11 || !valid_public_name(parts[7], 32) || !valid_public_name(parts[10], 48) ||
                 (parts[8] != "0" && parts[8] != "1") || (parts[9] != "0" && parts[9] != "1"))) {
                send_text(transport_, dgram.from, "PSYRELAY1|INVALID_NAME|" + code);
                return;
            }
            unsigned players = 0;
            unsigned max_players = 0;
            if (cmd == "REGISTER2" &&
                (!read_player_count(parts[3], players) || !read_player_count(parts[4], max_players) ||
                 max_players == 0 || players > max_players || !is_valid_room_code(parts[5]) ||
                 parts[5].size() > 24 || !is_valid_room_code(parts[6]) || parts[6].size() > 16)) {
                send_text(transport_, dgram.from, "PSYRELAY1|INVALID_ROOM|" + code);
                return;
            }
            const std::string host_name = sanitize_field(parts[7], 32);
            const bool is_public = (parts.size() >= 9) ? (parts[8] != "0") : true;
            const bool has_password = (parts.size() >= 10) ? (parts[9] == "1") : false;
            const std::string server_name = (parts.size() >= 11) ? sanitize_field(parts[10], 48) : std::string{};

            if (content_filter_.contains_blocked(code) ||
                content_filter_.contains_blocked(host_name) ||
                content_filter_.contains_blocked(server_name)) {
                send_text(transport_, dgram.from, "PSYRELAY1|BLOCKED_NAME|" + code);
                return;
            }

            auto existing = rooms_.find(code);
            if (existing != rooms_.end()) {
                // Prevent room hijacking: only the active room owner can refresh this room code
                if (!(existing->second.host_endpoint == dgram.from)) {
                    send_text(transport_, dgram.from, "PSYRELAY1|TAKEN|" + code);
                    return;
                }
            } else {
                if (rooms_.size() >= max_rooms_) {
                    send_text(transport_, dgram.from, "PSYRELAY1|FULL");
                    return;
                }
                std::size_t ip_rooms = 0;
                for (const auto& [_, r] : rooms_) {
                    if (r.host_endpoint.ip == dgram.from.ip) ++ip_rooms;
                }
                if (ip_rooms >= kMaxRoomsPerIp) {
                    send_text(transport_, dgram.from, "PSYRELAY1|RATE_LIMIT");
                    return;
                }
            }

            RelayRoom& room = rooms_[code];
            room.psynet2 = cmd == "REGISTER2";
            room.room_code = code;
            room.host_endpoint = dgram.from;
            const int pcount = cmd == "REGISTER2" ? static_cast<int>(players) : std::atoi(parts[3].c_str());
            const int maxp = cmd == "REGISTER2" ? static_cast<int>(max_players) : std::atoi(parts[4].c_str());
            room.player_count = static_cast<std::uint8_t>(std::max(0, std::min(16, pcount)));
            room.max_players = static_cast<std::uint8_t>(std::max(1, std::min(16, maxp)));
            room.gamemode = sanitize_field(parts[5], 24);
            room.host_level = sanitize_field(parts[6], 16);
            room.host_name = host_name.empty() ? "Host" : host_name;
            room.is_public = is_public && !private_only_;
            room.has_password = has_password;
            room.server_name = server_name.empty() ? (room.host_name + "'s Lobby") : server_name;
            room.last_heartbeat = std::chrono::steady_clock::now();

            send_text(transport_, dgram.from,
                      "PSYRELAY1|REGISTERED|" + code + "|" + dgram.from.ip + "|" + std::to_string(dgram.from.port));
            return;
        }

        if (cmd == "UNREGISTER" && parts.size() >= 3) {
            if (!is_valid_room_code(parts[2])) return;
            auto it = rooms_.find(parts[2]);
            if (it != rooms_.end() && it->second.host_endpoint == dgram.from) {
                rooms_.erase(it);
            }
            return;
        }

        if (cmd == "PING") {
            std::size_t public_count = 0;
            for (const auto& [_, room] : rooms_) {
                if (room.is_public) ++public_count;
            }
            std::string pong = "PSYRELAY1|PONG|" + std::to_string(public_count) + "|" + std::to_string(rooms_.size());
            if (!server_label_.empty() || !motd_.empty()) {
                pong += "|" + server_label_;
            }
            if (!motd_.empty()) {
                pong += "|" + motd_;
            }
            send_text(transport_, dgram.from, pong);
            return;
        }

        if (cmd == "STATS") {
            std::size_t public_count = 0;
            std::size_t client_count = 0;
            for (const auto& [_, room] : rooms_) {
                if (room.is_public) ++public_count;
                client_count += room.clients.size() + room.routes.size();
            }
            const auto uptime = std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::steady_clock::now() - started_at_).count();
            std::ostringstream oss;
            oss << "PSYRELAY1|STATS|" << std::max<long long>(0, static_cast<long long>(uptime))
                << "|" << public_count
                << "|" << rooms_.size()
                << "|" << client_count
                << "|" << relayed_packets_
                << "|" << max_rooms_
                << "|" << server_label_;
            if (!motd_.empty()) {
                oss << "|" << motd_;
            }
            send_text(transport_, dgram.from, oss.str());
            return;
        }

        if (cmd == "LIST" || cmd == "LIST2") {
            if (!allow_listing(dgram.from, parts)) return;
            std::size_t sent = 0;
            for (const auto& [_, room] : rooms_) {
                if (!room.is_public || room.psynet2 != (cmd == "LIST2")) continue;
                if (sent >= kMaxListResults) break;
                std::ostringstream oss;
                oss << "PSYRELAY1|LOBBY|" << room.room_code << "|"
                    << (room.psynet2 ? "0.0.0.0" : room.host_endpoint.ip) << "|" << (room.psynet2 ? 27777 : room.host_endpoint.port) << "|"
                    << static_cast<unsigned>(room.player_count) << "|"
                    << static_cast<unsigned>(room.max_players) << "|"
                    << room.gamemode << "|" << room.host_level << "|" << room.host_name << "|"
                    << (room.has_password ? "1" : "0") << "|" << room.server_name;
                send_text(transport_, dgram.from, oss.str());
                ++sent;
            }
            send_text(transport_, dgram.from, "PSYRELAY1|LIST_END|" + std::to_string(sent));
            return;
        }

        if (cmd == "JOIN" && parts.size() >= 3) {
            if (!is_valid_room_code(parts[2])) return;
            auto it = rooms_.find(parts[2]);
            if (it == rooms_.end()) {
                send_text(transport_, dgram.from, "PSYRELAY1|NOTFOUND|" + parts[2]);
                return;
            }
            auto& room = it->second;
            if (room.psynet2) {
                send_text(transport_, dgram.from, "PSYRELAY1|ERROR|" + room.room_code + "|PSYNET2_REQUIRED");
                return;
            }
            // Coordinate simultaneous NAT hole-punching between Client and Host.
            // Clients are added to room.clients only if/when they actually send PSYR relay packets,
            // so direct-P2P clients never receive unwanted relayed traffic from other peers.
            send_text(transport_, dgram.from,
                      "PSYRELAY1|PEER|" + room.room_code + "|" +
                      room.host_endpoint.ip + "|" + std::to_string(room.host_endpoint.port));
            send_text(transport_, room.host_endpoint,
                      "PSYRELAY1|PUNCH|" + room.room_code + "|" +
                      dgram.from.ip + "|" + std::to_string(dgram.from.port));
        }
    }

    static void add_client_unique(RelayRoom& room, const Endpoint& ep) {
        const auto now = std::chrono::steady_clock::now();
        for (auto& existing : room.clients) {
            if (existing.endpoint == ep) {
                existing.last_seen = now;
                return;
            }
        }
        // Evict stale clients (>30s inactive) before enforcing the 32-client cap
        room.clients.erase(
            std::remove_if(room.clients.begin(), room.clients.end(),
                           [now](const RelayClientEntry& c) {
                               return std::chrono::duration<float>(now - c.last_seen).count() > 30.0f;
                           }),
            room.clients.end());
        if (room.clients.size() < 32) {
            room.clients.push_back(RelayClientEntry{ep, now});
        }
    }

    void evict_stale_rooms() {
        const auto now = std::chrono::steady_clock::now();
        for (auto it = rooms_.begin(); it != rooms_.end();) {
            const float age = std::chrono::duration<float>(now - it->second.last_heartbeat).count();
            if (age > room_ttl_sec_) {
                it = rooms_.erase(it);
            } else {
                std::erase_if(it->second.routes, [now](const auto& entry) {
                    return now - entry.second.last_seen > std::chrono::seconds(30);
                });
                auto& clients = it->second.clients;
                clients.erase(
                    std::remove_if(clients.begin(), clients.end(),
                                   [now](const RelayClientEntry& c) {
                                       return std::chrono::duration<float>(now - c.last_seen).count() > 30.0f;
                                   }),
                    clients.end());
                ++it;
            }
        }
    }

    struct IpRateWindow {
        std::chrono::steady_clock::time_point window_start;
        std::size_t count = 0;
        bool warned = false;
    };

    bool check_control_rate_limit(const Endpoint& from) {
        const auto now = std::chrono::steady_clock::now();
        if (ip_rate_windows_.size() > 2048 && ip_rate_windows_.find(from.ip) == ip_rate_windows_.end()) {
            ip_rate_windows_.clear();
        }
        auto it = ip_rate_windows_.find(from.ip);
        if (it == ip_rate_windows_.end()) {
            ip_rate_windows_[from.ip] = IpRateWindow{now, 1, false};
            return true;
        }
        const float elapsed = std::chrono::duration<float>(now - it->second.window_start).count();
        if (elapsed >= 1.0f) {
            it->second.window_start = now;
            it->second.count = 1;
            it->second.warned = false;
            return true;
        }
        ++it->second.count;
        if (it->second.count > max_control_per_sec_) {
            ++rate_limited_drops_;
            if (!it->second.warned) {
                it->second.warned = true;
                send_text(transport_, from, "PSYRELAY1|RATE_LIMIT");
            }
            return false;
        }
        return true;
    }

    bool check_relay_rate_limit(const Endpoint& from) {
        const auto now = std::chrono::steady_clock::now();
        if (relay_rate_windows_.size() > 2048 && relay_rate_windows_.find(from.ip) == relay_rate_windows_.end()) {
            relay_rate_windows_.clear();
        }
        auto it = relay_rate_windows_.find(from.ip);
        if (it == relay_rate_windows_.end()) {
            relay_rate_windows_[from.ip] = IpRateWindow{now, 1, false};
            return true;
        }
        const float elapsed = std::chrono::duration<float>(now - it->second.window_start).count();
        if (elapsed >= 1.0f) {
            it->second.window_start = now;
            it->second.count = 1;
            it->second.warned = false;
            return true;
        }
        ++it->second.count;
        if (it->second.count > max_relay_per_sec_) {
            ++relay_rate_limited_drops_;
            return false;
        }
        return true;
    }

    void check_hot_reload() {
        if (banlist_path_.empty() && blocklist_path_.empty()) return;
        const auto now = std::chrono::steady_clock::now();
        if (now - last_reload_check_ < std::chrono::seconds(5)) return;
        last_reload_check_ = now;

        if (!banlist_path_.empty()) {
            std::error_code ec;
            const auto mtime = std::filesystem::last_write_time(banlist_path_, ec);
            if (!ec) {
                if (!banlist_has_mtime_ || mtime != banlist_mtime_) {
                    std::ifstream in(banlist_path_);
                    if (in.is_open()) {
                        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                        load_ip_banlist_text(text);
                        banlist_mtime_ = mtime;
                        banlist_has_mtime_ = true;
                        std::cout << "[psycoop-relay] Hot-reloaded IP banlist (" << banned_ips_.size()
                                  << " entries) from " << banlist_path_ << "\n";
                        std::cout.flush();
                    }
                }
            } else if (banlist_has_mtime_) {
                banned_ips_.clear();
                banlist_has_mtime_ = false;
                std::cout << "[psycoop-relay] IP banlist file removed; cleared active IP bans (0 entries)\n";
                std::cout.flush();
            }
        }

        if (!blocklist_path_.empty()) {
            std::error_code ec;
            const auto mtime = std::filesystem::last_write_time(blocklist_path_, ec);
            if (!ec) {
                if (!blocklist_has_mtime_ || mtime != blocklist_mtime_) {
                    if (content_filter_.load_from_file(blocklist_path_)) {
                        blocklist_mtime_ = mtime;
                        blocklist_has_mtime_ = true;
                        std::cout << "[psycoop-relay] Hot-reloaded word blocklist (" << content_filter_.size()
                                  << " entries) from " << blocklist_path_ << "\n";
                        std::cout.flush();
                    }
                }
            }
        }
    }

    UdpTransport transport_;
    std::unordered_map<std::string, RelayRoom> rooms_;
    std::unordered_map<std::string, IpRateWindow> ip_rate_windows_;
    std::unordered_map<std::string, IpRateWindow> relay_rate_windows_;
    std::unordered_set<std::string> banned_ips_;
    ContentWordFilter content_filter_;
    std::string banlist_path_;
    std::filesystem::file_time_type banlist_mtime_{};
    bool banlist_has_mtime_ = false;
    std::string blocklist_path_;
    std::filesystem::file_time_type blocklist_mtime_{};
    bool blocklist_has_mtime_ = false;
    std::chrono::steady_clock::time_point last_reload_check_{std::chrono::steady_clock::now()};
    std::string server_label_;
    std::string motd_;
    bool require_list_proof_ = false;
    bool allow_legacy_ = true;
    std::random_device random_;
    std::unordered_map<std::string, ListProof> list_proofs_;
    bool private_only_ = false;
    std::chrono::steady_clock::time_point control_send_window_{};
    std::size_t control_send_bytes_ = 0;
    std::size_t max_rooms_ = kMaxRooms;
    std::size_t max_control_per_sec_ = kDefaultControlRatePerSec;
    std::size_t max_relay_per_sec_ = kDefaultRelayRatePerSec;
    float room_ttl_sec_ = 30.0f;
    std::chrono::steady_clock::time_point started_at_{std::chrono::steady_clock::now()};
    std::uint64_t relayed_packets_ = 0;
    std::uint64_t rate_limited_drops_ = 0;
    std::uint64_t relay_rate_limited_drops_ = 0;
    std::uint64_t oversized_drops_ = 0;
};

} // namespace psycoop
