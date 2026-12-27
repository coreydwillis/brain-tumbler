#include "net/public_listing.h"

#include "core/product.h"

#include <cstdlib>

// The Release workflow makes this file with scripts/mark_official.py. It's never in the repository.
#if __has_include("official_build.h")
#include "official_build.h"
#endif

namespace psycoop {

PublicListing& public_listing_rules() {
    static PublicListing rules = [] {
        PublicListing r;
        r.game = kGameId;
#if defined(BRAIN_TUMBLER_OFFICIAL)
        r.official = true;
#endif
#if defined(BRAIN_TUMBLER_RELEASE_KEY)
        r.key = psynet::read_release_key(BRAIN_TUMBLER_RELEASE_KEY);
#endif
        const char* wanted = std::getenv("BRAIN_TUMBLER_LIST_TEST_BUILD");
        r.wanted_anyway = wanted && std::string_view(wanted) == "1";
        return r;
    }();
    return rules;
}

} // namespace psycoop
