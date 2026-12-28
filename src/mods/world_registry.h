#pragma once

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <vector>

namespace psycoop {

enum class WorldCategory : int {
    CampgroundsDay = 0,
    NightAndAsylum = 1,
    MentalWorldsI  = 2,
    MentalWorldsII = 3,
    Velvetopia     = 4,
};

// Where the game puts Raz when a new story begins: the Kids' Cabins, after the opening movie
inline constexpr const char* kStoryStartLevel = "CAKC";

struct WorldDefinition {
    std::string code;          // Engine level code (e.g. "MMI1", "CAMA_NIGHT")
    std::string short_alias;   // Primary chat/autocomplete alias (e.g. "milkman")
    std::string display_name;  // Human-readable name (e.g. "Milkman Conspiracy")
    std::vector<std::string> aliases;
    WorldCategory category = WorldCategory::CampgroundsDay;
};

class WorldRegistry {
public:
    static const char* category_label(WorldCategory cat) {
        switch (cat) {
            case WorldCategory::CampgroundsDay: return "Campgrounds (Day)";
            case WorldCategory::NightAndAsylum: return "Campgrounds (Night) & Asylum";
            case WorldCategory::MentalWorldsI:  return "Mental Worlds I";
            case WorldCategory::MentalWorldsII: return "Mental Worlds II";
            case WorldCategory::Velvetopia:     return "Black Velvetopia";
        }
        return "Worlds";
    }

    static const std::vector<WorldDefinition>& builtins() {
        static const std::vector<WorldDefinition> kWorlds = {
            // Whispering Rock Campgrounds (Day) - 10 levels
            {"CAMA",       "camp",           "Campgrounds",                     {"camp", "campgrounds", "whispering", "hub", "main"}, WorldCategory::CampgroundsDay},
            {"CAGP",       "gpc",            "GPC & Wilderness",                {"gpc", "wilderness", "lake", "geysers"},             WorldCategory::CampgroundsDay},
            {"CAKC",       "cabins",         "Kids' Cabins",                    {"cabins", "kidscabins"},                             WorldCategory::CampgroundsDay},
            {"CABH",       "beach",          "Boathouse & Beach",               {"beach", "boathouse", "dock"},                       WorldCategory::CampgroundsDay},
            {"CARE",       "reception",      "Reception Area",                  {"reception", "parking"},                             WorldCategory::CampgroundsDay},
            {"CALI",       "lodge",          "Main Lodge",                      {"lodge", "mainlodge"},                               WorldCategory::CampgroundsDay},
            {"CABU",       "bunkhouse",      "Bunkhouse",                       {"bunkhouse", "bunk"},                                WorldCategory::CampgroundsDay},
            {"CAJA",       "sanctuary",      "Ford's Sanctuary",                {"sanctuary", "ford", "cruller"},                     WorldCategory::CampgroundsDay},
            {"CASA",       "lab",            "Sasha's Underground Lab",         {"lab", "underground", "sashalab"},                   WorldCategory::CampgroundsDay},
            {"LLLL",       "lair",           "Lair of the Lungfish",            {"lair", "linda", "lungfishlair"},                    WorldCategory::CampgroundsDay},

            // Whispering Rock (Night) & Thorney Towers Asylum - 11 levels
            {"CAMA_NIGHT", "campnight",      "Campgrounds (Night)",             {"campnight", "hubnight"},                            WorldCategory::NightAndAsylum},
            {"CAGP_NIGHT", "gpcnight",       "GPC & Wilderness (Night)",        {"gpcnight", "wildernessnight"},                      WorldCategory::NightAndAsylum},
            {"CAKC_NIGHT", "cabinsnight",    "Kids' Cabins (Night)",            {"cabinsnight"},                                      WorldCategory::NightAndAsylum},
            {"CABH_NIGHT", "beachnight",     "Boathouse & Beach (Night)",       {"beachnight", "boathousenight"},                     WorldCategory::NightAndAsylum},
            {"CARE_NIGHT", "receptionnight", "Reception Area (Night)",          {"receptionnight"},                                   WorldCategory::NightAndAsylum},
            {"CALI_NIGHT", "lodgenight",     "Main Lodge (Night)",              {"lodgenight"},                                       WorldCategory::NightAndAsylum},
            {"ASGR",       "asylum",         "Asylum Grounds",                  {"asylum", "thorney", "grounds"},                     WorldCategory::NightAndAsylum},
            {"ASCO",       "asylumlower",    "Asylum Lower Floors",             {"asylumlower", "courtyard", "lowerfloors"},          WorldCategory::NightAndAsylum},
            {"ASUP",       "tower",          "Asylum Upper Floors",             {"tower", "upper", "asylumupper"},                    WorldCategory::NightAndAsylum},
            {"ASLB",       "loboto",         "Dr. Loboto's Lab",                {"loboto", "lobotolab", "asylumlab"},                 WorldCategory::NightAndAsylum},
            {"ASRU",       "asylumruins",    "Asylum Ruins",                    {"asylumruins", "ruins"},                             WorldCategory::NightAndAsylum},

            // Mental Worlds I - 12 levels
            {"BBA1",       "braining1",      "Basic Braining: Course 1",        {"braining1", "basic1", "obstacle1"},                 WorldCategory::MentalWorldsI},
            {"BBA2",       "braining2",      "Basic Braining: Course 2",        {"braining2", "basic2", "obstacle2"},                 WorldCategory::MentalWorldsI},
            {"BBLT",       "braining",       "Basic Braining",                  {"braining", "basic", "coach"},                       WorldCategory::MentalWorldsI},
            {"SACU",       "sasha",          "Sasha's Shooting Gallery",        {"sasha", "shooting", "cube"},                        WorldCategory::MentalWorldsI},
            {"NIMP",       "tumbler",        "Brain Tumbler: Woods",            {"tumbler", "braintumbler", "woods", "nightmare"},    WorldCategory::MentalWorldsI},
            {"NIBA",       "braintank",      "Brain Tumbler: Brain Tank",       {"braintank", "tank", "tumblerboss"},                 WorldCategory::MentalWorldsI},
            {"MIFL",       "milla",          "Milla's Dance Party",             {"milla", "dance", "lounge"},                         WorldCategory::MentalWorldsI},
            {"MIMM",       "millarace",      "Milla's Dance Party: Race",       {"millarace", "race", "levitation"},                  WorldCategory::MentalWorldsI},
            {"MILL",       "millaparty",     "Milla's Dance Party: Party",      {"millaparty", "party", "dancefloor"},                WorldCategory::MentalWorldsI},
            {"LOMA",       "lungfish",       "Lungfishopolis",                  {"lungfish", "lungfishopolis", "city"},               WorldCategory::MentalWorldsI},
            {"LOCB",       "kochamara",      "Lungfishopolis: Kochamara",       {"kochamara", "lungfishboss"},                        WorldCategory::MentalWorldsI},
            {"MMI1",       "milkman",        "Milkman Conspiracy",              {"milkman", "boyd", "neighborhood"},                  WorldCategory::MentalWorldsI},

            // Mental Worlds II - 8 levels
            {"MMI2",       "depository",     "Milkman: Book Depository",        {"depository", "bookdepository"},                     WorldCategory::MentalWorldsII},
            {"MMDM",       "denmother",      "Milkman: Den Mother",             {"denmother", "milkmanboss"},                         WorldCategory::MentalWorldsII},
            {"THMS",       "theater",        "Gloria's Theater",                {"theater", "theatre", "gloria", "stage"},            WorldCategory::MentalWorldsII},
            {"THCW",       "catwalks",       "Gloria's Theater: Catwalks",      {"catwalks", "backstage"},                            WorldCategory::MentalWorldsII},
            {"THFB",       "phantom",        "Gloria's Theater: Boss",          {"phantom", "theaterboss"},                           WorldCategory::MentalWorldsII},
            {"WWMA",       "waterloo",       "Waterloo World",                  {"waterloo", "fred", "napoleon"},                     WorldCategory::MentalWorldsII},
            {"MCTC",       "meat",           "Meat Circus",                     {"meat", "circus", "meatcircus", "tentcity"},         WorldCategory::MentalWorldsII},
            {"MCBB",       "bigtop",         "Meat Circus: The Big Top",        {"bigtop", "butcher", "finalboss"},                   WorldCategory::MentalWorldsII},

            // Black Velvetopia & Wrestler Arenas - 7 levels
            {"BVES",       "velvetopia",     "Black Velvetopia",                {"velvetopia", "edgar", "bull"},                      WorldCategory::Velvetopia},
            {"BVRB",       "bullrun",        "Velvetopia: Bull Run",            {"bullrun", "streets"},                               WorldCategory::Velvetopia},
            {"BVMA",       "matador",        "Velvetopia: Matador Arena",       {"matador", "elodio"},                                WorldCategory::Velvetopia},
            {"BVWT",       "tiger",          "Velvetopia: El Tiger",            {"tiger", "eltiger"},                                 WorldCategory::Velvetopia},
            {"BVWE",       "eagle",          "Velvetopia: El Eagle",            {"eagle", "eleagle"},                                 WorldCategory::Velvetopia},
            {"BVWD",       "dragon",         "Velvetopia: El Dragon",           {"dragon", "eldragon"},                               WorldCategory::Velvetopia},
            {"BVWC",       "cobra",          "Velvetopia: El Cobra",            {"cobra", "elcobra"},                                 WorldCategory::Velvetopia},
        };
        return kWorlds;
    }

    static std::vector<const WorldDefinition*> list_by_category(WorldCategory cat) {
        std::vector<const WorldDefinition*> out;
        for (const auto& w : builtins()) {
            if (w.category == cat) out.push_back(&w);
        }
        return out;
    }

    static std::string to_lower_ascii(const std::string& s) {
        std::string out;
        out.reserve(s.size());
        for (unsigned char c : s) {
            out.push_back(static_cast<char>(std::tolower(c)));
        }
        return out;
    }

    static std::string to_upper_ascii(const std::string& s) {
        std::string out;
        out.reserve(s.size());
        for (unsigned char c : s) {
            out.push_back(static_cast<char>(std::toupper(c)));
        }
        return out;
    }

    static const WorldDefinition* find_by_code(const std::string& code) {
        const std::string up = to_upper_ascii(code);
        for (const auto& w : builtins()) {
            if (w.code == up) return &w;
        }
        return nullptr;
    }

    // Resolves friendly names/aliases ("milkman", "velvetopia", "camp") OR valid raw level codes ("MMI1", "CALE").
    static std::optional<std::string> resolve_level_code(const std::string& raw_input) {
        std::string clean;
        for (unsigned char c : raw_input) {
            if (!std::isspace(c)) clean.push_back(static_cast<char>(c));
        }
        if (clean.empty() || clean.size() > 24) return std::nullopt;
        const std::string low = to_lower_ascii(clean);
        const std::string up = to_upper_ascii(clean);

        // 1. Exact code or alias match
        for (const auto& w : builtins()) {
            if (w.code == up || w.short_alias == low) return w.code;
            for (const auto& a : w.aliases) {
                if (a == low) return w.code;
            }
        }
        // 2. Unique prefix match on primary alias or display name
        const WorldDefinition* prefix_hit = nullptr;
        int hits = 0;
        for (const auto& w : builtins()) {
            if (w.short_alias.rfind(low, 0) == 0 || to_lower_ascii(w.display_name).rfind(low, 0) == 0) {
                prefix_hit = &w;
                ++hits;
            }
        }
        if (hits == 1 && prefix_hit) {
            return prefix_hit->code;
        }
        if (hits > 1) {
            return std::nullopt;
        }
        // 3. Fallback: accept any safe 4-character alphanumeric Psychonauts engine level code (e.g. CALE, LOBA, ASCO)
        if (up.size() == 4) {
            bool all_alnum = true;
            for (unsigned char c : up) {
                if (!std::isalnum(c)) {
                    all_alnum = false;
                    break;
                }
            }
            if (all_alnum) return up;
        }
        return std::nullopt;
    }

    // Whether this can be a level of Psychonauts, by its name: four capitals or digits that start with a
    // letter, such as CAMA or MMI1, and _NIGHT for a camp map by night. The game has more of them than builtins().
    static bool is_level(const std::string& name) {
        const std::string code = to_upper_ascii(name);
        const std::string base = base_code(code);
        if (code != base && code != base + "_NIGHT") return false;
        return base.size() == 4 && base[0] >= 'A' && base[0] <= 'Z' &&
               std::all_of(base.begin(), base.end(), [](char c) { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); });
    }

    static std::string friendly_name(const std::string& code) {
        if (code.empty()) return "Main Menu";
        const std::string up = to_upper_ascii(code);
        if (up == "STMU" || up == "MENU" || up == "INIT") return "Main Menu";
        if (const auto* w = find_by_code(up)) {
            return w->display_name;
        }
        return up;
    }

    // "CAMA" for "CAMA_NIGHT": a camp map by night is the same map
    static std::string base_code(const std::string& code) { return code.substr(0, code.find("_NIGHT")); }
    static bool same_map(const std::string& a, const std::string& b) { return base_code(a) == base_code(b); }

    static std::string short_label(const std::string& code) {
        if (code.empty()) return "MENU";
        const std::string up = to_upper_ascii(code);
        if (up == "STMU" || up == "MENU" || up == "INIT") return "MENU";
        if (const auto* w = find_by_code(up)) {
            return w->display_name + " (" + w->code + ")";
        }
        return up;
    }
};

} // namespace psycoop
