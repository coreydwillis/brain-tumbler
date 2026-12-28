#pragma once

// Where a first-person player looks: mouse and stick movement in, angles out. Nothing here knows about
// the game or a mode. src/adapter/first_person.h puts the camera where this says.
//
// Angles are in degrees, as the game's camera takes them: at yaw 0 it looks along -z and turns left as
// yaw grows, and it looks up as pitch grows. The mouse turns the view by as much as it moved, whatever
// the frame rate, with no smoothing. A stick turns it at a speed.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "sync/sync_types.h"

namespace psycoop {

inline constexpr int kLookSpeedDefault = 100;
inline constexpr int kLookFovDefault = 104;   // the game's own field of view

// The player's own settings, in Options
struct FirstPersonOptions {
    int mouse_speed = kLookSpeedDefault;   // percent
    int pad_speed = kLookSpeedDefault;     // percent
    bool invert = false;                   // up is down
    int fov = kLookFovDefault;             // degrees
};

inline std::vector<std::pair<std::string, std::string>> look_speed_choices() {
    std::vector<std::pair<std::string, std::string>> out;
    for (const int v : {25, 40, 50, 60, 70, 80, 90, 100, 115, 130, 150, 175, 200, 250, 300, 400}) {
        out.emplace_back(std::to_string(v), std::to_string(v) + "%");
    }
    return out;
}

inline std::vector<std::pair<std::string, std::string>> look_fov_choices() {
    std::vector<std::pair<std::string, std::string>> out;
    for (const int v : {75, 80, 85, 90, 95, 100, 104, 110, 115, 120}) {
        out.emplace_back(std::to_string(v), std::to_string(v) + (v == kLookFovDefault ? " (The Game's)" : ""));
    }
    return out;
}

inline int valid_look_speed(int percent) { return percent < 10 || percent > 1000 ? kLookSpeedDefault : percent; }
inline int valid_look_fov(int degrees) { return degrees < 60 || degrees > 130 ? kLookFovDefault : degrees; }

// The settings as they are now, which /look changes while playing. The brain menu keeps and saves them.
struct LiveLook {
    FirstPersonOptions now;
    bool changed = false;
};
inline LiveLook& live_look() {
    static LiveLook live;
    return live;
}

// The choice closest to a number that was typed
inline int nearest_choice(const std::vector<std::pair<std::string, std::string>>& choices, int value) {
    int best = value;
    int least = 1 << 30;
    for (const auto& c : choices) {
        const int v = std::atoi(c.first.c_str());
        if (std::abs(v - value) >= least) continue;
        least = std::abs(v - value);
        best = v;
    }
    return best;
}

// /look mouse 120, /look controller 80, /look fov 90 or /look invert on. False when it's none of those.
inline bool change_look(const std::string& what, const std::string& value) {
    LiveLook& live = live_look();
    FirstPersonOptions next = live.now;
    const int number = std::clamp(std::atoi(value.c_str()), 0, 1000);
    if (what == "invert") {
        if (!value.empty() && value != "on" && value != "off") return false;
        next.invert = value.empty() ? !next.invert : value == "on";
    } else if (number <= 0) {
        return false;
    } else if (what == "mouse") {
        next.mouse_speed = nearest_choice(look_speed_choices(), number);
    } else if (what == "controller" || what == "pad") {
        next.pad_speed = nearest_choice(look_speed_choices(), number);
    } else if (what == "fov") {
        next.fov = nearest_choice(look_fov_choices(), number);
    } else {
        return false;
    }
    live.now = next;
    live.changed = true;
    return true;
}

inline std::string look_text(const FirstPersonOptions& o) {
    return "Mouse " + std::to_string(o.mouse_speed) + "%, controller " + std::to_string(o.pad_speed) + "%, field of view " +
           std::to_string(o.fov) + ", invert " + (o.invert ? "on" : "off");
}

// A stick's push after the dead zone: 0 at its edge, so the view starts to turn slowly, and 1 at the
// rim. The curve gives small pushes finer aim. x and y are -1 to 1.
inline std::pair<float, float> look_stick(float x, float y) {
    constexpr float kDeadZone = 0.18f;
    constexpr float kRim = 0.95f;   // many sticks don't reach 1
    const float push = std::sqrt(x * x + y * y);
    if (!(push > kDeadZone)) return {0.0f, 0.0f};
    const float t = std::min(1.0f, (push - kDeadZone) / (kRim - kDeadZone));
    const float speed = t * (0.45f + 0.55f * t);
    return {x / push * speed, y / push * speed};
}

class FirstPersonView {
public:
    static constexpr float kDegreesPerCount = 0.066f;   // of mouse movement, at 100%
    static constexpr float kPadYawPerSec = 200.0f;      // with the stick at the rim, at 100%
    static constexpr float kPadPitchPerSec = 130.0f;
    static constexpr float kMaxPitch = 88.0f;           // nearly straight up and down, but never over the top

    // The way a character faces, in the game's degrees, is half a turn from the camera's
    void face(float body_yaw) {
        yaw_ = wrap(body_yaw + 180.0f);
        pitch_ = 0.0f;
    }

    // dx is right and dy is down, in the mouse's own counts
    void mouse(float dx, float dy, const FirstPersonOptions& opt) {
        const float k = kDegreesPerCount * static_cast<float>(valid_look_speed(opt.mouse_speed)) / 100.0f;
        turn(dx * k, -dy * k, opt.invert);
    }

    // x is right and y is down, -1 to 1
    void stick(float x, float y, float dt, const FirstPersonOptions& opt) {
        const auto [sx, sy] = look_stick(x, y);
        const float k = std::clamp(dt, 0.0f, 0.1f) * static_cast<float>(valid_look_speed(opt.pad_speed)) / 100.0f;
        turn(sx * kPadYawPerSec * k, -sy * kPadPitchPerSec * k, opt.invert);
    }

    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }
    float body_yaw() const { return wrap(yaw_ + 180.0f); }
    Vec3 forward() const {
        constexpr float kRad = 0.0174532925f;
        const float flat = std::cos(pitch_ * kRad);
        return Vec3{-std::sin(yaw_ * kRad) * flat, std::sin(pitch_ * kRad), -std::cos(yaw_ * kRad) * flat};
    }

private:
    static float wrap(float deg) {
        deg = std::fmod(deg, 360.0f);
        return deg < 0.0f ? deg + 360.0f : deg;
    }
    void turn(float right, float up, bool invert) {
        if (!std::isfinite(right) || !std::isfinite(up)) return;
        yaw_ = wrap(yaw_ - right);
        pitch_ = std::clamp(pitch_ + (invert ? -up : up), -kMaxPitch, kMaxPitch);
    }

    float yaw_ = 0.0f;
    float pitch_ = 0.0f;
};

} // namespace psycoop
