#pragma once
#include "net/udp_transport.h"
#include <array>
#include <memory>

namespace psycoop {
// One opaque endpoint per encrypted link, independent of its current path. A link goes through a PsyNet server
// (start) or straight to the other computer (start_direct), with the same key exchange and encryption.
class PsyNet {
public:
    PsyNet();
    ~PsyNet();
    // `pin` is the host key fingerprint from an invite. When set, a client accepts only a
    // host whose key matches it, so the relay can't stand in for the host.
    bool start(UdpTransport&, Endpoint, const std::string&, bool host, const std::string& pin = "");
    // For LAN and direct IP games. `host_at` is where a client looks for the host; a host doesn't need it.
    bool start_direct(UdpTransport&, const Endpoint& host_at, bool host, const std::string& pin = "");
    // Where a direct link's packets come from now, or nothing for a link through the server
    Endpoint address_of(const Endpoint&) const;
    std::string fingerprint() const;   // host: its own; client: the host key it accepted
    bool host_verified() const;        // client: the host's key matched the pin
    bool pin_mismatch() const;         // client: a key was offered that didn't match the pin
    static std::string fingerprint_of(const std::uint8_t* public_key); // 16 characters
    static std::string readable(const std::string& fingerprint);         // ABCD-EFGH-JKMN-PQRS
    // The key this player hosts with if the host leaves. Returns its fingerprint, which the others
    // pin when they follow, so nobody else can take the room. The next start() as a host uses it.
    std::string prepare_host_key();
    // Random bytes in hex, or nothing if the system can't make any
    static std::string random_hex(std::size_t bytes);

    // Agrees on a token that's never sent, so someone who only listens to a LAN game can't learn it.
    // The joiner sends key.open, the host answers with reply, and both work out the same token.
    struct TokenKey { std::string open, secret; };
    static TokenKey new_token_key();
    static std::string make_token(const std::string& open, std::string& reply);
    static std::string read_token(const TokenKey& key, const std::string& reply);
    void reset();
    void request();
    void set_join_token(const std::string& token);
    // `from` is only needed for direct links.
    void input(const std::vector<uint8_t>&, const Endpoint& from = {});
    Endpoint host_address() const;
    void accept(const Endpoint&);
    // Direct host: this player left, so their link can make room for someone else.
    void release(const Endpoint&);
    // Relay packets count toward the relay's limit. With allow_relay off, a packet that can't go
    // directly isn't sent, and the result is Held.
    enum class Sent { Direct, Relay, Held };
    Sent send(const Endpoint&, const std::vector<uint8_t>&, bool allow_relay = true);
    bool using_ice() const;
    bool is_direct(const Endpoint& ep) const;
    void tick();
    bool poll(ReceivedDatagram&);
private:
    void begin(const std::string& pin);
    struct State;
    std::unique_ptr<State> state;
    std::array<std::uint8_t, 64> next_key{};   // public, then secret
    bool has_next_key = false;
};
}
