/* Loads the library that Recomp loads, runs it for a second and closes it, with a stand-in for the game that has no Lua.
 * scripts/build_recomp_library.sh runs it: test_recomp_library LIBRARY EMPTY_FOLDER, with
 * BRAIN_TUMBLER_MULTIPLAYER=1 and BRAIN_TUMBLER_MODE set to menu, or to client for a room. Without those it's
 * single player, with every option of the launcher's that this library handles. With BRAIN_TUMBLER_MULTIPLAYER=asleep
 * it's the same, and multiplayer waits. */
#include "adapter/recomp_plugin.h"

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static uint8_t *memory;
static uint32_t pictures, corners, lines, game_calls, chosen;

/* As much of the game as the options change: the addresses in recomp_options.cpp, and objects of ours */
enum { GAME_APP = 0x0078BC20, SHADOW_DISTANCE = 0x0070BC90 };
enum { APP = 0x20000, SCENES = 0x22000, SCENE = 0x23000, CAMERA = 0x24000, CHANNEL = 0x25000, FREEZER = 0x26000,
       SPRITES = 0x27000, SPRITE_LIST = 0x27100, SPRITE = 0x28000 };
static float *number(uint32_t address) { return (float *)(void *)(memory + address); }
static uint32_t *word(uint32_t address) { return (uint32_t *)(void *)(memory + address); }
static uint32_t field_of_view_set;
static uint32_t call_method(uint32_t address, uint32_t object, int count, const uint32_t *arguments) {
    if (address == 0x004FA580 && object == APP && count == 1 && !arguments[0]) return CHANNEL;
    if (address == 0x004FA5A0 && object == APP && !count) return CAMERA;
    if (address == 0x004CDE80 && object == CAMERA && count == 4) {
        memcpy(number(CAMERA), arguments, 4);
        field_of_view_set++;
        return 0;
    }
    printf("FAILED: a call of %08x with %08x\n", address, object);
    exit(1);
}
static double call_method_number(uint32_t address, uint32_t object, int count, const uint32_t *arguments) {
    (void)arguments;
    if (address == 0x004CDF20 && object == CAMERA && !count) return *number(CAMERA);
    printf("FAILED: a call of %08x with %08x\n", address, object);
    exit(1);
}
static void make_game(void) {
    *word(GAME_APP) = APP;
    *word(APP + 0x1CC) = SCENES;
    *word(APP + 0x1DC) = FREEZER;
    *word(SCENES) = SCENE;
    *number(SCENE + 0x0C) = 5000;
    memory[SCENE + 0x1C] = 1;
    *number(SCENE + 0x2C) = 100;
    *number(SCENE + 0x30) = 1000;
    *number(SCENE + 0x50) = 0.02f;
    *number(SCENE + 0x54) = 0.01f;
    memory[SCENE + 0x15C] = memory[SCENE + 0xEC] = 1;
    *number(CAMERA) = 104;
    *number(FREEZER + 0x44) = 100;
    *number(FREEZER + 0x48) = 400;
    *number(SHADOW_DISTANCE) = 100;
    /* Two sprites: one in the corner, and one that covers the screen */
    *word(SPRITES) = SPRITE_LIST;
    *word(SPRITE_LIST + 0x10) = 2;
    *word(SPRITE_LIST + 0x14) = 1;
    *word(SPRITE_LIST + 0x18) = SPRITE;
    for (uint32_t i = 0; i < 2; i++) {
        const float size = i ? 640 : 112, box[] = {i ? 0 : 12, i ? 0 : 10, size, i ? 0 : 10, size, i ? 480 : 110, i ? 0 : 12, i ? 480 : 110};
        *word(SPRITE + 72 * i) = i + 1;
        memcpy(number(SPRITE + 72 * i + 0x24), box, sizeof box);
    }
}

static void log_line(const char *line) { printf("%s\n", line); lines++; }
static void choose(uint32_t choices) { chosen = choices; }
static uint32_t call(uint32_t address, int count, const uint32_t *arguments) {
    (void)address, (void)count, (void)arguments;
    game_calls++;
    return 0;
}
static double call_number(uint32_t address, int count, const uint32_t *arguments) { return call(address, count, arguments); }
static uint32_t allocate(uint32_t size) { (void)size; return 0x10000; }
static void release(uint32_t address) { (void)address; }
static void picture_size(int *width, int *height) { *width = 1280; *height = 960; }
static RecompCorner first_corner, last_corner;
static void draw(const RecompCorner *c, uint32_t count) {
    first_corner = c[0];
    last_corner = c[count - 1];
    pictures++;
    corners += count;
}
static int focused(void) { return 1; }
static void keys(uint8_t down[256]) { memset(down, 0, 256); }

#define CHECK(ok, what) do { if (!(ok)) { printf("FAILED: %s\n", what); return 1; } } while (0)

static int near(float a, float b) { return a - b < 0.01f && b - a < 0.01f; }
static int single_player(const RecompPlugin *plugin) {
    CHECK(near(*number(SHADOW_DISTANCE), 500), "shadows are seen from 5 times as far");
    CHECK(chosen == RECOMP_KEEP_CAMERA_PITCH, "the camera keeps its height");
    for (int i = 0; i < 20; i++) plugin->frame(i % 5 != 0);
    CHECK(near(*number(SCENE + 0x0C), 10000), "it draws twice as far");
    CHECK(near(*number(CHANNEL + 0x14), -5000) && !memory[SCENE + 0x15C], "detailed models and shaders stay");
    CHECK(near(*number(SCENE + 0x50) * 3, 0.02f) && near(*number(SCENE + 0x54) * 3, 0.01f), "small things stay");
    CHECK(near(*number(FREEZER + 0x44), 900) && near(*number(FREEZER + 0x48), 3600), "things move from 3 times as far");
    CHECK(near(*number(SCENE + 0x2C), 200) && near(*number(SCENE + 0x30), 2000), "fog is twice as far");
    CHECK(near(*number(CAMERA), 95) && field_of_view_set == 1 && memory[CAMERA + 0x530] == 1, "the field of view is wider");
    CHECK(!memory[SCENE + 0xEC], "motion blur is off");
    CHECK(plugin->before(RECOMP_DRAW_GLOW, APP), "there's no glow");
    CHECK(plugin->before(RECOMP_DRAW_PSYCHEDELIC, APP) && plugin->before(RECOMP_DRAW_DISTORTION, APP), "there's no distortion");
    /* 1280 by 960 has the shape that the game's screen has, so sprites only get smaller. Asked twice, as the game does */
    for (int i = 0; i < 2; i++) CHECK(!plugin->before(RECOMP_PREPARE_SPRITES, SPRITES), "sprites are drawn");
    const float *corner = number(SPRITE + 0x24), *screen = number(SPRITE + 72 + 0x24);
    CHECK(near(corner[0], 12) && near(corner[1], 10) && near(corner[4], 62) && near(corner[5], 60), "the HUD is half as large");
    CHECK(near(screen[4], 640) && near(screen[5], 480), "a fade still covers the screen");
    const char *multiplayer = getenv("BRAIN_TUMBLER_MULTIPLAYER");
    if (multiplayer && !strcmp(multiplayer, "asleep")) {
        uint8_t down[256] = {0x80, 0x80};
        plugin->keyboard(down);
        CHECK(!pictures && down[0] && down[1] && !plugin->hides_file("DFLogo.bik"), "asleep, multiplayer does nothing");
    } else {
        CHECK(!pictures && !plugin->keyboard && !plugin->hides_file, "nothing of multiplayer's is there");
    }
    /* The framerate, once there's an average to show, and only over the game's own pictures */
    for (int i = 0; i < 60; i++) {
        plugin->frame(i % 5 != 0);
        usleep(16000);
    }
    CHECK(pictures > 5 && pictures < 48 && corners % 6 == 0, "the framerate is drawn when it's known");
    CHECK(first_corner.x > 0 && first_corner.x < 40 && first_corner.y > 0 && first_corner.y < 40 && first_corner.alpha == 184,
          "its box is in the top left corner");
    CHECK(last_corner.red == 255 && last_corner.x < 320 && last_corner.y < 80, "its letters are inside the box");
    /* This stand-in has no script engine, so a leftover level can't start, and saving has to stay on */
    CHECK(plugin->can_save(1), "saving stays on when a leftover level can't start");
    CHECK(!plugin->keeps_file("C:\\Psychonauts\\Profiles\\Profile 1\\SavedGame3"), "and saves can change");
    CHECK(!plugin->keeps_file("DisplaySettings.ini"), "display settings can always change");
    puts("test_recomp_library passed for single player");
    return 0;
}

int main(int argc, char **argv) {
    CHECK(argc == 3, "usage: test_recomp_library LIBRARY EMPTY_FOLDER");
    memory = mmap(NULL, (size_t)1 << 32, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);
    CHECK(memory != MAP_FAILED, "4 GB of addresses for the game");
    /* A program with nothing in it: where its header is, and its size */
    const uint32_t header = 0x100, size = 0x10000;
    memcpy(memory + 0x40003C, &header, 4);
    memcpy(memory + 0x400000 + header + 0x50, &size, 4);
    RecompHost host = {.version = RECOMP_PLUGIN_VERSION + 1, .memory = memory, .game_folder = argv[2], .save_folder = argv[2],
                       .log = log_line, .choose = choose, .call = call, .call_number = call_number, .allocate = allocate,
                       .release = release, .picture_size = picture_size, .draw = draw, .focused = focused, .keys = keys, .call_method = call_method,
                       .call_method_number = call_method_number};

    void *library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    CHECK(library, dlerror());
    const char *mode = getenv("BRAIN_TUMBLER_MODE");
    if (!mode) make_game();
    const RecompPlugin *(*start)(const RecompHost *);
    *(void **)&start = dlsym(library, "recomp_plugin");
    CHECK(start, "recomp_plugin is there");
    CHECK(!start(&host), "a game with another version is refused");
    host.version = RECOMP_PLUGIN_VERSION;
#ifdef __APPLE__
    const char *old_shadow = getenv("PSY_GFX_SHADOW_RES");
    char *saved_shadow = old_shadow ? strdup(old_shadow) : NULL;
    const char *old_blur = getenv("PSY_GFX_BLUR_QUALITY");
    char *saved_blur = old_blur ? strdup(old_blur) : NULL;
    CHECK(setenv("PSY_GFX_SHADOW_RES", "8", 1) == 0, "set the requested shadow size");
    CHECK(setenv("PSY_GFX_BLUR_QUALITY", "8", 1) == 0, "set the requested blur size");
#endif
    const RecompPlugin *plugin = start(&host);
#ifdef __APPLE__
    CHECK(getenv("PSY_GFX_SHADOW_RES") && !strcmp(getenv("PSY_GFX_SHADOW_RES"), "1"), "Mac shadows use the original size");
    CHECK(getenv("PSY_GFX_BLUR_QUALITY") && !strcmp(getenv("PSY_GFX_BLUR_QUALITY"), "1"), "Mac blur targets use the original size");
    if (saved_shadow) { setenv("PSY_GFX_SHADOW_RES", saved_shadow, 1); free(saved_shadow); }
    else unsetenv("PSY_GFX_SHADOW_RES");
    if (saved_blur) { setenv("PSY_GFX_BLUR_QUALITY", saved_blur, 1); free(saved_blur); }
    else unsetenv("PSY_GFX_BLUR_QUALITY");
#endif
    CHECK(plugin && plugin->version == RECOMP_PLUGIN_VERSION, "the library starts");
    if (!mode) return single_player(plugin);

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
    const int in_room = strcmp(mode, "menu") != 0;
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
