#pragma once

// How big the multiplayer menus and HUD are drawn. Both HUDs (the OpenGL one on Linux and macOS, the
// GDI one on Windows) lay everything out for a 1280x720 screen, then draw it scaled by this factor.

#include <algorithm>
#include <cstddef>
#include <string>

namespace psycoop {

// The UI Scale setting, in percent. 100 is the automatic size for the screen.
inline constexpr int kUiScaleChoices[] = {50, 75, 90, 100, 110, 125, 150, 175, 200};
inline constexpr std::size_t kUiScaleChoiceCount = sizeof(kUiScaleChoices) / sizeof(kUiScaleChoices[0]);
inline constexpr int kUiScaleDefault = 100;

// Anything outside the choices falls back to 100, so a hand-edited file can't make the HUD unreadable.
inline int valid_ui_scale(int percent) {
    for (int c : kUiScaleChoices) {
        if (c == percent) return percent;
    }
    return kUiScaleDefault;
}

inline std::string ui_scale_text(int percent) {
    percent = valid_ui_scale(percent);
    return std::to_string(percent) + (percent == kUiScaleDefault ? "% (Auto)" : "%");
}

// The scale to draw with on a screen this big. 1.0 at 720p, 1.5 at 1080p, 2.0 at 1440p and 3.0 at 4K,
// then times the UI Scale setting. It never gets so big that a 1280x720 layout's menu stops fitting:
// at least 640x420 of layout room is kept, which holds the tallest menu and the widest card.
inline float ui_scale_factor(int screen_w, int screen_h, int percent) {
    if (screen_w <= 0 || screen_h <= 0) return 1.0f;
    const float h = static_cast<float>(screen_h);
    const float w = static_cast<float>(screen_w);
    const float automatic = std::clamp(h / 720.0f, 0.75f, 4.0f);
    const float wanted = automatic * static_cast<float>(valid_ui_scale(percent)) / 100.0f;
    const float fits = std::min(h / 420.0f, w / 640.0f);
    // The fit always wins, even over the smallest size, so a tiny window still shows the whole menu
    return std::min(std::clamp(wanted, 0.5f, 6.0f), fits);
}

} // namespace psycoop
