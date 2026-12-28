/* Show Framerate (PSY_GFX_SHOW_FPS): the counter, and where the number goes.
 *
 * Single player (psygraphics) and multiplayer (src/ui) count with the same functions, so both show the same
 * number. Multiplayer draws it in its own overlay. psygraphics draws the rectangles that psyfps_rects() gives,
 * so nothing here knows about OpenGL or Direct3D. */
#ifndef PSYFRAMERATE_H
#define PSYFRAMERATE_H

#include <stdio.h>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_easy_font.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

/* The number is the average over this long, so it can be read */
#define PSYFPS_SECONDS 0.5
/* A longer wait than this is the game loading or its window hidden, and says nothing about the framerate */
#define PSYFPS_PAUSE 1.0

typedef struct {
    double start;   /* when this average began */
    double last;    /* the last frame, in seconds on a clock that never goes back */
    int frames;     /* since the start */
    int running;    /* there was a frame before */
    int fps;        /* what to show, or 0 while there's no average yet */
} PsyFramerate;

/* Call once for each frame that's shown. Returns the number to show, or 0 for none yet. */
static inline int psyfps_frame(PsyFramerate *f, double now) {
    if (!f->running || now < f->last || now - f->last > PSYFPS_PAUSE) {
        f->running = 1;
        f->start = now;
        f->frames = 0;
    } else {
        f->frames++;
        if (now - f->start >= PSYFPS_SECONDS) {
            f->fps = (int)((double)f->frames / (now - f->start) + 0.5);
            f->start = now;
            f->frames = 0;
        }
    }
    f->last = now;
    return f->fps;
}

static inline const char *psyfps_text(char *out, size_t size, int fps) {
    snprintf(out, size, "%d FPS", fps < 0 ? 0 : fps > 9999 ? 9999 : fps);
    return out;
}

typedef struct {
    float left, top, right, bottom; /* pixels from the top left of the screen */
} PsyRect;

#define PSYFPS_MAX_RECTS 96

/* The same size as multiplayer's overlay at UI Scale 100%, see ui_scale_factor() in src/ui/ui_scale.h */
static inline float psyfps_scale(int screen_w, int screen_h) {
    float scale = (float)screen_h / 720.0f;
    float fits_h = (float)screen_h / 420.0f, fits_w = (float)screen_w / 640.0f;
    float fits = fits_h < fits_w ? fits_h : fits_w;
    if (scale < 0.75f) scale = 0.75f;
    if (scale > 4.0f) scale = 4.0f;
    return scale < fits ? scale : fits;
}

/*
 * The rectangles to fill, given the size of the screen: first the dark box, then the letters. It's in the top
 * left corner, where multiplayer has its status. The game's health is lower, at y = 41 of 480. Letters are made
 * of whole pixels, so they stay sharp. Returns how many there are.
 */
static inline int psyfps_rects(PsyRect *out, int fps, int screen_w, int screen_h) {
    static char quads[PSYFPS_MAX_RECTS * 64]; /* not on the stack: a script's movie draws with only 24 KB */
    char text[16];
    float scale = psyfps_scale(screen_w, screen_h);
    float dot = floorf(scale * 2.0f + 0.5f);
    float margin = floorf(scale * 14.0f + 0.5f);
    float left, top;
    int count, i;

    if (screen_w < 64 || screen_h < 64 || fps <= 0) return 0;
    if (dot < 1.0f) dot = 1.0f;
    psyfps_text(text, sizeof(text), fps);
    count = stb_easy_font_print(0.0f, 0.0f, text, NULL, quads, (int)sizeof(quads) - 64);

    left = margin + floorf(dot * 3.5f); /* the last letter has a dot of space after it */
    top = margin + dot * 3.0f;
    out[0].left = margin;
    out[0].top = margin;
    out[0].right = margin + dot * (float)(stb_easy_font_width(text) + 6);
    out[0].bottom = margin + dot * 13.0f;
    for (i = 0; i < count; i++) {
        const float *first = (const float *)(const void *)(quads + i * 64);         /* top left */
        const float *third = (const float *)(const void *)(quads + i * 64 + 32);    /* bottom right */
        out[i + 1].left = left + dot * first[0];
        out[i + 1].top = top + dot * first[1];
        out[i + 1].right = left + dot * third[0];
        out[i + 1].bottom = top + dot * third[1];
    }
    return count + 1;
}

#endif
