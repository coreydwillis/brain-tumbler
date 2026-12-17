#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace psycoop {

struct Endpoint {
    std::string ip;
    std::uint16_t port = 0;

    bool operator==(const Endpoint& other) const {
        return ip == other.ip && port == other.port;
    }
};

struct ReceivedDatagram {
    Endpoint from;
    std::vector<std::uint8_t> payload;
};

// Zero-dependency cross-platform non-blocking IPv4 UDP transport (POSIX + Winsock2)
class UdpTransport {
public:
    UdpTransport();
    ~UdpTransport();

    UdpTransport(const UdpTransport&) = delete;
    UdpTransport& operator=(const UdpTransport&) = delete;

    // Bind to port (pass 0 for OS-assigned ephemeral port)
    bool bind(std::uint16_t port);
    void close();

    bool is_open() const;
    std::uint16_t local_port() const { return local_port_; }

    bool send_to(const Endpoint& to, const std::vector<std::uint8_t>& data);
    bool poll_receive(ReceivedDatagram& out);

private:
    std::intptr_t sock_ = -1;
    std::uint16_t local_port_ = 0;
};

} // namespace psycoop
