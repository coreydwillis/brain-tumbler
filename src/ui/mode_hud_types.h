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

struct ModeHudPanel {
    bool visible = false;
    ModeHudAccent accent = ModeHudAccent::Lime;
    std::string title;
    std::string subtitle;
    std::string role_banner;
    std::string center_alert;
    std::vector<std::string> scoreboard_lines;

    bool operator==(const ModeHudPanel& o) const {
        return visible == o.visible && accent == o.accent && title == o.title &&
               subtitle == o.subtitle && role_banner == o.role_banner &&
               center_alert == o.center_alert && scoreboard_lines == o.scoreboard_lines;
    }
    bool operator!=(const ModeHudPanel& o) const { return !(*this == o); }
};

} // namespace psycoop
