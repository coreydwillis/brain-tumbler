#pragma once

#include "sync/sync_types.h"
#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <vector>

namespace psycoop {

struct CharacterDefinition {
    CharacterId id = CharacterId::Raz;
    std::string short_name;
    std::string display_name;
    std::string mesh_path;       // Relative Psychonauts .plb path
    bool uses_raz_rig = false;   // True if directly compatible with DartNew skeleton
};

class CharacterRegistry {
public:
    static const std::vector<CharacterDefinition>& builtins() {
        static const std::vector<CharacterDefinition> kBuiltins = {
            {CharacterId::Raz,           "raz",      "Razputin Aquato", "characters/dartnew.plb",          true},
            {CharacterId::Lili,          "lili",     "Lili Zanotto",    "characters/lili.plb",             false},
            {CharacterId::Dogen,         "dogen",    "Dogen Boole",     "characters/dogen.plb",            false},
            {CharacterId::SashaNein,     "sasha",    "Sasha Nein",      "characters/sashanein.plb",        false},
            {CharacterId::MillaVodello,  "milla",    "Milla Vodello",   "characters/millavodello.plb",     false},
            {CharacterId::FordCruller,   "ford",     "Ford Cruller",    "characters/fordcruller.plb",      false},
            {CharacterId::CoachOleander, "oleander", "Coach Oleander",  "characters/coacholeander.plb",    false},
            {CharacterId::BoydCooper,    "boyd",     "Boyd Cooper",     "characters/boydcooper.plb",       false},
        };
        return kBuiltins;
    }

    static std::optional<CharacterDefinition> find_by_short_name(std::string query) {
        std::transform(query.begin(), query.end(), query.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        for (const auto& c : builtins()) {
            if (c.short_name == query) {
                return c;
            }
        }
        return std::nullopt;
    }

    static const CharacterDefinition& find_by_id(CharacterId id) {
        for (const auto& c : builtins()) {
            if (c.id == id) {
                return c;
            }
        }
        return builtins().front(); // Safe fallback to Raz
    }
};

} // namespace psycoop
