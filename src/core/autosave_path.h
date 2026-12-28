#pragma once

#include <atomic>
#include <cstddef>

namespace psycoop {

// True for the two saves in "Profiles/<profile>" that the game writes by itself: SavedGame0, the autosave, and
// SavedGame6, from just before the point of no return (CustomAutosave in the scripts). Multiplayer loads each room as a
// new game, so they would replace the player's story. The journal only offers SavedGame1 to SavedGame5.
inline bool is_autosave_path(const char* path) {
    static constexpr char kName[] = "savedgame";
    static constexpr std::size_t kLength = sizeof(kName) - 1;
    if (!path) return false;
    for (; *path; ++path) {
        std::size_t n = 0;
        while (n < kLength && (path[n] >= 'A' && path[n] <= 'Z' ? path[n] + ('a' - 'A') : path[n]) == kName[n]) ++n;
        if (n == kLength && (path[n] == '0' || path[n] == '6') && (path[n + 1] < '0' || path[n + 1] > '9')) return true;
    }
    return false;
}

// Says for how long the autosaves are kept: from when a room opens until the player is back in the start menu, where the
// game never saves. A room's level goes on after the connection is lost, and the game would still save it.
class AutosaveGuard {
public:
    // Once a frame. `level` gives the current level's code, and is only asked after the room has ended.
    template <class Level>
    void tick(bool in_room, Level&& level) {
        if (in_room) {
            kept_.store(true, std::memory_order_relaxed);
        } else if (kept_.load(std::memory_order_relaxed) && level() == "STMU") {
            kept_.store(false, std::memory_order_relaxed);
        }
    }

    // Multiplayer has stopped, which ends in the start menu
    void let_go() { kept_.store(false, std::memory_order_relaxed); }

    bool kept() const { return kept_.load(std::memory_order_relaxed); }

private:
    std::atomic<bool> kept_{false};
};

} // namespace psycoop
