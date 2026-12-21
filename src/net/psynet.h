#pragma once
#include "net/udp_transport.h"
#include <memory>

namespace psycoop {
// One opaque endpoint per encrypted link, independent of its current path.
class PsyNet {
public:
    PsyNet();
    ~PsyNet();
    // `pin` is the host key fingerprint from an invite. When set, a client accepts only a
    // host whose key matches it, so the relay can't stand in for the host.
    bool start(UdpTransport&, Endpoint, const std::string&, bool host, const std::string& pin = "");
    std::string fingerprint() const;   // host: its own; client: the host key it accepted
    bool host_verified() const;        // client: the host's key matched the pin
    bool pin_mismatch() const;         // client: a key was offered that didn't match the pin
    static std::string fingerprint_of(const std::uint8_t* public_key); // 16 characters
    void reset();
    void request();
    void input(const std::vector<uint8_t>&);
    Endpoint host_address() const;
    void accept(const Endpoint&);
    // True when it went through the relay, whose packet limit it counts toward.
    bool send(const Endpoint&, const std::vector<uint8_t>&);
    bool using_ice() const;
    bool is_direct(const Endpoint& ep) const;
    void tick();
    bool poll(ReceivedDatagram&);
private:
    struct State;
    std::unique_ptr<State> state;
};
}
