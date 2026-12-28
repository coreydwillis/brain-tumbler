#include "ui/radar_projection.h"
#include <cassert>
#include <cmath>

using namespace psycoop;

static bool near(float a, float b) { return std::abs(a - b) < 0.0001f; }

int main() {
    float x, y, meters;
    const Vec3 origin{10, 30, 20};
    auto north = radar_projection({0, 8, 1}, 90);
    north.project(origin, {10, 999, 120}, x, y, meters);
    assert(near(x, 0) && near(y, 100.0f / 2400) && near(meters, 1));
    north.project(origin, {-90, 30, 20}, x, y, meters);
    assert(near(x, 100.0f / 2400) && near(y, 0));
    auto east = radar_projection({1, 0, 0}, 0);
    east.project(origin, {10, 30, 120}, x, y, meters);
    assert(near(x, 100.0f / 2400) && near(y, 0));
    east.project(origin, {4810, 30, 20}, x, y, meters);
    assert(near(x, 0) && near(y, 0.92f) && near(meters, 48));
    auto fallback = radar_projection({0, 1, 0}, 90);
    assert(near(fallback.ahead.x, 1) && near(fallback.ahead.z, 0));
}
