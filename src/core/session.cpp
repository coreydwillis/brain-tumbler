#include "core/session.h"
#include <unordered_set>

namespace psycoop {

CoopSession::CoopSession() {
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        network_players_[i].global_index = i;
    }
}

void CoopSession::recompute_area_hosts() {
    std::unordered_set<std::string> claimed_levels;
    for (auto& np : network_players_) {
        np.is_area_host = false;
        if (!np.connected || np.level_code.empty()) {
            continue;
        }
        // Lowest connected global_index in a given level_code becomes its authoritative area host
        if (claimed_levels.insert(np.level_code).second) {
            np.is_area_host = true;
        }
    }
}

} // namespace psycoop
