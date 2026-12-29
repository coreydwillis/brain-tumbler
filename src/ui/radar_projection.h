#pragma once

#include "sync/sync_types.h"
#include <cmath>

namespace psycoop {

inline Vec3 radar_body_forward(float yaw) {
    constexpr float rad = 0.0174532925f;
    return {std::sin(yaw * rad), 0.0f, std::cos(yaw * rad)};
}

struct RadarProjection {
    Vec3 ahead, right;

    void project(const Vec3& origin, const Vec3& point, float& x, float& y, float& meters) const {
        const float dx = point.x - origin.x, dy = point.y - origin.y, dz = point.z - origin.z;
        const float forward = dx * ahead.x + dy * ahead.y + dz * ahead.z;
        const float side = dx * right.x + dy * right.y + dz * right.z;
        meters = std::sqrt(forward * forward + side * side) / 100.0f;
        constexpr float range = 2400.0f, edge = 0.92f;
        x = side / range;
        y = forward / range;
        const float length = std::sqrt(x * x + y * y);
        if (length > edge) {
            x *= edge / length;
            y *= edge / length;
        }
    }
};

inline RadarProjection radar_projection(const Vec3& camera, float body_yaw, const Vec3& camera_right = {}) {
    Vec3 ahead = camera;
    float length = std::sqrt(ahead.x * ahead.x + ahead.z * ahead.z);
    if (!std::isfinite(length) || length < 0.001f) {
        ahead = radar_body_forward(body_yaw);
        length = 1.0f;
    }
    ahead = {ahead.x / length, 0.0f, ahead.z / length};
    Vec3 right{-ahead.z, 0.0f, ahead.x};
    // Match the game's actual screen-right vector when available, including rolled cameras.
    const float alignment = right.x * camera_right.x + right.z * camera_right.z;
    if (std::isfinite(alignment) && alignment < -0.001f) right = {-right.x, 0.0f, -right.z};
    return {ahead, right};
}

} // namespace psycoop
