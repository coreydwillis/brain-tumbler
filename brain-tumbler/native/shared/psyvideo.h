/*
 * Aspect-preserving viewport rectangle math for prerendered 4:3 Bink videos.
 * GameApp::playVideoBink draws UVs (0,0)-(1,1) across the full viewport, which
 * stretches 640x480 videos horizontally on widescreen displays.
 */
#ifndef PSYVIDEO_H
#define PSYVIDEO_H

typedef struct PsyVideoRect {
    float x;
    float y;
    float w;
    float h;
} PsyVideoRect;

/*
 * Computes a centered destination rectangle inside (vp_w, vp_h) that preserves
 * the aspect ratio of (vid_w, vid_h) without cropping or stretching.
 * On invalid inputs, falls back to the full viewport.
 */
static inline PsyVideoRect psyvideo_fit_rect(int vp_w, int vp_h, int vid_w, int vid_h) {
    PsyVideoRect r;
    float vp_aspect, vid_aspect;
    if (vp_w <= 0 || vp_h <= 0 || vid_w <= 0 || vid_h <= 0) {
        r.x = 0.0f;
        r.y = 0.0f;
        r.w = vp_w > 0 ? (float)vp_w : 0.0f;
        r.h = vp_h > 0 ? (float)vp_h : 0.0f;
        return r;
    }
    vp_aspect = (float)vp_w / (float)vp_h;
    vid_aspect = (float)vid_w / (float)vid_h;
    if (vp_aspect > vid_aspect) {
        /* Pillarbox: black bars on left and right */
        r.h = (float)vp_h;
        r.w = r.h * vid_aspect;
        r.x = ((float)vp_w - r.w) * 0.5f;
        r.y = 0.0f;
    } else if (vp_aspect < vid_aspect) {
        /* Letterbox: black bars on top and bottom */
        r.w = (float)vp_w;
        r.h = r.w / vid_aspect;
        r.x = 0.0f;
        r.y = ((float)vp_h - r.h) * 0.5f;
    } else {
        r.x = 0.0f;
        r.y = 0.0f;
        r.w = (float)vp_w;
        r.h = (float)vp_h;
    }
    return r;
}

/* Convenience wrapper for original Psychonauts 640x480 (4:3) prerendered videos. */
static inline PsyVideoRect psyvideo_pillarbox_4x3(int vp_w, int vp_h) {
    return psyvideo_fit_rect(vp_w, vp_h, 640, 480);
}

#endif
