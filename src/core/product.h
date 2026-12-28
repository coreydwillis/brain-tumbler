#pragma once

#include <string_view>

// What makes this Brain Tumbler ours. scripts/sync_product.py writes these from
// brain-tumbler/platforms/shared/product.json, so change them there.
// See "Making Your Own Version" in CONTRIBUTING.md.

// The PsyNet server used unless the player picks another. A macro, so it can be part of other text.
#define PSYNET_DEFAULT_SERVER "2.31.227.157:27779"

namespace psycoop {

// The ID that PsyNet servers keep rooms apart by
inline constexpr std::string_view kGameId = "psychonauts";
// The Discord application that shows as "Playing Brain Tumbler". Its ID is public, not a secret.
inline constexpr const char* kDiscordAppId = "1584431679290875946";

} // namespace psycoop
