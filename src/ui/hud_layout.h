#pragma once

#include "ui/mode_hud_types.h"

namespace psycoop {

// Where both overlays (gl_hud_overlay.h and win32_hud_overlay.h) put the radar, and what they keep clear.
// Sizes are in layout pixels, see ui_scale.h.

// The width at the right of the screen's bottom edge that the game's ability icons and ammo count need.
// Measured at 0.195 of the width in a picture of the game.
template <typename T>
T ability_icons_width(T screen_w) {
    return screen_w / 5;
}

// The top of the radar's card when it sits just above something else
template <typename T>
T radar_top(T top_of_below, T radar_h) {
    return top_of_below - 8 - radar_h;
}

// A menu at the left edge needs the radar's place, so the radar makes way for it
inline bool radar_shown(const ModeHudPanel& panel, const QuickMenuOverlayState& menu) {
    return panel.visible && panel.show_radar && !panel.radar_blips.empty() && !(menu.open && menu.dock_left);
}

} // namespace psycoop
