#pragma once

// Tests run the PsyNet server in-process. Its source is in coreydwillis/psynet-server.
#include "core/product.h"

#include "psynet/relay_server.h"

namespace psycoop {

class RelayServer : public psynet::RelayServer {
public:
    RelayServer() {
        std::string error;
        set_games(kGameId, error);
    }
};

} // namespace psycoop
