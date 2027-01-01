#include "core/session.h"
#include "mods/host_radio.h"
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

    // Radio track and restart revision travel together, including to late joiners.
    assert(radio_state(host_table) == 0);
    assert(radio_track(-1) == 0 && radio_track(255) == 0);
    assert(!radio_auto_enabled(host_table));
    host_table.set("hostRadioAuto", true);
    assert(radio_auto_enabled(host_table));
    bool seen_playing = false;
    assert(!radio_observed_end(seen_playing, "ended"));
    assert(!radio_observed_end(seen_playing, "unavailable") && !seen_playing);
    assert(!radio_observed_end(seen_playing, "playing") && seen_playing);
    assert(!radio_observed_end(seen_playing, "unavailable") && seen_playing);
    assert(!radio_observed_end(seen_playing, "unavailable") && seen_playing);
    assert(radio_observed_end(seen_playing, "ended") && !seen_playing);
    assert(!radio_observed_end(seen_playing, "ended"));
    assert(!radio_shuffle_enabled(host_table) && !radio_repeat_enabled(host_table));
    assert(!enqueue_radio_track(host_table, 0));
    assert(enqueue_radio_track(host_table, 5));
    assert(enqueue_radio_track(host_table, 7));
    host_table.set("hostRadioRepeat", true);
    assert(take_next_radio_track(3, host_table, true) == 5);
    assert(take_next_radio_track(5, host_table, false) == 7);
    assert(take_next_radio_track(7, host_table, true) == 7);
    host_table.set("hostRadioRepeat", false);
    for (std::size_t i = 0; i < kRadioQueueLimit; ++i) assert(enqueue_radio_track(host_table, 1));
    assert(!enqueue_radio_track(host_table, 2));
    assert(!remove_radio_queue_position(host_table, 0));
    assert(!remove_radio_queue_position(host_table, kRadioQueueLimit + 1));
    assert(remove_radio_queue_position(host_table, 2));
    assert(radio_queue(host_table).size() == kRadioQueueLimit - 1);
    assert(enqueue_radio_track(host_table, 2));
    assert(radio_queue(host_table).back() == 2);
    set_radio_queue(host_table, {});
    host_table.set("hostRadioQueue", std::string(1000, '9'));
    assert(radio_queue(host_table).empty());
    host_table.set("hostRadioQueue", std::string("1,99"));
    assert(radio_queue(host_table).empty());
    set_radio_queue(host_table, {});
    for (int current = 0; current <= static_cast<int>(kRadioTracks.size()); ++current) {
        bool seen[kRadioTracks.size() + 1]{};
        const auto choices = kRadioTracks.size() - (current ? 1 : 0);
        for (std::size_t i = 0; i < choices; ++i) {
            const int track = shuffled_radio_track(current, i);
            assert(track > 0 && track <= static_cast<int>(kRadioTracks.size()));
            assert(track != current && !seen[track]);
            seen[track] = true;
        }
    }
    host_table.set("hostRadioShuffle", true);
    host_table.set("hostRadioRepeat", true);
    assert(radio_shuffle_enabled(host_table) && radio_repeat_enabled(host_table));
    assert(radio_auto_next_track(3, host_table) == 3);
    assert(select_next_radio_track(3, host_table) != 3);
    host_table.set("hostRadioRepeat", false);
    assert(radio_auto_next_track(3, host_table) != 3);
    host_table.set("hostRadioShuffle", false);
    assert(radio_auto_next_track(3, host_table) == 4);
    std::uint64_t failed_tracks = 0;
    set_radio_queue(host_table, {3, 7, 7, 8});
    assert(radio_after_load_failure(3, host_table, failed_tracks) == 7);
    assert(radio_after_load_failure(7, host_table, failed_tracks) == 8);
    assert(radio_queue(host_table).empty());
    int candidate = 8;
    for (std::size_t i = 2; i < kRadioTracks.size(); ++i) {
        candidate = radio_after_load_failure(candidate, host_table, failed_tracks);
        if (i + 1 < kRadioTracks.size()) assert(candidate != 0);
    }
    assert(candidate == 0);
    assert(radio_after_load_failure(-1, host_table, failed_tracks) == 0);
    assert(next_radio_track(0) == 1);
    assert(next_radio_track(static_cast<int>(kRadioTracks.size())) == 1);
    const auto playing = next_radio_state(0, 3);
    assert(radio_track(playing) == 3);
    const auto replay = next_radio_state(playing, 3);
    assert(replay != playing && radio_track(replay) == 3);
    assert(next_radio_state(replay, 999) == replay);
    host_table.set("hostRadio", replay);
    for (const auto& change : host_table.drain_dirty()) client_table.apply_remote(change);
    assert(radio_state(client_table) == replay);
    SyncTable late_joiner;
    for (const auto& change : host_table.snapshot_all()) late_joiner.apply_remote(change);
    assert(radio_track(radio_state(late_joiner)) == 3);
    const auto stopped = next_radio_state(replay, 0);
    host_table.set("hostRadio", stopped);
    for (const auto& change : host_table.drain_dirty()) client_table.apply_remote(change);
    assert(radio_track(radio_state(client_table)) == 0);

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
