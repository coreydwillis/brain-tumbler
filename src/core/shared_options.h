#pragma once

// Host rules that are only an on/off switch for shared/tweaks/tweaks.lua. A new one needs a line
// here and a field in CoopConfig and the starters. The menus, chat commands, settings and sync
// all read this list.

#include "core/config.h"

#include <array>
#include <cstddef>
#include <string>

namespace psycoop {

struct SharedOption {
    const char* label;
    const char* key;     // the brain-tumbler.ini key, also used to sync it
    const char* tweak;   // the name in tweaks.lua
    const char* command; // the chat command
    const char* help;
    bool CoopConfig::*flag;
};

inline constexpr std::size_t kSharedOptionCount = 7;
using SharedOptionValues = std::array<bool, kSharedOptionCount>;

inline const std::array<SharedOption, kSharedOptionCount>& shared_options() {
    static const std::array<SharedOption, kSharedOptionCount> kOptions = {{
        {"Disable Camera Shake", "disable_camera_shake", "disable_camera_shake", "/noshake",
         "Suppress camera shake during gameplay.", &CoopConfig::disable_camera_shake},
        {"Narrative Combat", "narrative_combat", "narrative_combat", "/narrative",
         "Halves enemy health and doubles player damage for story-focused combat.", &CoopConfig::narrative_combat},
        {"Regenerate Health", "regenerate_health", "regenerate_health", "/regen",
         "Everyone slowly heals, as at a high rank.", &CoopConfig::regenerate_health},
        {"Unlimited Lives", "unlimited_lives", "unlimited_lives", "/lives",
         "Nobody is thrown out of a mind for running out of lives.", &CoopConfig::unlimited_lives},
        {"Unlimited PSI Blast and Confusion", "unlimited_ammo", "unlimited_ammo", "/ammo",
         "Everyone's ammo refills by itself.", &CoopConfig::unlimited_ammo},
        {"Original Meat Circus", "original_meat_circus", "original_meat_circus", "/meatcircus",
         "Undoes most of what the 2011 update made easier: less health for Little Oly, faster knives, higher water and the original camera.", &CoopConfig::original_meat_circus},
        {"Fix Known Bugs", "fix_known_bugs", "fix_all", "/fixbugs",
         "Fixes mistakes in the original game.", &CoopConfig::fix_known_bugs},
    }};
    return kOptions;
}

inline SharedOptionValues shared_option_values(const CoopConfig& cfg) {
    SharedOptionValues out{};
    for (std::size_t i = 0; i < kSharedOptionCount; ++i) out[i] = cfg.*shared_options()[i].flag;
    return out;
}

} // namespace psycoop
