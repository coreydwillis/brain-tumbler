#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace psycoop {

enum class ModeHudAccent : std::uint8_t {
    Lime = 0, // Co-op Campaign / default psychic green
    Red  = 1, // Seeker / IT (danger / active hunter)
    Cyan = 2, // Hider / Safe survivor
    Gold = 3, // Figment Hunt / Round Over / Winner
};

struct RadarBlip {
    float rel_x = 0.0f;     // Normalized [-1, 1] right of local facing
    float rel_y = 0.0f;     // Normalized [-1, 1] ahead of local facing (positive = forward)
    float dist_meters = 0.0f;
    float r = 0.45f;
    float g = 0.95f;
    float b = 0.55f;
    bool is_ping = false;   // Golden waypoint beacon
    bool is_seeker = false; // Pulsing red Seeker / IT blip
    bool is_player = false; // Another player, shown by its icon alone
    std::string label;

    bool operator==(const RadarBlip& o) const {
        return label == o.label && is_player == o.is_player && is_ping == o.is_ping && is_seeker == o.is_seeker &&
               static_cast<int>(rel_x * 20.0f) == static_cast<int>(o.rel_x * 20.0f) &&
               static_cast<int>(rel_y * 20.0f) == static_cast<int>(o.rel_y * 20.0f) &&
               static_cast<int>(r * 255.0f) == static_cast<int>(o.r * 255.0f) &&
               static_cast<int>(g * 255.0f) == static_cast<int>(o.g * 255.0f) &&
               static_cast<int>(b * 255.0f) == static_cast<int>(o.b * 255.0f);
    }
};

struct ModeHudPanel {
    bool visible = false;
    ModeHudAccent accent = ModeHudAccent::Lime;
    std::string title;
    std::string subtitle;
    std::string role_banner;
    std::string center_alert;
    float progress_fraction = -1.0f; // [0, 1] when active; < 0 hides progress bar
    std::string progress_label;
    int local_rank_index = -1;       // Index into scoreboard_lines for local player highlight
    std::vector<std::string> scoreboard_lines;
    std::string hotkey_strip;
    bool show_radar = false;
    bool photo_mode = false;
    int crosshair = 0;               // in first person: 1 is on nothing, 2 is on something to use
    float crosshair_fill = 0.0f;     // how far along using it is, 0 to 1
    float radar_heading_x = 0.0f, radar_heading_y = 1.0f; // body direction in radar space
    std::string radar_footer;
    std::vector<RadarBlip> radar_blips;

    bool operator==(const ModeHudPanel& o) const {
        return visible == o.visible && accent == o.accent && title == o.title &&
               subtitle == o.subtitle && role_banner == o.role_banner &&
               center_alert == o.center_alert &&
               static_cast<int>(progress_fraction * 100.0f) == static_cast<int>(o.progress_fraction * 100.0f) &&
               progress_label == o.progress_label &&
               local_rank_index == o.local_rank_index &&
               scoreboard_lines == o.scoreboard_lines &&
               hotkey_strip == o.hotkey_strip &&
               show_radar == o.show_radar && photo_mode == o.photo_mode &&
               static_cast<int>(radar_heading_x * 20) == static_cast<int>(o.radar_heading_x * 20) &&
               static_cast<int>(radar_heading_y * 20) == static_cast<int>(o.radar_heading_y * 20) &&
               radar_footer == o.radar_footer && crosshair == o.crosshair &&
               static_cast<int>(crosshair_fill * 20.0f) == static_cast<int>(o.crosshair_fill * 20.0f) &&
               radar_blips == o.radar_blips;
    }
    bool operator!=(const ModeHudPanel& o) const { return !(*this == o); }
};

struct ChatOverlayState {
    bool open = false;
    bool mask_input = false;
    std::string prompt_title;
    std::string input_text;
    std::string ghost_suffix;
    std::string hint_line;
    std::vector<std::string> autocomplete_matches;
    int autocomplete_index = -1;
    std::vector<std::string> recent_lines;

    bool operator==(const ChatOverlayState& o) const {
        return open == o.open && mask_input == o.mask_input && prompt_title == o.prompt_title &&
               input_text == o.input_text && ghost_suffix == o.ghost_suffix &&
               hint_line == o.hint_line && autocomplete_matches == o.autocomplete_matches &&
               autocomplete_index == o.autocomplete_index && recent_lines == o.recent_lines;
    }
    bool operator!=(const ChatOverlayState& o) const { return !(*this == o); }
};

struct EmoteWheelOverlayState {
    bool open = false;
    int selected_index = 0;
    std::string character_name;
    std::string footer_hint;
    std::vector<std::string> labels;
    std::vector<std::string> subtitles;

    bool operator==(const EmoteWheelOverlayState& o) const {
        return open == o.open && selected_index == o.selected_index &&
               character_name == o.character_name && footer_hint == o.footer_hint &&
               labels == o.labels && subtitles == o.subtitles;
    }
    bool operator!=(const EmoteWheelOverlayState& o) const { return !(*this == o); }
};

// A menu row as both overlays draw it: its text, and the state shown in a pill at the right.
// "Friendly Fire: ON" becomes "Friendly Fire" with an ON pill, so the state isn't written twice.
struct QuickMenuRow {
    enum class Tone { None, On, OnRisky, Off, Ready, Locked, Active };
    std::string text;
    std::string tag;
    Tone tone = Tone::None;
};

inline QuickMenuRow quick_menu_row(const std::string& label) {
    struct Mark {
        const char* text;
        const char* tag;
        QuickMenuRow::Tone tone;
    };
    static constexpr Mark kMarks[] = {
        {": LOCKED", "LOCKED", QuickMenuRow::Tone::Locked}, {": READY", "READY", QuickMenuRow::Tone::Ready},
        {"(ACTIVE)", "ACTIVE", QuickMenuRow::Tone::Active}, {": ON", "ON", QuickMenuRow::Tone::On},
        {"Free-Roam ON", "ON", QuickMenuRow::Tone::On},     {": OFF", "OFF", QuickMenuRow::Tone::Off},
    };
    QuickMenuRow row;
    row.text = label;
    for (const Mark& m : kMarks) {
        std::size_t at = label.find(m.text);
        if (at == std::string::npos) continue;
        const std::string mark = m.text;
        const std::string rest = label.substr(at + mark.size());
        if (!rest.empty() && rest[0] >= 'A' && rest[0] <= 'Z') continue; // ": ONLINE" isn't ON
        row.tag = m.tag;
        row.tone = m.tone;
        const bool risky = label.find("Friendly Fire") != std::string::npos || label.find("One-Hit KO") != std::string::npos;
        if (risky && row.tone == QuickMenuRow::Tone::On) row.tone = QuickMenuRow::Tone::OnRisky;
        // Only a state on its own can go, at the end or before a note: "Friendly Fire: OFF (Safe)"
        if (mark[0] == 'F') at += 9; // "Free-Roam" itself stays
        if (rest.empty() || rest.rfind(" (", 0) == 0) {
            row.text = label.substr(0, at);
            while (!row.text.empty() && row.text.back() == ' ') row.text.pop_back();
            row.text += rest;
        }
        break;
    }
    return row;
}

// A badge that only says ON or OFF is drawn as the same pill a label's own state gets
inline bool is_state_badge(const std::string& badge) { return badge == "ON" || badge == "OFF"; }

struct QuickMenuOverlayState {
    bool open = false;
    std::string title;
    std::string subtitle;
    std::string footer_hint;
    int selected_index = 0;
    bool show_row_numbers = true;
    std::vector<std::string> items;
    std::vector<std::string> shortcuts;
    // The title drawn above a row that starts a new group, or "-" for just a line. Empty otherwise.
    std::vector<std::string> section_breaks;
    // Draws the menu at the left edge without darkening the screen, so the 3D character the game
    // shows in the middle stays in view beside it. Used by Choose a Character.
    bool dock_left = false;
    // A card to read while playing, such as the rules pop-up. It's only as wide as its text needs.
    bool notice = false;
    // The pages Left and Right move between, drawn as a row of tabs under the title
    std::vector<std::string> tabs;
    int tab_index = 0;
    // Keeps the panel's width and top edge the same on every page and row, so it doesn't jump around
    bool steady = false;
    EmoteWheelOverlayState emote_wheel;

    // How many group titles the menu shows
    int section_titles() const {
        int n = 0;
        for (std::size_t i = 0; i < section_breaks.size() && i < items.size(); ++i) n += section_breaks[i].size() > 1 ? 1 : 0;
        return n;
    }

    // How many groups have another one above them, so there's a gap between the two
    int section_gaps() const {
        int n = 0;
        for (std::size_t i = 1; i < section_breaks.size() && i < items.size(); ++i) n += section_breaks[i].empty() ? 0 : 1;
        return n;
    }

    // In a notice, how many sentences have another above them. A sentence's later lines start with two spaces.
    int notice_gaps() const {
        int n = 0;
        for (std::size_t i = 1; notice && i < items.size(); ++i) n += items[i].rfind("  ", 0) == 0 ? 0 : 1;
        return n;
    }

    bool operator==(const QuickMenuOverlayState& o) const {
        return open == o.open && title == o.title && subtitle == o.subtitle &&
               footer_hint == o.footer_hint &&
               selected_index == o.selected_index && show_row_numbers == o.show_row_numbers &&
               items == o.items && shortcuts == o.shortcuts &&
               section_breaks == o.section_breaks && dock_left == o.dock_left && notice == o.notice &&
               tabs == o.tabs && tab_index == o.tab_index && steady == o.steady &&
               emote_wheel == o.emote_wheel;
    }
    bool operator!=(const QuickMenuOverlayState& o) const { return !(*this == o); }
};

} // namespace psycoop
