#pragma once

#include "sync/sync_types.h"
#include <algorithm>
#include <cmath>

namespace psycoop {

// Smoothly interpolates 30 Hz remote player snapshots for 60+ FPS puppet rendering
class PuppetInterpolator {
public:
    void push_snapshot(const PlayerState& state) {
        if (!has_state_) {
            prev_ = state;
            target_ = state;
            current_ = state;
            has_state_ = true;
            elapsed_ = 0.0f;
            return;
        }
        prev_ = current_;
        target_ = state;
        elapsed_ = 0.0f;
    }

    void reset() {
        has_state_ = false;
        elapsed_ = 0.0f;
    }

    bool has_state() const { return has_state_; }

    PlayerState sample(float dt_seconds) {
        if (!has_state_) {
            return PlayerState{};
        }

        constexpr float kSnapshotInterval = 1.0f / 30.0f;
        elapsed_ += std::max(0.0f, dt_seconds);
        const float alpha = std::clamp(elapsed_ / kSnapshotInterval, 0.0f, 1.0f);

        current_ = target_;
        current_.position = lerp_vec3(prev_.position, target_.position, alpha);
        current_.velocity = lerp_vec3(prev_.velocity, target_.velocity, alpha);
        current_.rotation_deg = Vec3{
            lerp_angle_deg(prev_.rotation_deg.x, target_.rotation_deg.x, alpha),
            lerp_angle_deg(prev_.rotation_deg.y, target_.rotation_deg.y, alpha),
            lerp_angle_deg(prev_.rotation_deg.z, target_.rotation_deg.z, alpha),
        };
        return current_;
    }

private:
    static Vec3 lerp_vec3(const Vec3& a, const Vec3& b, float t) {
        return Vec3{
            a.x + (b.x - a.x) * t,
            a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t,
        };
    }

    static float lerp_angle_deg(float a, float b, float t) {
        float diff = std::fmod(b - a + 540.0f, 360.0f) - 180.0f;
        return a + diff * t;
    }

    bool has_state_ = false;
    float elapsed_ = 0.0f;
    PlayerState prev_{};
    PlayerState target_{};
    PlayerState current_{};
};

} // namespace psycoop
