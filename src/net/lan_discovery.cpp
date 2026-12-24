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
#include <ifaddrs.h>
#include <net/if.h>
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
#ifdef SO_REUSEPORT
    ::setsockopt(s, SOL_SOCKET, SO_REUSEPORT, &reuse, sizeof(reuse));
#endif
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
    oss << "BRAINTUMBLER1|"
        << info.game_port << "|"
        << static_cast<unsigned>(info.player_count) << "|"
        << static_cast<unsigned>(info.max_players) << "|"
        << sanitize_field(info.gamemode) << "|"
        << sanitize_field(info.host_level) << "|"
        << sanitize_field(info.host_name) << "|"
        << (info.has_password ? "1" : "0") << "|"
        << sanitize_field(info.server_name) << "|"
        << info.version;
    return oss.str();
}

bool LanDiscovery::parse_beacon(const std::string& payload, const std::string& sender_ip, DiscoveredLobby& out) {
    std::istringstream iss(payload);
    std::string magic, port_s, count_s, max_s, mode, level, name, has_pw_s, server_name, version_s;
    if (!std::getline(iss, magic, '|') || magic != "BRAINTUMBLER1") return false;
    if (!std::getline(iss, port_s, '|')) return false;
    if (!std::getline(iss, count_s, '|')) return false;
    if (!std::getline(iss, max_s, '|')) return false;
    if (!std::getline(iss, mode, '|')) return false;
    if (!std::getline(iss, level, '|')) return false;
    if (!std::getline(iss, name, '|')) return false;
    const bool has_pw_field = static_cast<bool>(std::getline(iss, has_pw_s, '|'));
    const bool has_sname_field = has_pw_field && static_cast<bool>(std::getline(iss, server_name, '|'));
    std::getline(iss, version_s);

    auto trim_cr = [](std::string& s) {
        while (!s.empty() && (s.back() == '\r' || s.back() == '\n')) s.pop_back();
    };
    trim_cr(name);
    trim_cr(has_pw_s);
    trim_cr(server_name);
    trim_cr(version_s);

    auto parse_strict_uint = [](const std::string& s, unsigned long& out_val) -> bool {
        if (s.empty() || s.size() > 6) return false;
        for (unsigned char c : s) {
            if (c < '0' || c > '9') return false;
        }
        std::size_t pos = 0;
        out_val = std::stoul(s, &pos, 10);
        return pos == s.size();
    };
    try {
        unsigned long port_v = 0;
        unsigned long count_v = 0;
        unsigned long max_v = 0;
        if (!parse_strict_uint(port_s, port_v) || port_v < 1 || port_v > 65535) return false;
        if (!parse_strict_uint(count_s, count_v) || count_v > 255) return false;
        if (!parse_strict_uint(max_s, max_v) || max_v < 1 || max_v > 255) return false;
        unsigned long version_v = 1;   // versions up to 2.0 don't send it
        if (!version_s.empty() && (!parse_strict_uint(version_s, version_v) || version_v > 65535)) return false;
        out.version = static_cast<std::uint16_t>(version_v);
        out.host_ip = sender_ip;
        out.game_port = static_cast<std::uint16_t>(port_v);
        out.player_count = static_cast<std::uint8_t>(count_v);
        out.max_players = static_cast<std::uint8_t>(max_v);
        auto sanitize_field = [](const std::string& raw, std::size_t max_len) -> std::string {
            std::string clean;
            clean.reserve(std::min(raw.size(), max_len));
            for (unsigned char ch : raw) {
                if (clean.size() >= max_len) break;
                if (ch >= 0x20 && ch != 0x7F) {
                    clean.push_back(static_cast<char>(ch));
                }
            }
            return clean;
        };
        out.gamemode = sanitize_field(mode, 32);
        out.host_level = sanitize_field(level, 16);
        out.host_name = sanitize_field(name, 32);
        out.has_password = has_pw_field && (has_pw_s == "1");
        out.server_name = has_sname_field ? sanitize_field(server_name, 48) : std::string{};
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<std::string> LanDiscovery::get_interface_broadcast_addresses() {
    std::vector<std::string> targets;
    auto add_unique = [&targets](const std::string& ip) {
        for (const auto& existing : targets) {
            if (existing == ip) return;
        }
        targets.push_back(ip);
    };

#ifdef _WIN32
    SOCKET tmp = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (tmp != INVALID_SOCKET) {
        std::vector<INTERFACE_INFO> ifaces(128);
        DWORD bytes_returned = 0;
        if (::WSAIoctl(tmp, SIO_GET_INTERFACE_LIST, nullptr, 0,
                       ifaces.data(), static_cast<DWORD>(ifaces.size() * sizeof(INTERFACE_INFO)),
                       &bytes_returned, nullptr, nullptr) == 0) {
            const std::size_t count = bytes_returned / sizeof(INTERFACE_INFO);
            for (std::size_t i = 0; i < count; ++i) {
                if ((ifaces[i].iiFlags & IFF_UP) == 0 || (ifaces[i].iiFlags & IFF_LOOPBACK) != 0) {
                    continue;
                }
                if (ifaces[i].iiAddress.Address.sa_family != AF_INET) continue;
                const std::uint32_t addr = ifaces[i].iiAddress.AddressIn.sin_addr.s_addr;
                const std::uint32_t mask = ifaces[i].iiNetmask.AddressIn.sin_addr.s_addr;
                in_addr bcast{};
                bcast.s_addr = (mask != 0) ? (addr | ~mask) : ifaces[i].iiBroadcastAddress.AddressIn.sin_addr.s_addr;
                char buf[INET_ADDRSTRLEN] = {};
                if (::inet_ntop(AF_INET, &bcast, buf, sizeof(buf))) {
                    add_unique(buf);
                }
            }
        }
        ::closesocket(tmp);
    }
#else
    struct ifaddrs* ifaddr = nullptr;
    if (::getifaddrs(&ifaddr) == 0 && ifaddr != nullptr) {
        for (struct ifaddrs* ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next) {
            if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
            if ((ifa->ifa_flags & IFF_UP) == 0 || (ifa->ifa_flags & IFF_LOOPBACK) != 0) continue;
            const auto* sa = reinterpret_cast<const sockaddr_in*>(ifa->ifa_addr);
            const auto* nm = reinterpret_cast<const sockaddr_in*>(ifa->ifa_netmask);
            in_addr bcast{};
            if (nm && nm->sin_addr.s_addr != 0) {
                bcast.s_addr = sa->sin_addr.s_addr | ~nm->sin_addr.s_addr;
            } else if (ifa->ifa_dstaddr && ifa->ifa_dstaddr->sa_family == AF_INET) {
                bcast.s_addr = reinterpret_cast<const sockaddr_in*>(ifa->ifa_dstaddr)->sin_addr.s_addr;
            } else {
                continue;
            }
            char buf[INET_ADDRSTRLEN] = {};
            if (::inet_ntop(AF_INET, &bcast, buf, sizeof(buf))) {
                add_unique(buf);
            }
        }
        ::freeifaddrs(ifaddr);
    }
#endif

    add_unique("255.255.255.255");
    return targets;
}

bool LanDiscovery::broadcast_lobby(const DiscoveredLobby& info,
                                   std::uint16_t discovery_port,
                                   const std::string& target_ip) {
    if (sock_ < 0) return false;
    const std::string payload = serialize_beacon(info);

    std::vector<std::string> targets;
    if (!target_ip.empty()) {
        targets.push_back(target_ip);
    } else {
        targets = get_interface_broadcast_addresses();
    }

    bool any_sent = false;
    for (const auto& ip : targets) {
        sockaddr_in dest{};
        dest.sin_family = AF_INET;
        dest.sin_port = htons(discovery_port);
        if (::inet_pton(AF_INET, ip.c_str(), &dest.sin_addr) != 1) {
            continue;
        }

#ifdef _WIN32
        int sent = ::sendto(static_cast<SOCKET>(sock_), payload.data(), static_cast<int>(payload.size()), 0,
                            reinterpret_cast<const sockaddr*>(&dest), sizeof(dest));
        if (sent == static_cast<int>(payload.size())) any_sent = true;
#else
        ssize_t sent = ::sendto(static_cast<int>(sock_), payload.data(), payload.size(), 0,
                                reinterpret_cast<const sockaddr*>(&dest), sizeof(dest));
        if (sent == static_cast<ssize_t>(payload.size())) any_sent = true;
#endif
    }
    return any_sent;
}

bool LanDiscovery::poll_lobby(DiscoveredLobby& out) {
    if (sock_ < 0) return false;
    char buf[512];
    for (int attempts = 0; attempts < 32; ++attempts) {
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
        if (parse_beacon(std::string(buf, static_cast<std::size_t>(n)), ip_str, out)) {
            return true;
        }
    }
    return false;
}

} // namespace psycoop
