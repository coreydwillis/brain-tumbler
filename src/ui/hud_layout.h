#pragma once

#include "ui/mode_hud_types.h"

#include <string>

namespace psycoop {

// Where both overlays (gl_hud_overlay.h and win32_hud_overlay.h) put the radar, and what they keep clear.
// Sizes are in layout pixels, see ui_scale.h. The game places its own display on a 640x480 grid and
// stretches it over the whole screen, so what it covers is the same share of any screen, wide or not.

// The width at the right of the screen's bottom edge that the game's ability icons need.
// Measured at 0.195 of the width in a picture of the game.
template <typename T>
T ability_icons_width(T screen_w) {
    return screen_w / 5;
}

// The same with the ammo count, which is left of the icons and a bit higher. EPersistentHUD draws both
// from x = 457 of 640.
template <typename T>
T ability_ammo_width(T screen_w) {
    return screen_w * 2 / 7;
}

// The top of the game's speech box. ESayLineDisplayManager draws the portrait of whoever is speaking at
// the left edge, from y = 320 of 480 down, with the words beside it.
template <typename T>
T speech_box_top(T screen_h) {
    return screen_h * 2 / 3;
}

// The top of the radar's card when it sits just above something else
template <typename T>
T radar_top(T top_of_below, T radar_h) {
    return top_of_below - 8 - radar_h;
}

// The radar needs this much free above it too, so at least the newest message is always shown
inline constexpr int kMessageRoom = 32;

// On a small screen, the mode's card at the top right can reach as far as the radar. The radar gives way.
template <typename T>
bool card_reaches_radar(T card_left, T card_bottom, T radar_right, T radar_top) {
    return card_left < radar_right + 8 && card_bottom + 8 > radar_top;
}

// A menu at the left edge needs the radar's place, so the radar makes way for it
inline bool radar_shown(const ModeHudPanel& panel, const QuickMenuOverlayState& menu) {
    return panel.visible && panel.show_radar && !panel.radar_blips.empty() && !(menu.open && menu.dock_left);
}

// Leaves whole keys out at the end of the hotkey strip until fits(strip) says there's room
template <typename Fits>
std::string fit_hotkeys(std::string strip, Fits fits) {
    while (!fits(strip)) {
        const std::size_t cut = strip.rfind("  [");
        if (cut == std::string::npos || cut == 0) break;
        strip.resize(cut);
        // The divider after a mode's own keys goes too when nothing follows it
        while (!strip.empty() && (strip.back() == ' ' || strip.back() == '|')) strip.pop_back();
    }
    return strip;
}

} // namespace psycoop
