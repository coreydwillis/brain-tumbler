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
        // Snap immediately on large teleports (> 1500 cm = 15 m) to avoid dragging puppets through geometry
        const float dx = state.position.x - current_.position.x;
        const float dy = state.position.y - current_.position.y;
        const float dz = state.position.z - current_.position.z;
        if ((dx * dx + dy * dy + dz * dz) > (1500.0f * 1500.0f)) {
            prev_ = state;
            target_ = state;
            current_ = state;
            elapsed_ = 0.0f;
            return;
        }
        // Updates come less often in a big relayed lobby, so spread the movement over the real gap.
        if (elapsed_ > 0.0f) {
            interval_ = std::clamp(interval_ + (elapsed_ - interval_) * 0.2f, kSnapshotInterval, kMaxInterval);
        }
        prev_ = current_;
        target_ = state;
        elapsed_ = 0.0f;
    }

    void reset() {
        has_state_ = false;
        elapsed_ = 0.0f;
        interval_ = kSnapshotInterval;
    }

    bool has_state() const { return has_state_; }

    PlayerState sample(float dt_seconds) {
        if (!has_state_) {
            return PlayerState{};
        }

        constexpr float kMaxExtrapSec = 0.065f; // Gentle damped dead-reckoning for brief Wi-Fi/relay jitter
        elapsed_ += std::max(0.0f, dt_seconds);

        current_ = target_;
        if (elapsed_ <= interval_) {
            const float alpha = std::clamp(elapsed_ / interval_, 0.0f, 1.0f);
            current_.position = lerp_vec3(prev_.position, target_.position, alpha);
            current_.velocity = lerp_vec3(prev_.velocity, target_.velocity, alpha);
            current_.rotation_deg = Vec3{
                lerp_angle_deg(prev_.rotation_deg.x, target_.rotation_deg.x, alpha),
                lerp_angle_deg(prev_.rotation_deg.y, target_.rotation_deg.y, alpha),
                lerp_angle_deg(prev_.rotation_deg.z, target_.rotation_deg.z, alpha),
            };
        } else {
            const float over = std::min(elapsed_ - interval_, kMaxExtrapSec);
            // Damped velocity extrapolation (0.5x) so puppets glide smoothly without overshooting walls
            const float damp = over * 0.5f;
            current_.position = Vec3{
                target_.position.x + target_.velocity.x * damp,
                target_.position.y + target_.velocity.y * damp,
                target_.position.z + target_.velocity.z * damp,
            };
        }
        return current_;
    }

    static float lerp_angle_deg(float a, float b, float t) {
        float diff = std::fmod(b - a, 360.0f);
        if (diff > 180.0f) diff -= 360.0f;
        if (diff < -180.0f) diff += 360.0f;
        return a + diff * t;
    }

private:
    static Vec3 lerp_vec3(const Vec3& a, const Vec3& b, float t) {
        return Vec3{
            a.x + (b.x - a.x) * t,
            a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t,
        };
    }

    static constexpr float kSnapshotInterval = 1.0f / 30.0f;
    static constexpr float kMaxInterval = 0.15f;

    bool has_state_ = false;
    float elapsed_ = 0.0f;
    float interval_ = kSnapshotInterval;
    PlayerState prev_{};
    PlayerState target_{};
    PlayerState current_{};
};

} // namespace psycoop
