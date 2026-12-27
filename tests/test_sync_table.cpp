#include "core/session.h"
#include "sync/sync_table.h"
#include <cassert>
#include <iostream>

int main() {
    using namespace psycoop;

    // 1. Test SyncTable dirty tracking & remote conflict resolution
    SyncTable host_table;
    SyncTable client_table;

    host_table.set("gamemode", std::string("hide_and_seek"));
    host_table.set("round_timer", std::int64_t{180});

    auto dirty = host_table.drain_dirty();
    assert(dirty.size() == 2);
    assert(host_table.drain_dirty().empty());

    for (const auto& change : dirty) {
        assert(client_table.apply_remote(change));
    }
    assert(std::get<std::string>(*client_table.get("gamemode")) == "hide_and_seek");
    assert(std::get<std::int64_t>(*client_table.get("round_timer")) == 180);

    // Older revision must be rejected
    assert(!client_table.apply_remote(SyncChange{"round_timer", std::int64_t{999}, 1}));
    assert(std::get<std::int64_t>(*client_table.get("round_timer")) == 180);

    // 2. Test independent levels + per-level Area-Host assignment
    CoopSession session;
    auto& players = session.network_players();
    players[0].connected = true;
    players[0].level_code = "CASA"; // Whispering Rock
    players[1].connected = true;
    players[1].level_code = "MMI1"; // Milkman Conspiracy
    players[2].connected = true;
    players[2].level_code = "MMI1"; // Also in Milkman Conspiracy

    session.recompute_area_hosts();
    assert(players[0].is_area_host);  // Sole host of CASA
    assert(players[1].is_area_host);  // First player in MMI1 -> Area Host of MMI1
    assert(!players[2].is_area_host); // Second player in MMI1 -> Area Client

    // Player 1 leaves MMI1 -> Player 2 seamlessly inherits MMI1 authority
    players[1].level_code = "BVES";
    session.recompute_area_hosts();
    assert(players[1].is_area_host);  // Now Area Host of BVES
    assert(players[2].is_area_host);  // Migrated Area Host of MMI1

    std::cout << "All brain_tumbler_core tests passed!\n";
    return 0;
}
// Test of the build rules, not for merging
// Second push
