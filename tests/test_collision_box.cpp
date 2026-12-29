// Reads back the Join door step we write the way the game does: the file around it, the shape and the search tree.
#include "mods/collision_box.h"

#include <cstdio>
#include <cstdlib>
#include <string>

#define PSY_CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "CHECK FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); std::abort(); } } while (0)

namespace {

using psycoop::collision_box::Point;

struct Reader {
    const std::vector<std::uint8_t>& data;
    std::size_t at = 0;
    template <typename T> T take() {
        PSY_CHECK(at + sizeof(T) <= data.size());
        T value;
        std::memcpy(&value, data.data() + at, sizeof(T));
        at += sizeof(T);
        return value;
    }
};

void text(Reader& r, const char* tag) {
    for (const char* c = tag; *c; ++c) PSY_CHECK(r.take<char>() == *c);
}

void name(Reader& r, const char* expected) {
    PSY_CHECK(r.take<std::uint32_t>() == std::strlen(expected) + 1);
    text(r, expected);
    PSY_CHECK(r.take<char>() == 0);
}

Point point(Reader& r) {
    Point p;
    for (float& v : p) v = r.take<float>();
    return p;
}

}  // namespace

int main() {
    using psycoop::collision_box::kDoorSlab;
    const auto bytes = psycoop::collision_box::box_model();
    // The size of the file that was tried in the real game
    PSY_CHECK(bytes.size() == 886);
    Reader r{bytes};

    text(r, "CYSP");
    PSY_CHECK(r.take<std::uint32_t>() == 317 && r.take<std::uint32_t>() == 0 && r.take<std::uint32_t>() == 0);
    name(r, "Dummy");
    const Point low = point(r), high = point(r);
    text(r, "HSEM");
    PSY_CHECK(r.take<std::uint32_t>() == 1);
    name(r, "DomainFirstMesh");
    r.at += 24;  // position and rotation
    PSY_CHECK(point(r) == (Point{1, 1, 1}));
    PSY_CHECK(point(r) == low && point(r) == high);
    r.at += 24;
    PSY_CHECK(r.take<std::uint32_t>() == 1);

    struct Triangle { std::uint16_t p[3]; float inverse; };
    std::vector<Triangle> triangles(r.take<std::uint32_t>());
    PSY_CHECK(triangles.size() == 12);
    for (auto& t : triangles) {
        PSY_CHECK(r.take<std::uint32_t>() == 0x400);
        for (auto& p : t.p) p = r.take<std::uint16_t>();
        PSY_CHECK(r.take<std::uint16_t>() == 0);
        t.inverse = r.take<float>();
        PSY_CHECK(r.take<std::uint32_t>() == 255);
    }
    std::vector<Point> points(r.take<std::uint32_t>());
    PSY_CHECK(points.size() == 8);
    for (auto& p : points) p = point(r);

    // In the door's own directions: how far along each of them a point is from the middle
    auto along = [](const Point& p, int axis) {
        double d = 0;
        for (int k = 0; k < 3; ++k) d += (p[k] - kDoorSlab.center[k]) * kDoorSlab.axes[axis][k];
        return d;
    };
    for (const auto& p : points) {
        const bool top = along(p, 2) > 0;
        const double drawn_in = top ? kDoorSlab.inset : 0;
        for (int a = 0; a < 2; ++a) PSY_CHECK(std::fabs(std::fabs(along(p, a)) - (kDoorSlab.half[a] - drawn_in)) < 0.1);
        PSY_CHECK(std::fabs(std::fabs(along(p, 2)) - kDoorSlab.half[2]) < 0.1);
    }

    for (const auto& t : triangles) {
        const Point &a = points.at(t.p[0]), &b = points.at(t.p[1]), &c = points.at(t.p[2]);
        double n[3], length = 0, outward = 0;
        for (int i = 0; i < 3; ++i) {
            const int j = (i + 1) % 3, k = (i + 2) % 3;
            n[i] = static_cast<double>(b[j] - a[j]) * (c[k] - a[k]) - static_cast<double>(b[k] - a[k]) * (c[j] - a[j]);
            length += n[i] * n[i];
            outward += n[i] * ((a[i] + b[i] + c[i]) / 3 - kDoorSlab.center[i]);
        }
        PSY_CHECK(std::fabs(t.inverse * std::sqrt(length) - 1) < 1e-3);
        PSY_CHECK(outward < 0);  // into the box
    }

    PSY_CHECK(r.take<std::uint32_t>() == 0);
    const Point center = point(r);
    const float half = r.take<float>();
    for (int k = 0; k < 3; ++k) PSY_CHECK(center[k] - half < low[k] && center[k] + half > high[k]);
    const auto leaves = r.take<std::uint32_t>();
    PSY_CHECK(leaves == 8 && r.take<std::uint32_t>() == 1);
    std::vector<std::uint32_t> entries(8), lists(leaves);
    for (auto& e : entries) {
        e = r.take<std::uint8_t>();
        e |= r.take<std::uint8_t>() << 8;
        e |= r.take<std::uint8_t>() << 16;
        PSY_CHECK((e & 0x400000) && (e & 0x3fffff) < leaves);
    }
    PSY_CHECK(r.take<std::uint32_t>() != 0);
    for (auto& v : lists) v = r.take<std::uint32_t>();
    std::vector<std::uint32_t> numbers(r.take<std::uint32_t>());
    for (auto& v : numbers) v = r.take<std::uint32_t>();
    PSY_CHECK(point(r) == low && point(r) == high);
    PSY_CHECK(r.take<std::uint32_t>() == 0);
    for (const char* tag : {"TADE", "PRCS", "FRTR"}) {
        text(r, tag);
        PSY_CHECK(r.take<std::uint32_t>() == 0);
    }
    PSY_CHECK(r.at + 8 == bytes.size());

    // Points all over each triangle are found through the eighth of the cube they are in
    for (std::uint32_t t = 0; t < triangles.size(); ++t) {
        for (int i = 0; i <= 10; ++i) for (int j = 0; i + j <= 10; ++j) {
            Point p;
            for (int k = 0; k < 3; ++k) {
                p[k] = (points[triangles[t].p[0]][k] * i + points[triangles[t].p[1]][k] * j +
                        points[triangles[t].p[2]][k] * (10 - i - j)) / 10;
            }
            const int eighth = (p[0] > center[0] ? 4 : 0) + (p[1] > center[1] ? 2 : 0) + (p[2] > center[2] ? 1 : 0);
            const auto list = lists[entries[eighth] & 0x3fffff];
            bool found = false;
            for (std::uint32_t n = 0; n < (list >> 19); ++n) found = found || numbers.at((list & 0x7ffff) + n) == t;
            PSY_CHECK(found);
        }
    }
    std::puts("test_collision_box passed");
}
