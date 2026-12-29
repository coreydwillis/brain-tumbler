// Show Framerate: the counter that single player and multiplayer share, where the number goes, and that
// drawing it with OpenGL leaves the game's own settings as they were.

#include "ui/framerate.h"
#include "../brain-tumbler/native/shared/psyframe_limit.h"
#include "ui/ui_scale.h"

#if !defined(_WIN32)
#include "../brain-tumbler/native/shared/psyframerate_gl.h"
#endif

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

#define PSY_CHECK(cond)                                                                          \
    do {                                                                                         \
        if (!(cond)) {                                                                           \
            std::cerr << "CHECK FAILED (" << __FILE__ << ":" << __LINE__ << "): " #cond "\n";     \
            std::abort();                                                                        \
        }                                                                                        \
    } while (false)

using namespace psycoop;

namespace {

void test_frame_schedule() {
    for (const int fps : {60, 120, 144, 240}) {
        PsyFrameSchedule schedule{};
        double now = 100.0;
        PSY_CHECK(psyframe_deadline_at(&schedule, fps, now) == now);
        for (int frame = 1; frame <= 1000; ++frame) {
            const double deadline = psyframe_deadline_at(&schedule, fps, now);
            PSY_CHECK(std::abs(deadline - (100.0 + static_cast<double>(frame) / fps)) < 0.000001);
            // Simulate a timer that consistently wakes 1 ms late.
            now = deadline + 0.001;
        }
        now += 2.0; // loading screen
        PSY_CHECK(psyframe_deadline_at(&schedule, fps, now) == now);
        PSY_CHECK(psyframe_deadline_at(&schedule, 0, now) == now);
        PSY_CHECK(psyframe_deadline_at(&schedule, fps, now) == now);
        PSY_CHECK(psyframe_deadline_at(&schedule, 30, now) == now);
    }
}

void test_frame_limit() {
    PSY_CHECK(psyframe_limit_value(nullptr) == 0);
    for (const char* value : {"", "0", "59", "999", "144x", "-60"}) PSY_CHECK(psyframe_limit_value(value) == 0);
    for (const auto& rate : {std::pair{"60", 60}, std::pair{"120", 120}, std::pair{"144", 144}, std::pair{"240", 240}}) {
        PSY_CHECK(psyframe_limit_value(rate.first) == rate.second);
        const double start = psyframe_now();
        for (int i = 0; i < 5; ++i) psyframe_limit_at(rate.second);
        PSY_CHECK(psyframe_now() - start >= 4.0 / rate.second - 0.001);
    }
}

void test_counter() {
    for (const int rate : {24, 30, 60, 144, 240}) {
        PsyFramerate counter{};
        int shown = 0;
        int changes = 0;
        for (int i = 0; i <= rate * 3; ++i) {
            const int now = psyfps_frame(&counter, 1000.0 + static_cast<double>(i) / rate);
            if (now != shown) ++changes;
            shown = now;
        }
        PSY_CHECK(std::abs(shown - rate) <= 1);
        PSY_CHECK(changes <= 6); // it can be read
    }
}

void test_counter_ignores_pauses() {
    PsyFramerate counter{};
    double now = 5.0;
    PSY_CHECK(psyfps_frame(&counter, now) == 0); // one frame says nothing
    for (int i = 0; i < 60; ++i) psyfps_frame(&counter, now += 1.0 / 60);
    const int before = counter.fps;
    PSY_CHECK(before >= 59 && before <= 61);
    PSY_CHECK(psyfps_frame(&counter, now += 12.0) == before); // a level loaded
    for (int i = 0; i < 40; ++i) PSY_CHECK(psyfps_frame(&counter, now += 1.0 / 60) >= 59);
    PSY_CHECK(psyfps_frame(&counter, now -= 100.0) >= 59); // a clock that jumps back can't stop it
    for (int i = 0; i < 60; ++i) psyfps_frame(&counter, now += 1.0 / 30);
    PSY_CHECK(counter.fps >= 29 && counter.fps <= 31);
    // Slow, but still running
    for (int i = 0; i < 10; ++i) psyfps_frame(&counter, now += 0.5);
    PSY_CHECK(counter.fps == 2);
}

void test_setting() {
    using Clock = std::chrono::steady_clock;
    Framerate framerate;
    const auto frames = [&] {
        int shown = 0;
        for (int i = 0; i < 100; ++i) shown = framerate.count_frame(Clock::time_point(std::chrono::milliseconds(10 * i)));
        return shown;
    };
    framerate.set_shown(false);
    PSY_CHECK(frames() == 0);
    framerate.set_shown(true);
    PSY_CHECK(frames() == 100);
    PSY_CHECK(Framerate::text(60) == "60 FPS");
    PSY_CHECK(Framerate::text(123456) == "9999 FPS");
}

void test_place() {
    const std::pair<int, int> screens[] = {{640, 480}, {800, 600}, {1280, 720}, {1280, 800}, {1920, 1080},
                                           {2560, 1080}, {2560, 1440}, {3840, 2160}, {7680, 4320}};
    PsyRect rects[PSYFPS_MAX_RECTS];
    for (const auto& [w, h] : screens) {
        // As big as multiplayer's overlay
        PSY_CHECK(std::abs(psyfps_scale(w, h) - ui_scale_factor(w, h, 100)) < 0.001f);
        for (const int fps : {1, 60, 144, 9999, 1000000}) {
            const int count = psyfps_rects(rects, fps, w, h);
            PSY_CHECK(count > 1 && count <= PSYFPS_MAX_RECTS);
            const PsyRect& box = rects[0];
            // Above the game's health, which starts at y = 41 of 480
            PSY_CHECK(box.left > 0 && box.top > 0 && box.right < static_cast<float>(w) / 4);
            PSY_CHECK(box.bottom <= static_cast<float>(h) * 41 / 480);
            for (int i = 1; i < count; ++i) {
                const PsyRect& r = rects[i];
                PSY_CHECK(r.left > box.left && r.top > box.top && r.right < box.right && r.bottom < box.bottom);
                PSY_CHECK(r.left < r.right && r.top < r.bottom);
                PSY_CHECK(r.left == std::floor(r.left) && r.bottom == std::floor(r.bottom)); // sharp
            }
        }
    }
    PSY_CHECK(psyfps_rects(rects, 0, 1280, 720) == 0);
    PSY_CHECK(psyfps_rects(rects, 60, 0, 0) == 0);
}

#if !defined(_WIN32)
// Just enough of OpenGL to notice something that isn't put back
struct FakeGl {
    std::set<unsigned> on;
    unsigned program = 0, unit = 0x84C0, matrix_mode = 0x1700;
    std::map<unsigned, std::vector<float>> matrix; // by mode; its first value is enough
    unsigned blend = 0;
    std::vector<float> color;

    bool operator==(const FakeGl&) const = default;
};
FakeGl g_gl;
std::vector<FakeGl> g_saved;
std::map<unsigned, std::vector<std::vector<float>>> g_matrix_stack;
std::vector<std::pair<float, float>> g_corners;
bool g_drawing = false;
int g_draws = 0;

void* find_fake_gl(const char* name) {
    static const std::map<std::string, void*> functions = {
        {"glGetString", reinterpret_cast<void*>(+[](unsigned) { return reinterpret_cast<const unsigned char*>("GL_ARB_vertex_program GL_ARB_fragment_program"); })},
        {"glGetIntegerv", reinterpret_cast<void*>(+[](unsigned what, int* out) {
             PSY_CHECK(!g_drawing);
             if (what == 0x0BA2) { out[0] = out[1] = 0; out[2] = 1920; out[3] = 1080; }
             else if (what == 0x8B8D) *out = static_cast<int>(g_gl.program);
             else if (what == 0x84E0) *out = static_cast<int>(g_gl.unit);
             else if (what == 0x84E2) *out = 4;
             else PSY_CHECK(!"asked for something else");
         })},
        {"glGetFloatv", reinterpret_cast<void*>(+[](unsigned what, float* out) {
             PSY_CHECK(what == 0x0BA7);
             std::fill(out, out + 16, 0.0f);
             out[0] = g_gl.matrix[0x1701].at(0);
         })},
        {"glEnable", reinterpret_cast<void*>(+[](unsigned what) { g_gl.on.insert(what); })},
        {"glDisable", reinterpret_cast<void*>(+[](unsigned what) { g_gl.on.erase(what); })},
        {"glPushAttrib", reinterpret_cast<void*>(+[](unsigned bits) { PSY_CHECK(bits == 0xFFFFF); g_saved.push_back(g_gl); })},
        {"glPopAttrib", reinterpret_cast<void*>(+[] {
             PSY_CHECK(!g_saved.empty());
             const auto matrix = g_gl.matrix;     // these two aren't attributes
             const unsigned program = g_gl.program;
             g_gl = g_saved.back();
             g_gl.matrix = matrix;
             g_gl.program = program;
             g_saved.pop_back();
         })},
        {"glMatrixMode", reinterpret_cast<void*>(+[](unsigned mode) { g_gl.matrix_mode = mode; })},
        {"glPushMatrix", reinterpret_cast<void*>(+[] {
             PSY_CHECK(g_gl.matrix_mode == 0x1700); // the other stack may be full
             g_matrix_stack[g_gl.matrix_mode].push_back(g_gl.matrix[g_gl.matrix_mode]);
         })},
        {"glPopMatrix", reinterpret_cast<void*>(+[] {
             auto& stack = g_matrix_stack[g_gl.matrix_mode];
             PSY_CHECK(!stack.empty());
             g_gl.matrix[g_gl.matrix_mode] = stack.back();
             stack.pop_back();
         })},
        {"glLoadIdentity", reinterpret_cast<void*>(+[] { g_gl.matrix[g_gl.matrix_mode] = {1.0f}; })},
        {"glLoadMatrixf", reinterpret_cast<void*>(+[](const float* from) { g_gl.matrix[g_gl.matrix_mode] = {from[0]}; })},
        {"glOrtho", reinterpret_cast<void*>(+[](double l, double r, double b, double t, double, double) {
             PSY_CHECK(l == 0 && r == 1920 && b == 1080 && t == 0);
             g_gl.matrix[g_gl.matrix_mode] = {2.0f};
         })},
        {"glBlendFunc", reinterpret_cast<void*>(+[](unsigned from, unsigned) { g_gl.blend = from; })},
        {"glColorMask", reinterpret_cast<void*>(+[](unsigned char, unsigned char, unsigned char, unsigned char) {})},
        {"glPolygonMode", reinterpret_cast<void*>(+[](unsigned, unsigned) {})},
        {"glColor4f", reinterpret_cast<void*>(+[](float r, float g, float b, float a) { g_gl.color = {r, g, b, a}; })},
        {"glBegin", reinterpret_cast<void*>(+[](unsigned mode) {
             PSY_CHECK(mode == 7 && !g_drawing);
             PSY_CHECK(g_gl.program == 0 && g_gl.matrix.at(0x1701).at(0) == 2.0f && g_gl.matrix.at(0x1700).at(0) == 1.0f);
             PSY_CHECK(g_gl.on == std::set<unsigned>{0x0BE2}); // only blending
             g_drawing = true;
             ++g_draws;
         })},
        {"glEnd", reinterpret_cast<void*>(+[] { g_drawing = false; })},
        {"glVertex2f", reinterpret_cast<void*>(+[](float x, float y) { PSY_CHECK(g_drawing); g_corners.emplace_back(x, y); })},
        {"glUseProgram", reinterpret_cast<void*>(+[](unsigned program) { g_gl.program = program; })},
        {"glActiveTexture", reinterpret_cast<void*>(+[](unsigned unit) { g_gl.unit = unit; })},
    };
    const auto found = functions.find(name);
    return found == functions.end() ? nullptr : found->second; // glBlendEquation can be missing
}

void test_opengl_is_put_back() {
    g_gl.on = {0x0B71, 0x0C11, 0x0BC0, 0x0DE1, 0x8620, 0x8804, 0x809E};
    g_gl.program = 7;
    g_gl.unit = 0x84C2;
    g_gl.matrix_mode = 0x1702;
    g_gl.matrix = {{0x1700, {5.0f}}, {0x1701, {6.0f}}, {0x1702, {8.0f}}};
    g_gl.blend = 1;
    g_gl.color = {0.5f, 0.5f, 0.5f, 0.5f};
    const FakeGl game = g_gl;
    psyfps_gl_draw(find_fake_gl, 0);
    PSY_CHECK(g_draws == 0 && g_gl == game);
    psyfps_gl_draw(find_fake_gl, 60);
    PSY_CHECK(g_draws == 1 && g_corners.size() % 4 == 0 && g_corners.size() > 40);
    PSY_CHECK(g_saved.empty() && g_matrix_stack[0x1700].empty());
    PSY_CHECK(g_gl == game);
}
#endif

} // namespace

int main() {
    test_frame_schedule();
    test_frame_limit();
    test_counter();
    test_counter_ignores_pauses();
    test_setting();
    test_place();
#if !defined(_WIN32)
    test_opengl_is_put_back();
#endif
    std::cout << "All framerate tests passed\n";
    return 0;
}
