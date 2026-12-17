#pragma once

#include <cstdint>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace psycoop {

struct RoomAddress {
    std::string ip;
    std::uint16_t port = 27777;
};

// Encodes/decodes an IPv4 + UDP port into a short, human-friendly invite code:
// e.g. "192.168.1.42:27777" <-> "PSY-C0A8-012A-6C81"
// Also accepts direct "ip:port" or bare "ip" (defaults to port 27777).
class RoomCode {
public:
    static std::optional<std::string> encode(const std::string& ip, std::uint16_t port) {
        std::uint8_t octets[4] = {};
        if (!parse_ipv4(ip, octets)) {
            return std::nullopt;
        }
        char buf[32];
        std::snprintf(buf, sizeof(buf), "PSY-%02X%02X-%02X%02X-%04X",
                      octets[0], octets[1], octets[2], octets[3], static_cast<unsigned>(port));
        return std::string(buf);
    }

    static std::optional<RoomAddress> decode(std::string input) {
        // Trim whitespace
        const auto start = input.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) return std::nullopt;
        const auto end = input.find_last_not_of(" \t\r\n");
        input = input.substr(start, end - start + 1);

        // 1. Check PSY-XXXX-XXXX-XXXX invite code format
        std::string upper = input;
        for (char& c : upper) {
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        }
        if (upper.rfind("PSY-", 0) == 0) {
            std::string hex;
            for (std::size_t i = 4; i < upper.size(); ++i) {
                char c = upper[i];
                if (c == '-' || c == ' ') continue;
                if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) {
                    return std::nullopt;
                }
                hex.push_back(c);
            }
            if (hex.size() != 12) return std::nullopt;

            auto byte_at = [&](std::size_t pos) -> std::uint8_t {
                return static_cast<std::uint8_t>(std::stoul(hex.substr(pos, 2), nullptr, 16));
            };
            const std::uint8_t a = byte_at(0);
            const std::uint8_t b = byte_at(2);
            const std::uint8_t c = byte_at(4);
            const std::uint8_t d = byte_at(6);
            const std::uint16_t port = static_cast<std::uint16_t>(std::stoul(hex.substr(8, 4), nullptr, 16));
            if (port == 0) return std::nullopt;

            char ip_buf[32];
            std::snprintf(ip_buf, sizeof(ip_buf), "%u.%u.%u.%u", a, b, c, d);
            return RoomAddress{std::string(ip_buf), port};
        }

        // 2. Direct "ip:port" or bare "ip"
        std::string ip_part = input;
        std::uint16_t port = 27777;
        const auto colon = input.rfind(':');
        if (colon != std::string::npos) {
            ip_part = input.substr(0, colon);
            try {
                const unsigned long parsed_port = std::stoul(input.substr(colon + 1));
                if (parsed_port == 0 || parsed_port > 65535) return std::nullopt;
                port = static_cast<std::uint16_t>(parsed_port);
            } catch (...) {
                return std::nullopt;
            }
        }

        std::uint8_t octets[4] = {};
        if (!parse_ipv4(ip_part, octets)) {
            return std::nullopt;
        }
        return RoomAddress{ip_part, port};
    }

private:
    static bool parse_ipv4(const std::string& ip, std::uint8_t out[4]) {
        std::istringstream iss(ip);
        std::string part;
        int idx = 0;
        while (std::getline(iss, part, '.')) {
            if (idx >= 4 || part.empty()) return false;
            for (char c : part) {
                if (c < '0' || c > '9') return false;
            }
            try {
                const unsigned long v = std::stoul(part);
                if (v > 255) return false;
                out[idx++] = static_cast<std::uint8_t>(v);
            } catch (...) {
                return false;
            }
        }
        return idx == 4 && ip.back() != '.';
    }
};

} // namespace psycoop
