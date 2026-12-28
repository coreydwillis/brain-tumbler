#pragma once

// Other players who are in the multiplayer menu right now, through the PsyNet server. The messages are
// in psynet-server's docs/protocol.md. Servers before 2.3 don't answer, and then nobody shows.

#include "net/udp_transport.h"
#include "sync/sync_types.h"

#include <future>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace psycoop {

struct MenuPerson {
    std::string id;     // the server's, the same while they're there
    std::string name;
    std::string character; // a character's short name
    PlayerState state;
};

// What the server passes on about someone: "raz,x,y,z,rx,ry,rz,animation"
std::string write_menu_state(const std::string& character, const PlayerState& state);
bool read_menu_state(std::string_view text, MenuPerson& out);

class MenuPlayers {
public:
    static constexpr std::size_t kShown = 8; // servers up to 2.6 send 6

    // Call every frame while the player is on the brain. `state` is empty to watch without being seen.
    void tick(float dt, const std::string& host, std::uint16_t port, const std::string& name, const std::string& state);
    void leave();
    const std::vector<MenuPerson>& people() const { return people_; }

private:
    static constexpr float kSendSec = 0.25f;
    static constexpr float kRetrySec = 10.0f; // while the server doesn't answer
    static constexpr float kGoneSec = 5.0f;
    void receive(const std::string& message);

    UdpTransport udp_;
    std::string server_;                 // the one asked for, as host:port
    std::uint16_t port_ = 0;
    std::future<std::string> looking_up_;
    Endpoint endpoint_;
    std::vector<MenuPerson> people_;
    float lookup_sec_ = 0.0f;
    float send_sec_ = 0.0f;
    float silent_sec_ = 0.0f;
};

} // namespace psycoop
