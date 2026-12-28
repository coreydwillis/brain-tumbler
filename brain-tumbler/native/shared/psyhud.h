/*
 * Makes the HUD and menus smaller, and keeps their shape on a wide screen. The game lays its sprites
 * out on a 640 by 480 screen and stretches that to the window.
 */
#ifndef PSYHUD_H
#define PSYHUD_H

#include <math.h>

/* How much narrower sprites have to be on this screen to keep their shape. */
static inline float psyhud_aspect(int width, int height) {
    if (width > 0 && height > 0) {
        float ratio = (4.0f / 3.0f) / ((float)width / (float)height);
        if (ratio > 0.35f && ratio < 0.995f) return ratio;
    }
    return 1.0f;
}

/* Moves the four corners (x, y) of a sprite. Returns 0 for one that covers the screen, which stays. */
static inline int psyhud_scale_sprite(float v[8], float sx, float sy) {
    const float margin_x = 12.0f, margin_y = 10.0f;
    float min_x = v[0], max_x = v[0], min_y = v[1], max_y = v[1];
    float cx, cy, ax, ay;
    int k;
    for (k = 1; k < 4; k++) {
        float x = v[k * 2], y = v[k * 2 + 1];
        if (x < min_x) min_x = x;
        if (x > max_x) max_x = x;
        if (y < min_y) min_y = y;
        if (y > max_y) max_y = y;
    }
    /* Keep full-screen fades, blur overlays, backgrounds, and letterbox bars untouched */
    if ((max_x - min_x > 560.0f && max_y - min_y > 360.0f) || (max_x - min_x > 620.0f && max_y - min_y > 180.0f)) return 0;

    cx = 0.5f * (min_x + max_x);
    cy = 0.5f * (min_y + max_y);
    /* Edge/HUD elements anchor into their nearest screen corner; centered popups scale around center */
    if (cx < 210.0f || cx > 430.0f || cy < 150.0f || cy > 330.0f) {
        ax = cx < 320.0f ? margin_x : 640.0f - margin_x;
        ay = cy < 240.0f ? margin_y : 480.0f - margin_y;
    } else {
        ax = 320.0f;
        ay = 240.0f;
    }
    for (k = 0; k < 4; k++) {
        v[k * 2] = ax + (v[k * 2] - ax) * sx;
        v[k * 2 + 1] = ay + (v[k * 2 + 1] - ay) * sy;
    }
    return 1;
}

#endif
