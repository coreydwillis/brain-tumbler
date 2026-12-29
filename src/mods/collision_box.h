#pragma once
// Writes the Join door's step: a .plb model that draws nothing and has only a collision shape, so an object of
// ours can be stood on. The layout is in docs/game-files.md under Collision. Nothing here comes from the game's files.

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <vector>

namespace psycoop::collision_box {

using Point = std::array<float, 3>;

// Where the game looks for it, inside WorkResource. museum.lua names the same file.
inline constexpr char kDoorBoxFile[] = "characters/brain_tumbler_door_box.plb";
// Set once the file is there, so the script only asks the game for a model it can load
inline std::atomic<bool> door_box_ready{false};

// A box with its own three directions. The fourth side length is how far the top is drawn in on each side, which
// turns the edges into slopes that a character can walk up.
struct Slab {
    double center[3];
    double axes[3][3];  // width, height and the way out of the door, each one unit long
    double half[3];
    double inset;
};

// The Join door's step, around the middle of the game's Door2 model. The door itself is 284 by 166. Measured in the
// real game: the character climbs steps up to 21 high, so the edges slope instead of standing straight.
inline constexpr Slab kDoorSlab{
    {-289.67, 347.74, 59.26},
    {{0.713, 0.6548, 0.2509}, {0.2641, 0.0807, -0.9611}, {-0.6496, 0.7515, -0.1154}},
    {141.92, 82.91, 21.09},
    45,
};

namespace detail {

inline void put_u16(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v));
    out.push_back(static_cast<std::uint8_t>(v >> 8));
}

inline void put_u32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    put_u16(out, v & 0xffff);
    put_u16(out, v >> 16);
}

inline void put_f32(std::vector<std::uint8_t>& out, double v) {
    const float f = static_cast<float>(v);
    std::uint32_t bits;
    std::memcpy(&bits, &f, 4);
    put_u32(out, bits);
}

inline void put_point(std::vector<std::uint8_t>& out, const std::array<double, 3>& p) {
    for (double v : p) put_f32(out, v);
}

// A length that counts the zero at the end, then the text and the zero
inline void put_name(std::vector<std::uint8_t>& out, std::string_view name) {
    put_u32(out, static_cast<std::uint32_t>(name.size() + 1));
    out.insert(out.end(), name.begin(), name.end());
    out.push_back(0);
}

inline void put_text(std::vector<std::uint8_t>& out, std::string_view tag) {
    out.insert(out.end(), tag.begin(), tag.end());
}

}  // namespace detail

// The whole model file
inline std::vector<std::uint8_t> box_model(const Slab& slab = kDoorSlab) {
    using namespace detail;
    using Corner = std::array<double, 3>;

    // Corner n is on the far side of the width if bit 2 is set, of the height for bit 1, and on top for bit 0
    std::array<Corner, 8> points{};
    for (int n = 0; n < 8; ++n) {
        const double drawn_in = n & 1 ? slab.inset : 0;
        const double half[3] = {slab.half[0] - drawn_in, slab.half[1] - drawn_in, slab.half[2]};
        for (int k = 0; k < 3; ++k) {
            double v = slab.center[k];
            for (int a = 0; a < 3; ++a) v += ((n >> (2 - a)) & 1 ? 1 : -1) * half[a] * slab.axes[a][k];
            points[n][k] = v;
        }
    }
    Corner low = points[0], high = points[0];
    for (const auto& p : points) {
        for (int k = 0; k < 3; ++k) {
            low[k] = std::fmin(low[k], p[k]);
            high[k] = std::fmax(high[k], p[k]);
        }
    }

    // Two triangles a side, with (b - a) x (c - a) pointing into the box, as in the game's own models
    struct Triangle {
        int corner[3];
        double inverse;  // 1 / the length of that cross product
    };
    std::vector<Triangle> triangles;
    for (int bit : {4, 2, 1}) {
        for (int side : {0, bit}) {
            int face[4], count = 0;
            Corner middle{};
            for (int n = 0; n < 8; ++n) {
                if ((n & bit) != side) continue;
                face[count++] = n;
                for (int k = 0; k < 3; ++k) middle[k] += points[n][k] / 4;
            }
            for (const auto& pick : {std::array<int, 3>{0, 1, 3}, std::array<int, 3>{0, 3, 2}}) {
                Triangle t{{face[pick[0]], face[pick[1]], face[pick[2]]}, 0};
                const Corner &a = points[t.corner[0]], &b = points[t.corner[1]], &c = points[t.corner[2]];
                double normal[3], outward = 0, length = 0;
                for (int k = 0; k < 3; ++k) {
                    const int i = (k + 1) % 3, j = (k + 2) % 3;
                    normal[k] = (b[i] - a[i]) * (c[j] - a[j]) - (b[j] - a[j]) * (c[i] - a[i]);
                    outward += normal[k] * (middle[k] - slab.center[k]);
                    length += normal[k] * normal[k];
                }
                if (outward > 0) std::swap(t.corner[1], t.corner[2]);
                t.inverse = 1 / std::sqrt(length);
                triangles.push_back(t);
            }
        }
    }

    auto put_bounds = [&](std::vector<std::uint8_t>& to) {
        put_point(to, low);
        put_point(to, high);
    };
    const std::vector<std::uint8_t> none(24, 0);

    std::vector<std::uint8_t> out;
    put_text(out, "CYSP");
    put_u32(out, 317);
    put_u32(out, 0);
    put_u32(out, 0);
    put_name(out, "Dummy");
    put_bounds(out);
    put_text(out, "HSEM");
    put_u32(out, 1);
    put_name(out, "DomainFirstMesh");
    out.insert(out.end(), none.begin(), none.end());  // position and rotation
    put_point(out, {1, 1, 1});                        // scale
    put_bounds(out);
    out.insert(out.end(), none.begin(), none.end());
    put_u32(out, 1);  // it has a collision shape

    put_u32(out, static_cast<std::uint32_t>(triangles.size()));
    for (const auto& t : triangles) {
        put_u32(out, 0x400);
        for (int corner : t.corner) put_u16(out, static_cast<std::uint32_t>(corner));
        put_u16(out, 0);
        put_f32(out, t.inverse);
        put_u32(out, 255);
    }
    put_u32(out, static_cast<std::uint32_t>(points.size()));
    for (const auto& p : points) put_point(out, p);

    // One node over the whole box, with a leaf for each eighth that lists the triangles reaching into it
    Corner center{};
    double extent = 0;
    for (int k = 0; k < 3; ++k) {
        center[k] = (low[k] + high[k]) / 2;
        extent = std::fmax(extent, high[k] - low[k]);
    }
    put_u32(out, 0);
    put_point(out, center);
    put_f32(out, std::exp2(std::ceil(std::log2(extent))));
    put_u32(out, 8);
    put_u32(out, 1);
    std::vector<std::uint32_t> starts, numbers;
    for (std::uint32_t leaf = 0; leaf < 8; ++leaf) {
        const std::uint32_t entry = 0x400000 + leaf;
        for (int shift = 0; shift < 24; shift += 8) out.push_back(static_cast<std::uint8_t>(entry >> shift));
        const std::uint32_t start = static_cast<std::uint32_t>(numbers.size());
        for (std::uint32_t t = 0; t < triangles.size(); ++t) {
            bool reaches = true;
            for (int k = 0; k < 3; ++k) {
                double least = points[triangles[t].corner[0]][k], most = least;
                for (int corner : triangles[t].corner) {
                    least = std::fmin(least, points[corner][k]);
                    most = std::fmax(most, points[corner][k]);
                }
                const bool upper = (leaf >> (2 - k)) & 1;
                reaches = reaches && (upper ? most >= center[k] - 0.01 : least <= center[k] + 0.01);
            }
            if (reaches) numbers.push_back(t);
        }
        starts.push_back(start | static_cast<std::uint32_t>(numbers.size() - start) << 19);
    }
    put_u32(out, 8);
    for (std::uint32_t v : starts) put_u32(out, v);
    put_u32(out, static_cast<std::uint32_t>(numbers.size()));
    for (std::uint32_t v : numbers) put_u32(out, v);
    put_bounds(out);

    put_u32(out, 0);
    for (const char* tag : {"TADE", "PRCS", "FRTR"}) {
        put_text(out, tag);
        put_u32(out, 0);
    }
    out.insert(out.end(), 8, 0);
    return out;
}

}  // namespace psycoop::collision_box
