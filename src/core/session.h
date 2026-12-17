#pragma once

#include "sync/sync_table.h"
#include "sync/sync_types.h"
#include <array>

namespace psycoop {

class CoopSession {
public:
    CoopSession();

    // Recomputes area-host flags whenever a player joins, leaves, or changes level_code
    void recompute_area_hosts();

    std::array<NetworkPlayer, kMaxPlayers>& network_players() { return network_players_; }
    const std::array<NetworkPlayer, kMaxPlayers>& network_players() const { return network_players_; }

    SyncTable& global_sync_table() { return global_sync_table_; }
    const SyncTable& global_sync_table() const { return global_sync_table_; }
    SyncTable& player_sync_table(std::size_t idx) { return player_sync_tables_.at(idx); }
    const SyncTable& player_sync_table(std::size_t idx) const { return player_sync_tables_.at(idx); }

private:
    std::array<NetworkPlayer, kMaxPlayers> network_players_{};
    SyncTable global_sync_table_;
    std::array<SyncTable, kMaxPlayers> player_sync_tables_{};
};

} // namespace psycoop
