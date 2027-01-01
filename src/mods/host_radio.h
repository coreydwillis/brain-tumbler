#pragma once

#include "sync/sync_table.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <random>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace psycoop {

// Only named music cues from the installed game reference. Never load or purge
// banks here: the level owns its audio banks and cutscene music.
struct RadioTrack { const char* name; const char* cue; };
inline constexpr std::array<RadioTrack, 12> kRadioTracks{{
    {"Campground", "Campground"}, {"Camp at Night", "CampNight"},
    {"Inside the Camp", "CampInside"}, {"Janitor's Sacred Hall", "JanitorsSacredHall"},
    {"Sasha's Cube", "SashasCube"}, {"Sasha's Action", "SashasAction"},
    {"Black Velvetopia", "BlackVelvetopia"}, {"Black Velvet Run", "BlackVelvetRun"},
    {"Lungfishopolis", "Lungfishopolis"}, {"Meat Circus", "MeatCircus"},
    {"Milkman Conspiracy", "MilkmanConspiracy"}, {"Waterloo World", "WaterlooWorld"}
}};

// A single replicated value keeps the track and restart revision atomic.
// Track zero means stopped. Increment the revision even when replaying a track.
inline int radio_track(std::int64_t state) {
    if (state < 0) return 0;
    const auto track = static_cast<int>(state % 256);
    return track <= static_cast<int>(kRadioTracks.size()) ? track : 0;
}
inline std::int64_t radio_state(const SyncTable& table) {
    const auto value = table.get("hostRadio");
    if (!value) return 0;
    const auto number = std::get_if<std::int64_t>(&*value);
    return number && *number >= 0 ? *number : 0;
}
inline std::int64_t next_radio_state(std::int64_t old, int track) {
    if (track < 0 || track > static_cast<int>(kRadioTracks.size())) return old;
    // Bound the revision so arithmetic cannot overflow.
    const auto revision = old >= 0 && old < INT64_MAX - 256 ? old / 256 + 1 : 1;
    return revision * 256 + track;
}
inline bool radio_setting_enabled(const SyncTable& table, const char* key) {
    const auto value = table.get(key);
    const auto enabled = value ? std::get_if<bool>(&*value) : nullptr;
    return enabled && *enabled;
}
inline bool radio_auto_enabled(const SyncTable& table) { return radio_setting_enabled(table, "hostRadioAuto"); }
inline bool radio_shuffle_enabled(const SyncTable& table) { return radio_setting_enabled(table, "hostRadioShuffle"); }
inline bool radio_repeat_enabled(const SyncTable& table) { return radio_setting_enabled(table, "hostRadioRepeat"); }
// A missing bank or failed query must never be treated as a completed track.
inline bool radio_observed_end(bool& seen_playing, const std::string& status) {
    if (status == "playing") { seen_playing = true; return false; }
    // An unavailable poll provides no evidence that playback stopped.
    if (status != "ended") return false;
    const bool ended = seen_playing;
    seen_playing = false;
    return ended;
}
inline int next_radio_track(int current) {
    return current >= 0 && current < static_cast<int>(kRadioTracks.size()) ? current + 1 : 1;
}

// Map a random index to a track, skipping the current track when possible.
inline int shuffled_radio_track(int current, std::size_t index) {
    const auto count = kRadioTracks.size();
    const bool has_current = current > 0 && current <= static_cast<int>(count);
    const auto choices = count - (has_current ? 1 : 0);
    if (!choices) return current;
    int track = static_cast<int>(index % choices) + 1;
    if (has_current && track >= current) ++track;
    return track;
}
inline int select_next_radio_track(int current, const SyncTable& table) {
    if (!radio_shuffle_enabled(table)) return next_radio_track(current);
    static thread_local std::mt19937 rng(static_cast<std::uint32_t>(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    const bool has_current = current > 0 && current <= static_cast<int>(kRadioTracks.size());
    std::uniform_int_distribution<std::size_t> pick(0, kRadioTracks.size() - (has_current ? 2 : 1));
    return shuffled_radio_track(current, pick(rng));
}
inline int radio_auto_next_track(int current, const SyncTable& table) {
    return radio_repeat_enabled(table) && current > 0 ? current : select_next_radio_track(current, table);
}

// The host owns the queue. Replicate its bounded representation for the menu
// and late joiners. Reject malformed entries instead of playing a wrong cue.
inline constexpr std::size_t kRadioQueueLimit = 12;
inline std::vector<int> radio_queue(const SyncTable& table) {
    const auto value = table.get("hostRadioQueue");
    const auto encoded = value ? std::get_if<std::string>(&*value) : nullptr;
    std::vector<int> tracks;
    if (!encoded || encoded->empty()) return tracks;
    int track = 0;
    for (const char ch : *encoded) {
        if (ch == ',') {
            if (!track || tracks.size() >= kRadioQueueLimit) return {};
            tracks.push_back(track);
            track = 0;
        } else {
            if (ch < '0' || ch > '9') return {};
            const int digit = ch - '0';
            const int limit = static_cast<int>(kRadioTracks.size());
            if ((!track && !digit) || digit > limit || track > (limit - digit) / 10) return {};
            track = track * 10 + digit;
        }
    }
    if (!track || tracks.size() >= kRadioQueueLimit) return {};
    tracks.push_back(track);
    return tracks;
}
inline void set_radio_queue(SyncTable& table, const std::vector<int>& tracks) {
    std::string encoded;
    for (const int track : tracks) {
        if (!encoded.empty()) encoded += ',';
        encoded += std::to_string(track);
    }
    table.set("hostRadioQueue", encoded);
}
inline bool enqueue_radio_track(SyncTable& table, int track) {
    if (track < 1 || track > static_cast<int>(kRadioTracks.size())) return false;
    auto queue = radio_queue(table);
    if (queue.size() >= kRadioQueueLimit) return false;
    queue.push_back(track);
    set_radio_queue(table, queue);
    return true;
}
// Positions are one-based, matching the queue shown to players.
inline bool remove_radio_queue_position(SyncTable& table, std::size_t position) {
    auto queue = radio_queue(table);
    if (position == 0 || position > queue.size()) return false;
    queue.erase(queue.begin() + static_cast<std::ptrdiff_t>(position - 1));
    set_radio_queue(table, queue);
    return true;
}

inline int take_next_radio_track(int current, SyncTable& table, bool automatic) {
    auto queue = radio_queue(table);
    if (!queue.empty()) {
        const int next = queue.front();
        queue.erase(queue.begin());
        set_radio_queue(table, queue);
        return next;
    }
    return automatic ? radio_auto_next_track(current, table) : select_next_radio_track(current, table);
}

// Skip only tracks whose load actually failed during this automatic run.
// A full pass with no playable tracks stops the radio.
inline int radio_next_available(int current, SyncTable& table, std::uint64_t failed) {
    static_assert(kRadioTracks.size() <= 64, "radio failure mask is too small");
    if (current < 1 || current > static_cast<int>(kRadioTracks.size())) return 0;
    const auto available = [&](int track) {
        return track > 0 && track <= static_cast<int>(kRadioTracks.size()) &&
               !(failed & (std::uint64_t{1} << (track - 1)));
    };
    auto queue = radio_queue(table);
    while (!queue.empty()) {
        const int track = queue.front();
        queue.erase(queue.begin());
        set_radio_queue(table, queue);
        if (available(track)) return track;
    }
    const int preferred = radio_auto_next_track(current, table);
    if (available(preferred)) return preferred;
    int track = current;
    for (std::size_t i = 0; i < kRadioTracks.size(); ++i) {
        track = next_radio_track(track);
        if (available(track)) return track;
    }
    return 0;
}

inline int radio_after_load_failure(int current, SyncTable& table, std::uint64_t& failed) {
    if (current < 1 || current > static_cast<int>(kRadioTracks.size())) return 0;
    failed |= std::uint64_t{1} << (current - 1);
    return radio_next_available(current, table, failed);
}

} // namespace psycoop
