#include "net/online_lobbies.h"

#include "core/product.h"
#include "mods/world_registry.h"
#include "net/packet.h"
#include "net/public_name.h"
#include "net/udp_transport.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <map>
#include <optional>
#include <string_view>
#include <thread>
#include <utility>

namespace psycoop {
namespace {

using namespace std::chrono_literals;
const std::string kRequest = "PSYRELAY1|LIST3|" + std::string(kGameId);
constexpr std::size_t kMaxRooms = 256;

bool decimal(std::string_view s) {
    return !s.empty() && s.find_first_not_of("0123456789") == std::string_view::npos;
}

bool valid_challenge(std::string_view s) {
    const auto dash = s.find('-');
    return s.size() <= 41 && dash != s.npos && dash <= 20 && s.size() - dash - 1 <= 20 &&
           decimal(s.substr(0, dash)) && decimal(s.substr(dash + 1));
}

std::optional<unsigned> number(std::string_view s) {
    unsigned value = 0;
    if (s.empty()) return std::nullopt;
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (error != std::errc{} || end != s.data() + s.size()) return std::nullopt;
    return value;
}

std::optional<OnlineLobby> parse_lobby(const std::array<std::string_view, 14>& fields) {
    const auto code = fields[2];
    if (code.size() < 2 || code.size() > 32 || decimal(code) ||
        code.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_") != code.npos) {
        return std::nullopt;
    }
    const auto players = number(fields[5]);
    const auto capacity = number(fields[6]);
    const auto version = number(fields[12]);
    if (!players || !capacity || *capacity == 0 || *capacity > 255 || *players > *capacity || !version ||
        (fields[10] != "0" && fields[10] != "1") ||
        !valid_public_name(fields[9], 32) || !valid_public_name(fields[11], 48)) return std::nullopt;

    const auto name = [](std::string_view s) {
        const auto start = s.find_first_not_of(' ');
        return start == s.npos ? std::string() : std::string(s.substr(start, s.find_last_not_of(' ') - start + 1));
    };
    std::string host = name(fields[9]);
    std::string label = name(fields[11]);
    if (label.empty()) label = (host.empty() ? "Host" : host) + "'s Lobby";
    // Mode and level are short names. Anything else is left out rather than shown.
    const auto token = [](std::string_view s) {
        const bool ok = !s.empty() && s.size() <= 24 &&
                        s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == s.npos;
        return ok ? std::string(s) : std::string();
    };
    const auto host_ping = number(fields[13]); // servers before 2.3 don't send it
    return OnlineLobby{std::string(code), std::move(label), *players, *capacity, fields[10] == "1",
                       *version, token(fields[7]), token(fields[8]), std::move(host),
                       host_ping && *host_ping <= 5000 ? *host_ping : 0};
}

} // namespace

OnlineLobbyList query_online_lobbies(const std::string& host, std::uint16_t port) {
    const Endpoint directory{UdpTransport::resolve_ipv4(host), port};
    UdpTransport udp;
    const auto send = [&](std::string_view msg) {
        return udp.send_to(directory, std::vector<std::uint8_t>(msg.begin(), msg.end()));
    };
    if (directory.ip.empty() || !udp.bind(0) || !send(kRequest)) return {};

    OnlineLobbyList result;
    std::map<std::string, OnlineLobby> rooms;
    bool answered = false;
    std::optional<unsigned> expected_rows;
    const auto asked = std::chrono::steady_clock::now();
    const auto deadline = asked + 1200ms;
    ReceivedDatagram d;
    while (std::chrono::steady_clock::now() < deadline) {
        if (!udp.poll_receive(d)) {
            std::this_thread::sleep_for(5ms);
            continue;
        }
        if (!(d.from == directory) || d.payload.size() > 1024) continue;
        std::string_view line(reinterpret_cast<const char*>(d.payload.data()), d.payload.size());
        std::array<std::string_view, 14> fields{};
        std::size_t count = 0;
        for (auto& field : fields) {
            const auto delimiter = line.find('|');
            field = line.substr(0, delimiter);
            ++count;
            if (delimiter == line.npos) break;
            line.remove_prefix(delimiter + 1);
        }
        if (fields[0] != "PSYRELAY1") continue;
        if (result.ping_ms == 0) {
            const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - asked);
            result.ping_ms = std::max(1u, static_cast<unsigned>(took.count()));
        }
        if (fields[1] == "LIST_CHALLENGE" && count == 3 && !answered && valid_challenge(fields[2])) {
            if (!send(kRequest + "|" + std::string(fields[2]))) return {};
            answered = true;
        } else if (fields[1] == "UNSUPPORTED_GAME") {
            return {};
        } else if (fields[1] == "LIST_END" && count == 3) {
            if (const auto rows = number(fields[2])) {
                expected_rows = rows;
                result.reachable = true;
            }
        } else if (fields[1] == "LOBBY" && count >= 13) {
            if (auto lobby = parse_lobby(fields)) {
                result.reachable = true;
                if (rooms.size() < kMaxRooms) rooms.insert_or_assign(lobby->room_code, std::move(*lobby));
            }
        }
        // The end marker can arrive before some of the rows over UDP.
        if (expected_rows && rooms.size() >= std::min<std::size_t>(*expected_rows, kMaxRooms)) break;
    }
    for (auto& [code, room] : rooms) {
        // Another game's, or from a version with levels this one doesn't have. Nobody here could play in it.
        if (!WorldRegistry::is_level(room.level)) continue;
        if (room.ping_ms > 0) room.ping_ms += result.ping_ms;
        result.rooms.push_back(std::move(room));
    }
    return result;
}

} // namespace psycoop
