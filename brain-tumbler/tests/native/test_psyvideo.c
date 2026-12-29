#include <assert.h>
#include <math.h>
#include <stdio.h>

#include "../../native/shared/psyvideo.h"

static int near_f(float a, float b) {
    return fabsf(a - b) < 0.01f;
}

int main(void) {
    /* 16:9 display (1920x1080) -> centered 4:3 pillarbox (1440x1080 at x=240) */
    PsyVideoRect r = psyvideo_pillarbox_4x3(1920, 1080);
    assert(near_f(r.x, 240.0f) && near_f(r.y, 0.0f) && near_f(r.w, 1440.0f) && near_f(r.h, 1080.0f));

    /* 16:10 display (1280x800, Steam Deck) -> centered 4:3 pillarbox */
    r = psyvideo_pillarbox_4x3(1280, 800);
    assert(near_f(r.y, 0.0f) && near_f(r.h, 800.0f) && near_f(r.w, 1066.67f) && near_f(r.x, 106.67f));

    /* 4:3 display (1024x768) -> full screen, no bars */
    r = psyvideo_pillarbox_4x3(1024, 768);
    assert(near_f(r.x, 0.0f) && near_f(r.y, 0.0f) && near_f(r.w, 1024.0f) && near_f(r.h, 768.0f));

    /* Taller than 4:3 (1000x1000) -> centered letterbox (1000x750 at y=125) */
    r = psyvideo_pillarbox_4x3(1000, 1000);
    assert(near_f(r.x, 0.0f) && near_f(r.y, 125.0f) && near_f(r.w, 1000.0f) && near_f(r.h, 750.0f));

    /* Invalid inputs -> safe fallback to viewport */
    r = psyvideo_fit_rect(1280, 720, 0, 0);
    assert(near_f(r.x, 0.0f) && near_f(r.y, 0.0f) && near_f(r.w, 1280.0f) && near_f(r.h, 720.0f));

    printf("test_psyvideo OK\n");
    return 0;
}
