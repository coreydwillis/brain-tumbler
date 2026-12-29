#pragma once

// A hosting setup as a JSON file: the game mode, the room and every rule. The in-game Host menu, the
// launcher's Hosting tab and dedicated servers all read this one format. See docs/hosting-setups.md.
//
// A file can come from anyone, so nothing in it is trusted: it's checked against the same list of rules
// the menu shows, and a setting that isn't a real one is left out.

#include "core/config.h"
#include "core/menu_settings.h"
#include "mods/gamemode_manager.h"
#include "mods/world_registry.h"
#include "ui/menu_rules.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace psycoop {

inline constexpr const char* kHostingFormat = "brain-tumbler-hosting";
inline constexpr int kHostingVersion = 1;
inline constexpr std::size_t kMaxHostingFile = 64 * 1024;

struct JsonValue {
    enum class Type { Null, Bool, Number, Text, Object, List };
    Type type = Type::Null;
    bool on = false;
    double number = 0.0;
    std::string text;
    std::vector<std::pair<std::string, JsonValue>> members; // of an object

    const JsonValue* find(const std::string& key) const {
        for (const auto& [name, value] : members) {
            if (name == key) return &value;
        }
        return nullptr;
    }
};

// Reads strict JSON. What's inside a list is checked but not kept, because no setting is one.
class JsonReader {
public:
    static bool read(const std::string& text, JsonValue& out) {
        JsonReader r(text);
        if (text.rfind("\xEF\xBB\xBF", 0) == 0) r.at_ = 3; // Notepad may add this
        if (!r.value(out, 0)) return false;
        r.space();
        return r.at_ == text.size();
    }

private:
    static constexpr int kMaxDepth = 8;
    explicit JsonReader(const std::string& text) : text_(text) {}

    char peek() const { return at_ < text_.size() ? text_[at_] : '\0'; }
    bool take(char c) {
        if (peek() != c || at_ >= text_.size()) return false;
        ++at_;
        return true;
    }
    bool word(const char* w) {
        const std::string want(w);
        if (text_.compare(at_, want.size(), want) != 0) return false;
        at_ += want.size();
        return true;
    }
    void space() {
        while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\t' || text_[at_] == '\r' || text_[at_] == '\n')) ++at_;
    }

    bool value(JsonValue& out, int depth) {
        if (depth > kMaxDepth) return false;
        space();
        const char c = peek();
        if (c == '{') return object(out, depth);
        if (c == '[') return list(out, depth);
        if (c == '"') {
            out.type = JsonValue::Type::Text;
            return string(out.text);
        }
        if (c == 't' || c == 'f') {
            out.type = JsonValue::Type::Bool;
            out.on = c == 't';
            return word(out.on ? "true" : "false");
        }
        if (c == 'n') return word("null");
        return number(out);
    }

    bool object(JsonValue& out, int depth) {
        out.type = JsonValue::Type::Object;
        take('{');
        space();
        if (take('}')) return true;
        do {
            space();
            std::pair<std::string, JsonValue> member;
            if (!string(member.first)) return false;
            space();
            if (!take(':') || !value(member.second, depth + 1)) return false;
            // The last one counts when a name is there twice, as in the launchers
            const auto same = std::find_if(out.members.begin(), out.members.end(), [&](const auto& m) { return m.first == member.first; });
            if (same != out.members.end()) {
                same->second = std::move(member.second);
            } else {
                out.members.push_back(std::move(member));
            }
            space();
        } while (take(','));
        return take('}');
    }

    bool list(JsonValue& out, int depth) {
        out.type = JsonValue::Type::List;
        take('[');
        space();
        if (take(']')) return true;
        do {
            JsonValue ignored;
            if (!value(ignored, depth + 1)) return false;
            space();
        } while (take(','));
        return take(']');
    }

    bool number(JsonValue& out) {
        const std::size_t start = at_;
        const auto digits = [&] {
            const std::size_t first = at_;
            while (peek() >= '0' && peek() <= '9') ++at_;
            return at_ > first;
        };
        take('-');
        if (!digits()) return false;
        if (take('.') && !digits()) return false;
        if (peek() == 'e' || peek() == 'E') {
            ++at_;
            if (!take('+')) take('-');
            if (!digits()) return false;
        }
        out.type = JsonValue::Type::Number;
        out.number = std::strtod(text_.substr(start, at_ - start).c_str(), nullptr);
        return std::isfinite(out.number);
    }

    bool hex4(std::uint32_t& out) {
        out = 0;
        for (int i = 0; i < 4; ++i, ++at_) {
            const char c = peek();
            const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (digit < 0) return false;
            out = out * 16 + static_cast<std::uint32_t>(digit);
        }
        return true;
    }

    static void add_utf8(std::string& out, std::uint32_t c) {
        if (c < 0x80) {
            out.push_back(static_cast<char>(c));
        } else if (c < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (c >> 6)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else if (c < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (c >> 12)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (c >> 18)));
            out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        }
    }

    bool string(std::string& out) {
        if (!take('"')) return false;
        while (at_ < text_.size()) {
            const char c = text_[at_++];
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20) return false;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            const char e = peek();
            ++at_;
            switch (e) {
            case '"': case '\\': case '/': out.push_back(e); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                std::uint32_t code = 0;
                if (!hex4(code)) return false;
                if (code >= 0xD800 && code < 0xDC00) {
                    std::uint32_t low = 0;
                    if (!take('\\') || !take('u') || !hex4(low) || low < 0xDC00 || low > 0xDFFF) return false;
                    code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                } else if (code >= 0xDC00 && code < 0xE000) {
                    return false;
                }
                add_utf8(out, code);
                break;
            }
            default: return false;
            }
        }
        return false;
    }

    const std::string& text_;
    std::size_t at_ = 0;
};

inline std::string json_text(const std::string& raw) {
    std::string out = "\"";
    for (const char c : raw) {
        if (c == '"' || c == '\\') out.push_back('\\');
        if (static_cast<unsigned char>(c) < 0x20) {
            char code[8];
            std::snprintf(code, sizeof(code), "\\u%04x", static_cast<unsigned>(c));
            out += code;
        } else {
            out.push_back(c);
        }
    }
    return out + "\"";
}

// Free-Roam Hangout is peaceful unless the host says otherwise. The other modes aren't.
inline void set_peaceful(CoopConfig& cfg, bool peaceful) {
    cfg.enemies_attack = !peaceful;
    cfg.attack_passive_animals = !peaceful;
    cfg.peaceful_aggressive_animals = peaceful;
}

// Every rule back to normal for this mode
inline void reset_rules(CoopConfig& cfg, const std::string& mode_id) {
    const CoopConfig normal;
    for (const auto& r : menu_rules()) {
        if (r.flag) cfg.*r.flag = normal.*r.flag;
        else if (r.number) cfg.*r.number = normal.*r.number;
        else if (r.text) cfg.*r.text = normal.*r.text;
    }
    cfg.mode_settings.clear();
    cfg.attack_passive_animals_set = cfg.peaceful_aggressive_animals_set = false;
    const GameMode mode = GameModeManager::mode_from_name(mode_id).value_or(GameMode::Custom);
    set_peaceful(cfg, mode == GameMode::FreeRoam);
    if (mode != GameMode::Coop) {
        cfg.attack_passive_animals = false;
        cfg.peaceful_aggressive_animals = true;
    }
}

struct RuleRange {
    double min = 0.0;
    double max = 0.0;
};

inline RuleRange rule_range(const MenuRule& r) {
    for (const auto& l : number_limits()) {
        if (r.number == l.field) return {static_cast<double>(l.min), static_cast<double>(l.max)};
    }
    for (const auto& def : GameModeManager::mode_settings()) {
        if (r.setting && std::string(def.key) == r.setting) return {def.min, def.max};
    }
    return {};
}

// Whether a rule is on or off. Some modes keep theirs as a number, 0 or 1.
inline bool is_switch(const MenuRule& r) { return r.flag || (r.setting && r.choices.size() == 2 && r.choices[0].second == "OFF"); }

inline std::string rule_json(const MenuRule& r, const CoopConfig& cfg) {
    const std::string value = rule_value(r, cfg);
    return is_switch(r) ? (value == "0" ? "false" : "true") : r.text ? json_text(value) : value;
}

// Sets a rule from a file. It can be any number the rule allows, not only the menu's steps.
inline bool set_rule_json(const MenuRule& r, CoopConfig& cfg, const JsonValue& v) {
    if (is_switch(r)) {
        if (v.type != JsonValue::Type::Bool) return false;
        if (r.flag) cfg.*r.flag = v.on;
        else cfg.mode_settings[r.setting] = v.on ? 1.0f : 0.0f;
        return true;
    }
    if (r.text) return v.type == JsonValue::Type::Text && set_rule(r, cfg, v.text);
    const RuleRange range = rule_range(r);
    if (v.type != JsonValue::Type::Number || v.number < range.min || v.number > range.max) return false;
    if (r.number) {
        if (v.number != std::floor(v.number)) return false;
        cfg.*r.number = static_cast<int>(v.number);
    } else {
        cfg.mode_settings[r.setting] = static_cast<float>(v.number);
    }
    return true;
}

struct HostingResult {
    std::string error;                // why nothing was used. Empty when it worked
    std::vector<std::string> skipped; // settings that aren't real ones, or have a value they can't have

    std::string note() const { // what to tell the host about `skipped`
        if (skipped.empty()) return {};
        return "Left out " + std::to_string(skipped.size()) + " of the setup's settings: " + skipped[0] +
               (skipped.size() > 1 ? " and more." : ".");
    }
};

// Who can join, as files name it
inline const char* hosting_who(const CoopConfig& cfg) {
    return !cfg.play_online ? "network" : cfg.public_listing ? "anyone" : "friends";
}

// Puts a hosting setup into `cfg`. A rule the file leaves out goes back to normal, and anything else it
// leaves out stays as it was. When it fails, `cfg` isn't changed.
inline HostingResult read_hosting(const std::string& text, CoopConfig& cfg) {
    HostingResult out;
    JsonValue doc;
    if (text.size() > kMaxHostingFile || !JsonReader::read(text, doc) || doc.type != JsonValue::Type::Object) {
        out.error = "The hosting setup isn't a JSON file.";
        return out;
    }
    const JsonValue* format = doc.find("format");
    if (!format || format->type != JsonValue::Type::Text || format->text != kHostingFormat) {
        out.error = "The file isn't a hosting setup.";
        return out;
    }
    const JsonValue* version = doc.find("version");
    if (!version || version->type != JsonValue::Type::Number || version->number < 1) {
        out.error = "The hosting setup has no version.";
        return out;
    }
    if (version->number > kHostingVersion) {
        out.error = "The hosting setup is from a newer version. Update to use it.";
        return out;
    }

    using Type = JsonValue::Type;
    const auto skip = [&](const std::string& key) { out.skipped.push_back(clean_menu_text(key, 48)); };
    if (const JsonValue* mode = doc.find("game_mode")) {
        const auto known = mode->type == Type::Text ? GameModeManager::mode_from_name(mode->text) : std::nullopt;
        const bool from_mod = mode->text.rfind("mod_", 0) == 0 && mode->text.size() <= 48 &&
                              std::all_of(mode->text.begin(), mode->text.end(), [](unsigned char c) {
                                  return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
                              });
        if (known && static_cast<std::size_t>(*known) < GameModeManager::builtin_modes().size()) {
            cfg.gamemode = GameModeManager::builtin_modes()[static_cast<std::size_t>(*known)].id;
        } else if (from_mod) {
            cfg.gamemode = mode->text;
        } else {
            skip("game_mode");
        }
    }
    reset_rules(cfg, cfg.gamemode);
    for (const auto& [key, v] : doc.members) {
        bool ok = true;
        if (key == "format" || key == "version" || key == "game_mode") continue;
        if (key == "start_level") {
            const auto& worlds = WorldRegistry::builtins();
            ok = v.type == Type::Text && std::any_of(worlds.begin(), worlds.end(), [&](const auto& w) { return w.code == v.text; });
            if (ok) cfg.start_level = v.text;
        } else if (key == "story_cutscenes") {
            ok = v.type == Type::Bool;
            if (ok) cfg.keep_cutscenes = v.on;
        } else if (key == "room_name") {
            ok = v.type == Type::Text && v.text.size() <= 48 && clean_menu_text(v.text, 48) == trim_copy(v.text);
            if (ok) cfg.server_name = trim_copy(v.text);
        } else if (key == "who_can_join") {
            ok = v.type == Type::Text && (v.text == "anyone" || v.text == "friends" || v.text == "network");
            if (ok) {
                cfg.play_online = v.text != "network";
                cfg.public_listing = v.text != "friends";
            }
        } else if (key == "room_code") {
            ok = v.type == Type::Text && server_room_code(v.text) == v.text && (v.text.empty() || v.text.size() >= 4);
            if (ok) cfg.room_code = v.text;
        } else if (key == "password") {
            ok = v.type == Type::Text && v.text.size() <= 64 &&
                 std::none_of(v.text.begin(), v.text.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f; });
            if (ok) cfg.lobby_password = v.text;
        } else if (key == "invites_include_password") {
            ok = v.type == Type::Bool;
            if (ok) cfg.invite_password = v.on;
        } else if (key == "port") {
            ok = v.type == Type::Number && v.number >= 1024 && v.number <= 65535 && v.number == std::floor(v.number);
            if (ok) cfg.port = static_cast<std::uint16_t>(v.number);
        } else if (key == "rules") {
            ok = v.type == Type::Object;
            for (const auto& [name, value] : v.members) {
                const auto& all = menu_rules();
                const auto rule = std::find_if(all.begin(), all.end(), [&, n = name](const MenuRule& r) { return n == r.key; });
                if (rule == all.end() || !set_rule_json(*rule, cfg, value)) skip(name);
            }
        } else {
            ok = false;
        }
        if (!ok) skip(key);
    }
    return out;
}

inline HostingResult read_hosting_file(const std::filesystem::path& path, CoopConfig& cfg) {
    HostingResult out;
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        out.error = "Couldn't open the hosting setup.";
        return out;
    }
    std::string text(kMaxHostingFile + 1, '\0');
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<std::size_t>(in.gcount()));
    return read_hosting(text, cfg);
}

// A hosting setup with every rule. The password is never in it.
inline std::string write_hosting(const CoopConfig& cfg) {
    const auto flag = [](bool on) { return std::string(on ? "true" : "false"); };
    std::string out = "{\n";
    const auto add = [&](const char* key, const std::string& value) { out += std::string("  \"") + key + "\": " + value + ",\n"; };
    add("format", json_text(kHostingFormat));
    add("version", std::to_string(kHostingVersion));
    add("game_mode", json_text(cfg.gamemode));
    add("start_level", json_text(cfg.start_level));
    add("story_cutscenes", flag(cfg.keep_cutscenes));
    add("room_name", json_text(cfg.server_name));
    add("who_can_join", json_text(hosting_who(cfg)));
    add("room_code", json_text(cfg.room_code));
    add("invites_include_password", flag(cfg.invite_password));
    add("port", std::to_string(cfg.port));
    out += "  \"rules\": {";
    bool first = true;
    for (const auto& r : menu_rules()) {
        out += std::string(first ? "" : ",") + "\n    \"" + r.key + "\": " + rule_json(r, cfg);
        first = false;
    }
    return out + "\n  }\n}\n";
}

inline bool write_hosting_file(const std::string& path, const CoopConfig& cfg) {
    if (path.empty()) return false;
    std::error_code ec;
    const std::filesystem::path p(path);
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc | std::ios::binary);
        out << write_hosting(cfg);
        if (!out.good()) return false;
    }
    std::filesystem::rename(tmp, p, ec);
    if (ec) {
        // Some Windows runtimes won't rename over an existing file
        std::error_code ignored;
        std::filesystem::remove(p, ignored);
        ec.clear();
        std::filesystem::rename(tmp, p, ec);
    }
    if (ec) std::filesystem::remove(tmp, ec);
    return std::filesystem::exists(p, ec);
}

// brain-tumbler.ini and the starter's settings, with the hosting setup of a dedicated server on top. In menu
// mode BrainMenu reads the setup itself.
inline CoopConfig load_game_config(const std::string& ini_path = "brain-tumbler.ini") {
    CoopConfig cfg = load_coop_config(ini_path);
    if (cfg.mode != "host" || cfg.hosting_file.empty()) return cfg;
    cfg.play_online = !cfg.relay_host.empty(); // unless the setup says otherwise
    const std::string room_code = cfg.room_code;
    const std::string room_name = cfg.server_name;
    const HostingResult result = read_hosting_file(cfg.hosting_file, cfg);
    cfg.hosting_error = result.error;
    cfg.hosting_note = result.note();
    if (cfg.room_code.empty()) cfg.room_code = room_code; // the server keeps its own code and name
    if (cfg.server_name.empty()) cfg.server_name = room_name;
    if (!cfg.play_online) {
        cfg.relay_host.clear();
        cfg.room_code.clear();
    }
    return cfg;
}

// The list the launcher builds its Hosting tab from, so it never has a copy of its own:
// brain-tumbler/brain_tumbler/core/hosting-options.json. Made by test_hosting_file --write.
inline std::string write_hosting_options() {
    std::string out = "{\n  \"modes\": [";
    const auto item = [&](bool& first) {
        out += first ? "\n    " : ",\n    ";
        first = false;
    };
    bool first = true;
    const auto& modes = GameModeManager::builtin_modes();
    for (std::size_t row = 0; row < modes.size(); ++row) {
        const auto& m = modes[GameModeManager::mode_at_row(row)];
        item(first);
        out += "{\"id\": " + json_text(m.id) + ", \"name\": " + json_text(m.name) + ", \"help\": " + json_text(m.blurb) + "}";
    }
    out += "\n  ],\n  \"worlds\": [";
    first = true;
    for (const auto& w : WorldRegistry::builtins()) {
        item(first);
        out += "{\"id\": " + json_text(w.code) + ", \"name\": " + json_text(w.display_name) + ", \"group\": " +
               json_text(WorldRegistry::category_label(w.category)) + "}";
    }
    out += "\n  ],\n  \"rules\": [";
    first = true;
    CoopConfig normal;
    reset_rules(normal, "coop");
    CoopConfig hangout;
    reset_rules(hangout, "freeroam");
    CoopConfig party;
    reset_rules(party, "hide_and_seek");
    const auto title = [](std::string group) { // "SPEED AND SIZE" as "Speed and Size"
        for (std::size_t i = 1; i < group.size(); ++i) {
            if (group[i - 1] != ' ' || group.compare(i, 4, "AND ") == 0) group[i] = static_cast<char>(group[i] + (group[i] >= 'A' && group[i] <= 'Z' ? 32 : 0));
        }
        return group;
    };
    for (const auto& r : menu_rules()) {
        item(first);
        out += "{\"key\": " + json_text(r.key) + ", \"label\": " + json_text(r.label) + ", \"group\": " + json_text(title(rule_group(r))) +
               ", \"help\": " + json_text(rule_help(r)) + ", \"type\": \"" +
               (is_switch(r) ? "switch" : r.text ? "text" : "number") + "\", \"normal\": " + rule_json(r, normal);
        if (rule_json(r, party) != rule_json(r, normal)) out += ", \"normal_in_non_coop\": " + rule_json(r, party);
        if (rule_json(r, hangout) != rule_json(r, normal)) out += ", \"normal_in_freeroam\": " + rule_json(r, hangout);
        if (!is_switch(r) && !r.text) {
            const RuleRange range = rule_range(r);
            out += ", \"min\": " + mode_setting_text(static_cast<float>(range.min)) + ", \"max\": " +
                   mode_setting_text(static_cast<float>(range.max));
            if (r.number) out += ", \"whole\": true";
        }
        if (!is_switch(r)) {
            out += ", \"choices\": [";
            for (std::size_t i = 0; i < r.choices.size(); ++i) {
                const auto& [value, name] = r.choices[i];
                out += std::string(i ? ", " : "") + "[" + (r.text ? json_text(value) : value) + ", " + json_text(name) + "]";
            }
            out += "]";
        }
        if (!r.modes.empty()) {
            out += ", \"modes\": [";
            for (std::size_t i = 0; i < r.modes.size(); ++i) out += std::string(i ? ", " : "") + json_text(r.modes[i]);
            out += "]";
        }
        out += "}";
    }
    return out + "\n  ]\n}\n";
}

} // namespace psycoop
