// Checks that shapes drawn through the OpenGL names come out as triangles in pixels, for Recomp.
#include "ui/triangle_recorder.h"

#include <cstdio>

using namespace psycoop;

static int failures = 0;

static void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAILED: %s\n", what);
        ++failures;
    }
}

template <typename Function>
static Function gl(const char* name) {
    return reinterpret_cast<Function>(TriangleRecorder::find(name));
}

int main() {
    auto& recorder = TriangleRecorder::instance();
    const auto begin = gl<void (*)(unsigned)>("glBegin");
    const auto end = gl<void (*)()>("glEnd");
    const auto vertex = gl<void (*)(float, float)>("glVertex2f");
    const auto color = gl<void (*)(float, float, float, float)>("glColor4f");
    const auto ortho = gl<void (*)(double, double, double, double, double, double)>("glOrtho");
    const auto get = gl<void (*)(unsigned, int*)>("glGetIntegerv");

    recorder.start(1280, 960);
    int viewport[4] = {-1, -1, -1, -1};
    get(0x0BA2, viewport);
    check(viewport[0] == 0 && viewport[1] == 0 && viewport[2] == 1280 && viewport[3] == 960, "The viewport is the picture's size");

    // The overlay draws on 640x480, so everything is twice as big here
    ortho(0, 640, 480, 0, -1, 1);
    color(1.0f, 0.5f, -1.0f, 2.0f);
    begin(0x0007);
    vertex(10, 20);
    vertex(30, 20);
    vertex(30, 40);
    vertex(10, 40);
    end();
    const auto& corners = recorder.corners();
    check(corners.size() == 6, "A quad is two triangles");
    check(corners.size() == 6 && corners[0].x == 20 && corners[0].y == 40 && corners[5].x == 20 && corners[5].y == 80, "Corners are in pixels");
    check(corners.size() == 6 && corners[0].red == 255 && corners[0].green == 128 && corners[0].blue == 0 && corners[0].alpha == 255, "Colors stay in range");

    recorder.start(640, 480);
    ortho(0, 640, 480, 0, -1, 1);
    check(recorder.corners().empty(), "Each frame starts empty");
    begin(0x0001);
    vertex(0, 10);
    vertex(100, 10);
    end();
    check(recorder.corners().size() == 6 && recorder.corners()[0].y == 10.5f && recorder.corners()[2].y == 9.5f, "A line is one pixel wide");
    begin(0x0002);
    vertex(5, 5);
    vertex(9, 5);
    vertex(9, 9);
    end();
    check(recorder.corners().size() == 6 + 3 * 6, "A line loop joins its ends");

    recorder.start(640, 480);
    begin(0x0007);
    vertex(1, 1);
    vertex(2, 1);
    end();
    check(recorder.corners().empty(), "Unfinished shapes are left out");
    check(TriangleRecorder::find("glCompileShader") == nullptr, "Other names aren't found");

    if (failures == 0) std::printf("test_triangle_recorder passed\n");
    return failures == 0 ? 0 : 1;
}
