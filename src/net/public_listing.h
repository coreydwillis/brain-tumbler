#pragma once

#include "psynet/room_signature.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace psycoop {

// Whether rooms from this build may be in a server's public list.
//
// Brain Tumbler's own server is for its own releases. Someone who copies the project and changes the
// game would otherwise fill that list with rooms nobody there can play in, without knowing it. So a
// build that isn't an official release opens rooms there that aren't listed. Joining them by code works
// as always. A copy with its own server or its own game ID isn't held back.
//
// That only relies on the build being honest about itself. Release builds also hold a private key, and sign
// their public rooms with it when a server asks (docs/psynet-2.md). Both are there for accidents: someone who
// wants the key can dig it out of a release.

struct PublicListing {
    bool official = false;     // made by the Release workflow of this repository
    bool wanted_anyway = false; // BRAIN_TUMBLER_LIST_TEST_BUILD=1, to try a test build with a friend
    std::string_view game;     // this build's game ID
    std::optional<psynet::ReleaseSigner> key; // only in release builds, from the PSYNET_RELEASE_KEY secret
    // Whose list is kept. These are Brain Tumbler's own, also in a copy that has other ones.
    std::string home_game = "psychonauts";
    std::string home_server = "2.31.227.157";
    std::uint16_t home_port = 27779;

    bool allows(std::string_view server, std::uint16_t port) const {
        return official || wanted_anyway || game != home_game || server != home_server || port != home_port;
    }
};

// What this build is. Tests change it.
PublicListing& public_listing_rules();

inline constexpr const char* kNotOfficial =
    "This version isn't an official release, so only people with the code can join.";
inline constexpr const char* kKeyReplaced =
    "This version is too old for the public list, so only people with the code can join. Update Brain Tumbler to be in it.";

} // namespace psycoop
