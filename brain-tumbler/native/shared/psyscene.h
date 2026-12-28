/*
 * The graphics options that change the game's camera and scene: how far things are drawn, fog, field of
 * view and motion blur. For the Windows game and for Recomp, which runs the same program.
 *
 * psyscene_set reads one option, and psyscene_apply runs once a frame. The caller finds the game's
 * functions. Addresses are the game's own, so they have 32 bits also where a pointer has 64.
 */
#ifndef PSYSCENE_H
#define PSYSCENE_H

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct PsyGame {
    uintptr_t memory;           /* where the game's address 0 is. 0 in the Windows game itself */
    uint32_t app;               /* the GameApp object */
    uint32_t scene_manager;     /* where these are in it, or 0 when not known */
    uint32_t freeze_manager;
    /* The rest may be NULL */
    uint32_t (*camera_channel)(uint32_t app);
    uint32_t (*camera)(uint32_t app);
    float (*fov)(uint32_t camera);
    void (*set_fov)(uint32_t camera, float degrees);
} PsyGame;

enum { PSY_LOD_DEFAULT, PSY_LOD_EXTENDED, PSY_LOD_ULTRA, PSY_LOD_MAX };
enum { PSY_FOG_DEFAULT, PSY_FOG_FAR, PSY_FOG_MINIMAL, PSY_FOG_OFF };

typedef struct PsyScene {
    int lod, fog, fov, no_motion_blur;
    float draw_distance;
    /* What was changed last, so that nothing is multiplied twice. A new scene brings its own values. */
    uint32_t far_scene, fog_scene, cull_scene, freeze_seen;
    float far_z, fog_near, fog_far, cull_max, cull_min, thaw, freeze;
} PsyScene;

static PsyScene g_psy_scene = {0, 0, 0, 0, 1.0f, 0, 0, 0, 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};

/* Whether two texts are the same, in capitals or not. psygraphics.ini can be edited by hand. */
static int psyscene_same(const char *a, const char *b) {
    for (; *a && *b; a++, b++) {
        if ((*a >= 'A' && *a <= 'Z' ? *a + 32 : *a) != (*b >= 'A' && *b <= 'Z' ? *b + 32 : *b)) return 0;
    }
    return *a == *b;
}

/* Returns 1 when `key` is an option of this file. A value that it doesn't know turns the option off. */
static int psyscene_set(const char *key, const char *value) {
    PsyScene *s = &g_psy_scene;
    if (psyscene_same(key, "PSY_GFX_LOD")) {
        s->lod = psyscene_same(value, "max") ? PSY_LOD_MAX : psyscene_same(value, "ultra") ? PSY_LOD_ULTRA
               : psyscene_same(value, "extended") ? PSY_LOD_EXTENDED : PSY_LOD_DEFAULT;
    } else if (psyscene_same(key, "PSY_GFX_DRAW_DIST")) {
        float f = (float)atof(value);
        s->draw_distance = f >= 1.0f && f <= 4.0f ? f : 1.0f;
    } else if (psyscene_same(key, "PSY_GFX_FOG")) {
        s->fog = psyscene_same(value, "off") ? PSY_FOG_OFF : psyscene_same(value, "minimal") ? PSY_FOG_MINIMAL
               : psyscene_same(value, "far") ? PSY_FOG_FAR : PSY_FOG_DEFAULT;
    } else if (psyscene_same(key, "PSY_GFX_FOV")) {
        int n = atoi(value);
        s->fov = n >= 75 && n <= 120 ? n : 0;
    } else if (psyscene_same(key, "PSY_GFX_NO_MOTION_BLUR")) {
        s->no_motion_blur = atoi(value) != 0;
    } else {
        return 0;
    }
    return 1;
}

static int psyscene_is_address(uint32_t a) { return a >= 0x10000u && a < 0xfff00000u; }
static uint8_t *psyscene_byte(const PsyGame *g, uint32_t a) { return (uint8_t *)(g->memory + a); }
static uint32_t psyscene_word(const PsyGame *g, uint32_t a) {
    uint32_t v;
    memcpy(&v, (const void *)(g->memory + a), 4);
    return v;
}
static float psyscene_float(const PsyGame *g, uint32_t a) {
    float v;
    memcpy(&v, (const void *)(g->memory + a), 4);
    return v;
}
static void psyscene_put(const PsyGame *g, uint32_t a, float v) { memcpy((void *)(g->memory + a), &v, 4); }

static float psyscene_least(float a, float b) { return a < b ? a : b; }

/* Props and grass that stop when they're far away: the squares of two distances in EFreezeManager. */
static void psyscene_freeze(const PsyGame *g, float further) {
    PsyScene *s = &g_psy_scene;
    uint32_t manager = g->freeze_manager ? psyscene_word(g, g->app + g->freeze_manager) : 0;
    float thaw, freeze;
    if (further <= 1.01f || !psyscene_is_address(manager)) return;
    thaw = psyscene_float(g, manager + 0x44);
    freeze = psyscene_float(g, manager + 0x48);
    if (!(thaw > 1.0f && freeze > 1.0f && freeze < 1.0e11f)) return;
    if (manager == s->freeze_seen && fabsf(thaw - s->thaw) <= 10.0f && fabsf(freeze - s->freeze) <= 10.0f) return;
    s->freeze_seen = manager;
    s->thaw = psyscene_least(thaw * further * further, 1.0e11f);
    s->freeze = psyscene_least(freeze * further * further, 1.0e11f);
    psyscene_put(g, manager + 0x44, s->thaw);
    psyscene_put(g, manager + 0x48, s->freeze);
}

/* How small something can get before it fades out: +0x50 where that starts, +0x54 where it's gone. */
static void psyscene_details(const PsyGame *g, uint32_t scene, float further) {
    PsyScene *s = &g_psy_scene;
    float most = psyscene_float(g, scene + 0x50), least = psyscene_float(g, scene + 0x54);
    if (further <= 1.01f && s->lod == PSY_LOD_DEFAULT) return;
    if (!(most > 0.002f && most <= 1.0f)) return;
    if (scene == s->cull_scene && fabsf(most - s->cull_max) <= 0.0005f && fabsf(least - s->cull_min) <= 0.0005f) return;
    if (s->lod == PSY_LOD_MAX) {
        most = 0.001f;
        least = 0.0f;
    } else {
        most /= further;
        least /= further;
        if (most < 0.001f) most = 0.001f;
        if (least >= most) least = most * 0.5f;
    }
    s->cull_scene = scene;
    s->cull_max = most;
    s->cull_min = least;
    psyscene_put(g, scene + 0x50, most);
    psyscene_put(g, scene + 0x54, least);
}

/* +0x1c on or off, +0x2c where it starts, +0x30 where nothing else is seen. */
static void psyscene_fog(const PsyGame *g, uint32_t scene) {
    PsyScene *s = &g_psy_scene;
    float start = psyscene_float(g, scene + 0x2c), end = psyscene_float(g, scene + 0x30);
    float further = s->fog == PSY_FOG_MINIMAL ? 4.0f : 2.0f;
    if (s->fog == PSY_FOG_OFF) *psyscene_byte(g, scene + 0x1c) = 0;
    if (s->fog == PSY_FOG_DEFAULT || !*psyscene_byte(g, scene + 0x1c)) return;
    if (!(end > start && end > 10.0f && end < 500000.0f)) return;
    if (scene == s->fog_scene && fabsf(end - s->fog_far) <= 1.0f && fabsf(start - s->fog_near) <= 1.0f) return;
    end = psyscene_least(end * further, 1000000.0f);
    start = psyscene_least(start * further, end * 0.8f);
    s->fog_scene = scene;
    s->fog_near = start;
    s->fog_far = end;
    psyscene_put(g, scene + 0x2c, start);
    psyscene_put(g, scene + 0x30, end);
}

/* Returns the scene, or 0 when there's none yet. */
static uint32_t psyscene_apply(const PsyGame *g) {
    static const float lod_bias[] = {0.0f, -2000.0f, -5000.0f, -100000.0f};
    static const float lod_distance[] = {1.0f, 2.0f, 3.0f, 4.0f};
    PsyScene *s = &g_psy_scene;
    uint32_t manager, scene, camera;
    float further = s->draw_distance > lod_distance[s->lod] ? s->draw_distance : lod_distance[s->lod];

    /* CameraChannel +0x14 is how early simpler models take over */
    if (s->lod != PSY_LOD_DEFAULT && g->camera_channel) {
        uint32_t channel = g->camera_channel(g->app);
        if (psyscene_is_address(channel)) psyscene_put(g, channel + 0x14, lod_bias[s->lod]);
    }
    /* Only the camera of normal play, which has 104 degrees */
    if (s->fov && g->camera && g->fov && g->set_fov) {
        camera = g->camera(g->app);
        if (psyscene_is_address(camera) && fabsf(g->fov(camera) - 104.0f) < 1.5f) {
            g->set_fov(camera, (float)s->fov);
            *psyscene_byte(g, camera + 0x530) |= 1u;
        }
    }
    psyscene_freeze(g, further);

    manager = psyscene_word(g, g->app + g->scene_manager);
    scene = psyscene_is_address(manager) ? psyscene_word(g, manager) : 0;
    if (!psyscene_is_address(scene)) return 0;

    if (s->draw_distance > 1.01f) {
        float far_z = psyscene_float(g, scene + 0x0c);
        if (far_z > 10.0f && far_z < 900000.0f && (scene != s->far_scene || fabsf(far_z - s->far_z) > 1.0f)) {
            s->far_scene = scene;
            s->far_z = psyscene_least(far_z * s->draw_distance, 1000000.0f);
            psyscene_put(g, scene + 0x0c, s->far_z);
        }
    }
    /* Simpler shaders for things that are far away */
    if (s->lod == PSY_LOD_ULTRA || s->lod == PSY_LOD_MAX) *psyscene_byte(g, scene + 0x15c) = 0;
    psyscene_details(g, scene, further);
    psyscene_fog(g, scene);
    if (s->no_motion_blur) *psyscene_byte(g, scene + 0xec) = 0;
    return scene;
}

#endif
