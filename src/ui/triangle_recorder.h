#pragma once

// Stands in for OpenGL where there is none. gl_hud_overlay.h only draws plain shapes in one color each,
// so this turns its calls into a list of triangles in pixels, which Recomp then draws with Metal or Vulkan.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace psycoop {

class TriangleRecorder {
public:
    struct Corner {
        float x, y;
        std::uint8_t red, green, blue, alpha;
    };

    static TriangleRecorder& instance() {
        static TriangleRecorder recorder;
        return recorder;
    }

    // Before each frame, with the size of the picture
    void start(int width, int height) {
        width_ = width;
        height_ = height;
        corners_.clear();
    }
    const std::vector<Corner>& corners() const { return corners_; }

    // The function for an OpenGL name. Null for those that the overlay can do without.
    static void* find(const char* name) {
        struct Entry {
            const char* name;
            void* function;
        };
        static const Entry entries[] = {
            {"glGetIntegerv", reinterpret_cast<void*>(+[](unsigned what, int* out) {
                 if (what != 0x0BA2) return;   // GL_VIEWPORT
                 out[0] = out[1] = 0;
                 out[2] = instance().width_;
                 out[3] = instance().height_;
             })},
            {"glOrtho", reinterpret_cast<void*>(+[](double, double right, double bottom, double, double, double) {
                 instance().scale_x_ = static_cast<float>(instance().width_ / right);
                 instance().scale_y_ = static_cast<float>(instance().height_ / bottom);
             })},
            {"glColor4f", reinterpret_cast<void*>(+[](float r, float g, float b, float a) {
                 instance().color_ = {0.0f, 0.0f, byte(r), byte(g), byte(b), byte(a)};
             })},
            {"glBegin", reinterpret_cast<void*>(+[](unsigned shape) {
                 instance().shape_ = shape;
                 instance().points_.clear();
             })},
            {"glVertex2f", reinterpret_cast<void*>(+[](float x, float y) {
                 auto& r = instance();
                 Corner c = r.color_;
                 c.x = x * r.scale_x_;
                 c.y = y * r.scale_y_;
                 r.points_.push_back(c);
             })},
            {"glEnd", reinterpret_cast<void*>(+[] { instance().finish(); })},
            {"glPushAttrib", reinterpret_cast<void*>(+[](unsigned) {})},
            {"glPopAttrib", reinterpret_cast<void*>(+[] {})},
            {"glEnable", reinterpret_cast<void*>(+[](unsigned) {})},
            {"glDisable", reinterpret_cast<void*>(+[](unsigned) {})},
            {"glBlendFunc", reinterpret_cast<void*>(+[](unsigned, unsigned) {})},
            {"glMatrixMode", reinterpret_cast<void*>(+[](unsigned) {})},
            {"glPushMatrix", reinterpret_cast<void*>(+[] {})},
            {"glPopMatrix", reinterpret_cast<void*>(+[] {})},
            {"glLoadIdentity", reinterpret_cast<void*>(+[] {})},
        };
        for (const auto& entry : entries) {
            if (std::strcmp(entry.name, name) == 0) return entry.function;
        }
        return nullptr;
    }

private:
    static std::uint8_t byte(float v) { return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); }

    void triangle(const Corner& a, const Corner& b, const Corner& c) { corners_.insert(corners_.end(), {a, b, c}); }

    // One pixel wide, as OpenGL draws them
    void line(const Corner& a, const Corner& b) {
        const float dx = b.x - a.x, dy = b.y - a.y, length = std::hypot(dx, dy);
        if (length <= 0.0f) return;
        const float nx = -dy / length * 0.5f, ny = dx / length * 0.5f;
        const auto moved = [](Corner c, float x, float y) {
            c.x += x;
            c.y += y;
            return c;
        };
        const Corner p[4] = {moved(a, nx, ny), moved(b, nx, ny), moved(b, -nx, -ny), moved(a, -nx, -ny)};
        triangle(p[0], p[1], p[2]);
        triangle(p[0], p[2], p[3]);
    }

    void finish() {
        const auto& p = points_;
        switch (shape_) {
        case 0x0001:   // GL_LINES
            for (std::size_t i = 0; i + 1 < p.size(); i += 2) line(p[i], p[i + 1]);
            break;
        case 0x0002:   // GL_LINE_LOOP
            for (std::size_t i = 0; i < p.size(); ++i) line(p[i], p[(i + 1) % p.size()]);
            break;
        case 0x0004:   // GL_TRIANGLES
            for (std::size_t i = 0; i + 2 < p.size(); i += 3) triangle(p[i], p[i + 1], p[i + 2]);
            break;
        case 0x0007:   // GL_QUADS
            for (std::size_t i = 0; i + 3 < p.size(); i += 4) {
                triangle(p[i], p[i + 1], p[i + 2]);
                triangle(p[i], p[i + 2], p[i + 3]);
            }
            break;
        default: break;
        }
    }

    int width_ = 0, height_ = 0;
    float scale_x_ = 1.0f, scale_y_ = 1.0f;
    unsigned shape_ = 0;
    Corner color_{};
    std::vector<Corner> points_;
    std::vector<Corner> corners_;
};

} // namespace psycoop
