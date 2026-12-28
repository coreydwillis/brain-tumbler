#pragma once

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace psycoop {

// The values a player's own game may set in its player table. Everything else there belongs to
// the host. Add a name here when a guest's game has to tell the others something.
inline constexpr std::array<std::string_view, 16> kGuestValues = {
    "ready", "voteReq", "voteChoice", "chaosPick", "duelReq", "duelResp",
    "teamPick", "titlePick", "meritAsk", "hostKey", "hitBy", "bossInfo", "huntOffer", "storyCopy",
    "webOffer", "webTake",
};

// Values the host sets for each player. Mods can't hand these over to guests.
inline constexpr std::array<std::string_view, 17> kHostPlayerValues = {
    "isSeeker", "isCaught", "team", "score", "wins", "tags", "items", "checkpoint", "streak", "isDowned",
    "joinedLate", "brStormHits", "hitsLeft", "huntMask", "racePlace", "modeText", "storySent",
};

inline bool is_guest_value(std::string_view key) {
    return std::find(kGuestValues.begin(), kGuestValues.end(), key) != kGuestValues.end();
}

inline bool is_host_player_value(std::string_view key) {
    return key.substr(0, 5) == "merit" ||
           std::find(kHostPlayerValues.begin(), kHostPlayerValues.end(), key) != kHostPlayerValues.end();
}

} // namespace psycoop
