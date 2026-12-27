/* Loads the library that Recomp loads, runs it for a second and closes it, with a stand-in for the game that has no Lua.
 * scripts/build_recomp_library.sh runs it: test_recomp_library LIBRARY EMPTY_FOLDER, with
 * BRAIN_TUMBLER_MODE set to menu, or to client for a room */
#include "adapter/recomp_plugin.h"

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static uint32_t pictures, corners, lines, game_calls;

static void log_line(const char *line) { printf("%s\n", line); lines++; }
static void choose(uint32_t choices) { (void)choices; }
static uint32_t call(uint32_t address, int count, const uint32_t *arguments) {
    (void)address, (void)count, (void)arguments;
    game_calls++;
    return 0;
}
static double call_number(uint32_t address, int count, const uint32_t *arguments) { return call(address, count, arguments); }
static uint32_t allocate(uint32_t size) { (void)size; return 0x10000; }
static void release(uint32_t address) { (void)address; }
static void picture_size(int *width, int *height) { *width = 1280; *height = 960; }
static void draw(const RecompCorner *c, uint32_t count) { (void)c; pictures++; corners += count; }
static int focused(void) { return 1; }
static void keys(uint8_t down[256]) { memset(down, 0, 256); }

#define CHECK(ok, what) do { if (!(ok)) { printf("FAILED: %s\n", what); return 1; } } while (0)

int main(int argc, char **argv) {
    CHECK(argc == 3, "usage: test_recomp_library LIBRARY EMPTY_FOLDER");
    uint8_t *memory = mmap(NULL, (size_t)1 << 32, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);
    CHECK(memory != MAP_FAILED, "4 GB of addresses for the game");
    /* A program with nothing in it: where its header is, and its size */
    const uint32_t header = 0x100, size = 0x10000;
    memcpy(memory + 0x40003C, &header, 4);
    memcpy(memory + 0x400000 + header + 0x50, &size, 4);
    RecompHost host = {.version = RECOMP_PLUGIN_VERSION + 1, .memory = memory, .game_folder = argv[2], .save_folder = argv[2],
                       .log = log_line, .choose = choose, .call = call, .call_number = call_number, .allocate = allocate,
                       .release = release, .picture_size = picture_size, .draw = draw, .focused = focused, .keys = keys};

    void *library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    CHECK(library, dlerror());
    const RecompPlugin *(*start)(const RecompHost *);
    *(void **)&start = dlsym(library, "recomp_plugin");
    CHECK(start, "recomp_plugin is there");
    CHECK(!start(&host), "a game with another version is refused");
    host.version = RECOMP_PLUGIN_VERSION;
    const RecompPlugin *plugin = start(&host);
    CHECK(plugin && plugin->version == RECOMP_PLUGIN_VERSION, "the library starts");

    for (int i = 0; i < 60; i++) {
        plugin->frame(i % 5 != 0);
        usleep(16000);
    }
    CHECK(pictures == 48, "it draws on every frame that can call the game, and on no other");
    CHECK(corners && corners % 3 == 0, "it draws whole triangles");
    CHECK(lines && !game_calls, "it logs, and doesn't call a game without scripts");

    uint8_t down[256] = {[0x1E] = 0x80};
    plugin->keyboard(down);
    CHECK(down[0x1E] == 0x80, "keys reach the game while no menu is open");
    CHECK(!plugin->hides_file("WorkResource\\Levels\\CAMA.lvl"), "it leaves other files alone");
    CHECK(!plugin->keeps_file("Profiles\\Profile 1\\SavedGame1"), "it leaves other saves alone");
    /* Without a room, the player can still pick single player in the start menu */
    const int in_room = strcmp(getenv("BRAIN_TUMBLER_MODE"), "menu") != 0;
    CHECK(plugin->keeps_file("C:\\Psychonauts\\Profiles\\Profile 1\\SavedGame0") == in_room, "a room keeps the single player autosave");
    CHECK(plugin->can_save(0) != in_room && plugin->can_save(3) != in_room, "the game saves, but not in a room");
    uint32_t packet = 1;
    RecompGamepad pad = {.buttons = 1};
    plugin->gamepad(0, 1, &packet, &pad);
    CHECK(pad.buttons == 1, "controller buttons reach the game while no menu is open");
    plugin->gamepad(0, 0, &packet, &pad);
    plugin->gamepad(99, 1, &packet, &pad);
    plugin->stop();
    puts("test_recomp_library passed");
    return 0;
}
