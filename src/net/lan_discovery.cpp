#include "net/lan_discovery.h"

#include <cstring>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace psycoop {

namespace {

#ifdef _WIN32
struct DiscoveryWsaInit {
    DiscoveryWsaInit() {
        WSADATA wsa{};
        WSAStartup(MAKEWORD(2, 2), &wsa);
    }
    ~DiscoveryWsaInit() { WSACleanup(); }
};
void ensure_wsa() {
    static DiscoveryWsaInit init;
    (void)init;
}
#endif

std::string sanitize_field(std::string s) {
    for (char& c : s) {
        if (c == '|' || c == '\n' || c == '\r') c = ' ';
    }
    return s;
}

} // namespace

LanDiscovery::LanDiscovery() {
#ifdef _WIN32
    ensure_wsa();
#endif
}

LanDiscovery::~LanDiscovery() {
    close();
}

void LanDiscovery::close() {
    if (sock_ < 0) return;
#ifdef _WIN32
    ::closesocket(static_cast<SOCKET>(sock_));
#else
    ::close(static_cast<int>(sock_));
#endif
    sock_ = -1;
    bound_port_ = 0;
}

bool LanDiscovery::open_broadcaster() {
    close();
#ifdef _WIN32
    SOCKET s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return false;
    BOOL broadcast = TRUE;
    ::setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&broadcast), sizeof(broadcast));
    u_long non_blocking = 1;
    ::ioctlsocket(s, FIONBIO, &non_blocking);
#else
    int s = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return false;
    int broadcast = 1;
    ::setsockopt(s, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof(broadcast));
    int flags = ::fcntl(s, F_GETFL, 0);
    if (flags >= 0) ::fcntl(s, F_SETFL, flags | O_NONBLOCK);
#endif
    sock_ = static_cast<std::intptr_t>(s);
    return true;
}

bool LanDiscovery::open_listener(std::uint16_t discovery_port) {
    close();
#ifdef _WIN32
    SOCKET s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return false;
    BOOL reuse = TRUE;
    ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
    u_long non_blocking = 1;
    ::ioctlsocket(s, FIONBIO, &non_blocking);
#else
    int s = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return false;
    int reuse = 1;
    ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    int flags = ::fcntl(s, F_GETFL, 0);
    if (flags >= 0) ::fcntl(s, F_SETFL, flags | O_NONBLOCK);
#endif

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(discovery_port);
    if (::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
#ifdef _WIN32
        ::closesocket(s);
#else
        ::close(s);
#endif
        return false;
    }

    sockaddr_in bound{};
#ifdef _WIN32
    int len = sizeof(bound);
#else
    socklen_t len = sizeof(bound);
#endif
    if (::getsockname(s, reinterpret_cast<sockaddr*>(&bound), &len) == 0) {
        bound_port_ = ntohs(bound.sin_port);
    } else {
        bound_port_ = discovery_port;
    }

    sock_ = static_cast<std::intptr_t>(s);
    return true;
}

std::string LanDiscovery::serialize_beacon(const DiscoveredLobby& info) {
    std::ostringstream oss;
    oss << "PSYCOOP1|"
        << info.game_port << "|"
        << static_cast<unsigned>(info.player_count) << "|"
        << static_cast<unsigned>(info.max_players) << "|"
        << sanitize_field(info.gamemode) << "|"
        << sanitize_field(info.host_level) << "|"
        << sanitize_field(info.host_name);
    return oss.str();
}

bool LanDiscovery::parse_beacon(const std::string& payload, const std::string& sender_ip, DiscoveredLobby& out) {
    std::istringstream iss(payload);
    std::string magic, port_s, count_s, max_s, mode, level, name;
    if (!std::getline(iss, magic, '|') || magic != "PSYCOOP1") return false;
    if (!std::getline(iss, port_s, '|')) return false;
    if (!std::getline(iss, count_s, '|')) return false;
    if (!std::getline(iss, max_s, '|')) return false;
    if (!std::getline(iss, mode, '|')) return false;
    if (!std::getline(iss, level, '|')) return false;
    if (!std::getline(iss, name)) return false;

    try {
        out.host_ip = sender_ip;
        out.game_port = static_cast<std::uint16_t>(std::stoul(port_s));
        out.player_count = static_cast<std::uint8_t>(std::stoul(count_s));
        out.max_players = static_cast<std::uint8_t>(std::stoul(max_s));
        out.gamemode = mode;
        out.host_level = level;
        out.host_name = name;
        return out.game_port > 0;
    } catch (...) {
        return false;
    }
}

bool LanDiscovery::broadcast_lobby(const DiscoveredLobby& info,
                                   std::uint16_t discovery_port,
                                   const std::string& target_ip) {
    if (sock_ < 0) return false;
    const std::string payload = serialize_beacon(info);

    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_port = htons(discovery_port);
    if (::inet_pton(AF_INET, target_ip.c_str(), &dest.sin_addr) != 1) {
        return false;
    }

#ifdef _WIN32
    int sent = ::sendto(static_cast<SOCKET>(sock_), payload.data(), static_cast<int>(payload.size()), 0,
                        reinterpret_cast<const sockaddr*>(&dest), sizeof(dest));
    return sent == static_cast<int>(payload.size());
#else
    ssize_t sent = ::sendto(static_cast<int>(sock_), payload.data(), payload.size(), 0,
                            reinterpret_cast<const sockaddr*>(&dest), sizeof(dest));
    return sent == static_cast<ssize_t>(payload.size());
#endif
}

bool LanDiscovery::poll_lobby(DiscoveredLobby& out) {
    if (sock_ < 0) return false;
    char buf[512];
    sockaddr_in src{};
#ifdef _WIN32
    int src_len = sizeof(src);
    int n = ::recvfrom(static_cast<SOCKET>(sock_), buf, static_cast<int>(sizeof(buf) - 1), 0,
                       reinterpret_cast<sockaddr*>(&src), &src_len);
#else
    socklen_t src_len = sizeof(src);
    ssize_t n = ::recvfrom(static_cast<int>(sock_), buf, sizeof(buf) - 1, 0,
                           reinterpret_cast<sockaddr*>(&src), &src_len);
#endif
    if (n <= 0) return false;
    buf[n] = '\0';

    char ip_str[INET_ADDRSTRLEN] = {};
    ::inet_ntop(AF_INET, &src.sin_addr, ip_str, sizeof(ip_str));
    return parse_beacon(std::string(buf, static_cast<std::size_t>(n)), ip_str, out);
}

} // namespace psycoop
