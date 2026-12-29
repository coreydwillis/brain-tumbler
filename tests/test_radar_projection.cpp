#include "ui/radar_projection.h"
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

using namespace psycoop;

static bool near(float a, float b) { return std::abs(a - b) < 0.0001f; }

// Run the actual bridge fragment with game camera functions stubbed.
static void test_camera_sampling() {
    const auto path = std::filesystem::path(__FILE__).parent_path() / "../src/adapter/lua_bridge_script.h";
    std::ifstream file(path);
    assert(file);
    const std::string source{std::istreambuf_iterator<char>(file), {}};
    const auto begin = source.find("-- The radar uses the camera");
    const auto end = source.find("        __psycoop_draw_hud()", begin);
    assert(begin != std::string::npos && end != std::string::npos);
    const std::string fragment = source.substr(begin, end - begin);
    lua_State* L = luaL_newstate();
    assert(L);
    lua_pushcfunction(L, +[](lua_State* state) -> int {
        lua_pushnumber(state, std::sqrt(luaL_checknumber(state, 1)));
        return 1;
    });
    lua_setglobal(L, "sqrt");
    auto number = [&](const char* name) {
        lua_getglobal(L, name);
        double result = lua_tonumber(L, -1);
        lua_pop(L, 1);
        return result;
    };
    auto run = [&](const std::string& script) {
        const int status = luaL_dostring(L, script.c_str());
        assert(status == LUA_OK);
    };
    run("GetCurrentLevelName = function() return 'CAMA' end; __psycoop_level = 'CAMA'; "
        "GetCameraViewVector = function() return 3, 4, 0 end; "
        "GetCameraRightVector = function() return 0, 0, 1 end");
    run(fragment);
    assert(near(static_cast<float>(number("__psycoop_radar_fx")), 1));
    assert(near(static_cast<float>(number("__psycoop_radar_fz")), 0));
    assert(near(static_cast<float>(number("__psycoop_radar_rz")), 1));
    run("GetCameraViewVector = function() return 0, 1, 0 end");
    run(fragment);
    assert(near(static_cast<float>(number("__psycoop_radar_fx")), 1));
    assert(near(static_cast<float>(number("__psycoop_radar_fz")), 0));
    run("__psycoop_level = ''");
    run(fragment);
    assert(near(static_cast<float>(number("__psycoop_radar_fx")), 0));
    assert(near(static_cast<float>(number("__psycoop_radar_rz")), 0));
    lua_close(L);
}

int main() {
    test_camera_sampling();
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
    RadarProjection tilted{{0, 1, 0}, {1, 0, 0}};
    tilted.project(origin, {10, 130, 20}, x, y, meters);
    assert(near(x, 0) && near(y, 100.0f / 2400) && near(meters, 1));
    auto rolled = radar_projection({0, 0, 1}, 0, {1, 0, 0});
    rolled.project(origin, {110, 30, 20}, x, y, meters);
    assert(near(x, 100.0f / 2400) && near(y, 0));
    auto fallback = radar_projection({0, 1, 0}, 90);
    assert(near(fallback.ahead.x, 1) && near(fallback.ahead.z, 0));
}
