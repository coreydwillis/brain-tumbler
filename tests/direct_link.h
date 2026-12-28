#pragma once
// Joins a LAN or direct IP game with hand-made packets: the encrypted link is real, what goes through it is up to the test.
#include "net/psynet.h"
#include "net/security_utils.h"
#include "net/udp_transport.h"

#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

namespace psycoop {

struct DirectLink {
    UdpTransport socket;
    PsyNet link;

    DirectLink() { (void)socket.bind(0); }

    // `pump` runs the host. False if it never answered.
    template <typename Pump>
    bool open(const Endpoint& host, Pump pump, const std::string& pin = "") {
        if (is_open()) return true;
        if (!link.start_direct(socket, host, false, pin)) return false;
        for (int i = 0; i < 200 && !is_open(); ++i) {
            pump();
            read();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if (i % 20 == 19) link.request();
        }
        return is_open();
    }
    bool is_open() const { return link.host_address().port != 0; }
    void send(const std::vector<std::uint8_t>& bytes) { link.send(link.host_address(), bytes); }
    bool poll(ReceivedDatagram& out) {
        read();
        return link.poll(out);
    }
    // What a joiner proves instead of sending the password or token
    std::string proof(const std::string& kind, const std::string& challenge, const std::string& secret) const {
        return challenge_proof(kind, challenge + "|" + link.fingerprint(), secret);
    }

private:
    void read() {
        ReceivedDatagram d;
        while (socket.poll_receive(d)) link.input(d.payload, d.from);
        link.tick();
    }
};

} // namespace psycoop
