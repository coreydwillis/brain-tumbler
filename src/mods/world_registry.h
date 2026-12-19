#pragma once

#include <cctype>
#include <optional>
#include <string>
#include <vector>

namespace psycoop {

struct WorldDefinition {
    std::string code;          // 4-char engine level code (e.g. "MMI1")
    std::string short_alias;   // Primary chat/autocomplete alias (e.g. "milkman")
    std::string display_name;  // Human-readable name (e.g. "Milkman Conspiracy")
    std::vector<std::string> aliases;
};

class WorldRegistry {
public:
    static const std::vector<WorldDefinition>& builtins() {
        static const std::vector<WorldDefinition> kWorlds = {
            {"CAMA", "camp",       "Campgrounds",             {"camp", "campgrounds", "whispering", "hub"}},
            {"CAGP", "gpc",        "GPC & Wilderness",        {"gpc", "wilderness", "lake"}},
            {"CAKC", "cabins",     "Kids' Cabins",            {"cabins", "kidscabins"}},
            {"CABH", "lodge",      "Bunkhouse & Reception",   {"lodge", "bunkhouse", "reception"}},
            {"CASA", "lab",        "Sasha's Underground Lab", {"lab", "underground"}},
            {"BBLT", "braining",   "Basic Braining",          {"braining", "basic", "coach"}},
            {"NIMP", "sasha",      "Sasha's Shooting Gallery",{"sasha", "shooting", "cube"}},
            {"MIFL", "milla",      "Milla's Dance Party",     {"milla", "dance", "party"}},
            {"LOMA", "lungfish",   "Lungfishopolis",          {"lungfish", "lungfishopolis", "linda"}},
            {"MMI1", "milkman",    "Milkman Conspiracy",      {"milkman", "boyd", "neighborhood"}},
            {"THMS", "theater",    "Gloria's Theater",        {"theater", "theatre", "gloria"}},
            {"WWMA", "waterloo",   "Waterloo World",          {"waterloo", "fred", "napoleon"}},
            {"BVES", "velvetopia", "Black Velvetopia",        {"velvetopia", "edgar", "bull"}},
            {"ASGR", "asylum",     "Asylum Grounds",          {"asylum", "thorney", "grounds"}},
            {"ASUP", "tower",      "Asylum Upper Floors",     {"tower", "upper", "loboto"}},
            {"MCTC", "meat",       "Meat Circus",             {"meat", "circus", "meatcircus"}},
        };
        return kWorlds;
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

    static std::string friendly_name(const std::string& code) {
        if (code.empty()) return "Main Menu";
        const std::string up = to_upper_ascii(code);
        if (up == "STMU" || up == "MENU" || up == "INIT") return "Main Menu";
        if (const auto* w = find_by_code(up)) {
            return w->display_name;
        }
        return up;
    }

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
