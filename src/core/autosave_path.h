#pragma once

#include <cstddef>

namespace psycoop {

// True for the single player autosave, "Profiles/<profile>/SavedGame0". Multiplayer loads each room as a new game, and
// the game saves by itself when a level starts, which would replace the player's story. The slots that a player picks
// in the journal have higher numbers.
inline bool is_autosave_path(const char* path) {
    static constexpr char kName[] = "savedgame0";
    static constexpr std::size_t kLength = sizeof(kName) - 1;
    if (!path) return false;
    for (; *path; ++path) {
        std::size_t n = 0;
        while (n < kLength && (path[n] >= 'A' && path[n] <= 'Z' ? path[n] + ('a' - 'A') : path[n]) == kName[n]) ++n;
        if (n == kLength && (path[n] < '0' || path[n] > '9')) return true;
    }
    return false;
}

} // namespace psycoop
