#pragma once
#include "net/udp_transport.h"
#include <memory>

namespace psycoop {
// One opaque endpoint per encrypted link, independent of its current path.
class PsyNet {
public:
    PsyNet();
    ~PsyNet();
    bool start(UdpTransport&, Endpoint, const std::string&, bool host);
    void reset();
    void request();
    void input(const std::vector<uint8_t>&);
    Endpoint host_address() const;
    void accept(const Endpoint&);
    void send(const Endpoint&, const std::vector<uint8_t>&);
    bool using_ice() const;
    void tick();
    bool poll(ReceivedDatagram&);
private:
    struct State;
    std::unique_ptr<State> state;
};
}
