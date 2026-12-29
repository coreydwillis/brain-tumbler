#pragma once

#include "sync/sync_table.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>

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
inline bool radio_auto_enabled(const SyncTable& table) {
    const auto value = table.get("hostRadioAuto");
    const auto enabled = value ? std::get_if<bool>(&*value) : nullptr;
    return enabled && *enabled;
}
// A missing bank or failed query must never be treated as a completed track.
inline bool radio_observed_end(bool& seen_playing, const std::string& status) {
    if (status == "playing") { seen_playing = true; return false; }
    const bool ended = status == "ended" && seen_playing;
    seen_playing = false;
    return ended;
}
inline int next_radio_track(int current) {
    return current >= 0 && current < static_cast<int>(kRadioTracks.size()) ? current + 1 : 1;
}

} // namespace psycoop
