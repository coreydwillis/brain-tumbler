/* What a library that runs next to the game gets from it, and gives it. SPDX-License-Identifier: MIT
 *
 * RECOMP_PLUGIN=/path/to/library loads one. It exports recomp_plugin(), which is called once, after the
 * game's data is in memory and before its code runs. Addresses are those of the Windows program.
 *
 * Any change here needs a new RECOMP_PLUGIN_VERSION: the two sides are built apart from each other. */
#ifndef PSY_RECOMP_PLUGIN_H
#define PSY_RECOMP_PLUGIN_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RECOMP_PLUGIN_VERSION 3

/* A corner of a triangle, in pixels of the game's picture. */
typedef struct { float x, y; uint8_t red, green, blue, alpha; } RecompCorner;

/* XINPUT_GAMEPAD. */
typedef struct { uint16_t buttons; uint8_t left_trigger, right_trigger; int16_t lx, ly, rx, ry; } RecompGamepad;

/* Decisions the translated code asks about. All are off until the plugin turns them on. */
enum {
    RECOMP_MENU_KEEPS_WORLD_RUNNING = 1,    /* the pause menu and journal don't stop the game */
    RECOMP_NO_AWAY_BOX = 2,                 /* no "your game was automatically paused" box */
    RECOMP_KEEP_CAMERA_PITCH = 4            /* the camera stays as high as the player put it while Raz moves */
};

/* Functions of the game that before() is asked about. */
enum {
    RECOMP_PREPARE_SPRITES = 0x0047D010,        /* ESpriteManager::PreprocessAll, before the HUD and menus are drawn */
    RECOMP_DRAW_GLOW = 0x00511E40,              /* GameApp::renderGlareToScreen */
    RECOMP_DRAW_PSYCHEDELIC = 0x0050F930,       /* GameApp::renderPsychedelicToScreen */
    RECOMP_DRAW_DISTORTION = 0x00517420         /* GameApp::ApplyDistortionToScreen */
};

typedef struct {
    uint32_t version;                       /* RECOMP_PLUGIN_VERSION */
    uint32_t program;                       /* CRC-32 of the translated executable */
    uint8_t *memory;                        /* the game's address 0 */
    const char *game_folder, *save_folder;  /* files are looked for in the save folder first */
    void (*log)(const char *line);
    void (*choose)(uint32_t choices);       /* the ones above that are on */

    /* The game's functions and heap. Only during frame(1). */
    uint32_t (*call)(uint32_t address, int count, const uint32_t *arguments);
    double (*call_number)(uint32_t address, int count, const uint32_t *arguments);  /* returns a float or double */
    uint32_t (*allocate)(uint32_t size);
    void (*release)(uint32_t address);

    /* Only during frame(), on its thread. Triangles go over the picture which that frame() is about. */
    void (*picture_size)(int *width, int *height);
    void (*draw)(const RecompCorner *corners, uint32_t count);
    int (*focused)(void);
    void (*keys)(uint8_t down[256]);        /* by DirectInput scan code, before the filter below */

    /* call() and call_number() for a method of the object at that address. Only during frame(1). */
    uint32_t (*call_method)(uint32_t address, uint32_t object, int count, const uint32_t *arguments);
    double (*call_method_number)(uint32_t address, uint32_t object, int count, const uint32_t *arguments);
} RecompHost;

/* All are called on the game's threads. Only one of those runs at a time, and they take turns inside call() and
 * call_number(). So while frame(1) waits for one of these to return, any of the others can come from another
 * thread, frame(0) included. Otherwise each returns before the next one starts. Any of them may be NULL. */
typedef struct {
    uint32_t version;                       /* RECOMP_PLUGIN_VERSION */
    /* The game is about to show a picture. With 0, the game must not be called and nothing may wait: the
     * picture is from a video or the loading screen, or the plugin itself is running already. */
    void (*frame)(int can_call_game);
    void (*stop)(void);                     /* the game is closing */

    /* Files and videos, by the game's name for them. */
    int (*hides_file)(const char *name);    /* with 1, the game doesn't find it, but it can make a new one */
    int (*keeps_file)(const char *name);    /* with 1, it stays as it is, and what the game writes to it is lost.
                                             * If it isn't there, the game can't make it */
    /* The game asks this before every save. Slots 1 to 5 are the player's, and it saves in 0 and 6 by itself.
     * With 0, it leaves everything as it is. */
    int (*can_save)(int slot);

    /* Input on its way to the game, to change in place. */
    void (*keyboard)(uint8_t down[256]);                                    /* 0x80 is down */
    uint32_t (*mouse)(void *events, uint32_t size, uint32_t count);         /* DIDEVICEOBJECTDATA; returns how many stay */
    void (*gamepad)(uint32_t index, int connected, uint32_t *packet, RecompGamepad *pad);

    /* The game is about to run one of the functions listed above, as a method of `object`. With 1, it's left out.
     * This may change the game's memory, but not call the game. */
    int (*before)(uint32_t function, uint32_t object);
} RecompPlugin;

/* NULL if the plugin can't work with this host. */
const RecompPlugin *recomp_plugin(const RecompHost *host);

#ifdef __cplusplus
}
#endif
#endif
