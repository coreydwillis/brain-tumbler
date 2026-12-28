/* Draws psyframerate.h's number over the game's picture with OpenGL 2.1, on Linux and macOS.
 *
 * Everything the game had set is put back, the way multiplayer's overlay does it (src/ui/gl_hud_overlay.h). */
#ifndef PSYFRAMERATE_GL_H
#define PSYFRAMERATE_GL_H

#include <stdint.h>
#include <string.h>
#include <time.h>
#include "psyframerate.h"

typedef struct {
    const unsigned char *(*GetString)(unsigned int name);
    void (*GetIntegerv)(unsigned int name, int *out);
    void (*GetFloatv)(unsigned int name, float *out);
    void (*Enable)(unsigned int what);
    void (*Disable)(unsigned int what);
    void (*PushAttrib)(unsigned int bits);
    void (*PopAttrib)(void);
    void (*MatrixMode)(unsigned int mode);
    void (*PushMatrix)(void);
    void (*PopMatrix)(void);
    void (*LoadIdentity)(void);
    void (*LoadMatrixf)(const float *matrix);
    void (*Ortho)(double left, double right, double bottom, double top, double near_z, double far_z);
    void (*BlendFunc)(unsigned int source, unsigned int target);
    void (*ColorMask)(unsigned char r, unsigned char g, unsigned char b, unsigned char a);
    void (*PolygonMode)(unsigned int face, unsigned int mode);
    void (*Color4f)(float r, float g, float b, float a);
    void (*Begin)(unsigned int mode);
    void (*End)(void);
    void (*Vertex2f)(float x, float y);
    /* Newer than OpenGL 1.1, so these can be missing */
    void (*UseProgram)(unsigned int program);
    void (*ActiveTexture)(unsigned int unit);
    void (*BlendEquation)(unsigned int mode);
} PsyFpsGl;

typedef void *(*PsyFpsFind)(const char *name);

static PsyFpsGl g_psyfps_gl;
static int g_psyfps_gl_state = 0; /* 1 ready, -1 can't draw */
static int g_psyfps_vertex_program = 0, g_psyfps_fragment_program = 0, g_psyfps_rectangles = 0;
static int g_psyfps_units = 1;

static int psyfps_gl_ready(PsyFpsFind find) {
    PsyFpsGl *gl = &g_psyfps_gl;
    const char *extensions;
    if (g_psyfps_gl_state) return g_psyfps_gl_state > 0;
    g_psyfps_gl_state = -1;
#define PSYFPS_FIND(field) *(void **)(void *)&gl->field = find("gl" #field)
#define PSYFPS_NEED(field) PSYFPS_FIND(field); if (!gl->field) return 0
    PSYFPS_NEED(GetString); PSYFPS_NEED(GetIntegerv); PSYFPS_NEED(GetFloatv); PSYFPS_NEED(Enable);
    PSYFPS_NEED(Disable); PSYFPS_NEED(PushAttrib); PSYFPS_NEED(PopAttrib); PSYFPS_NEED(MatrixMode);
    PSYFPS_NEED(PushMatrix); PSYFPS_NEED(PopMatrix); PSYFPS_NEED(LoadIdentity); PSYFPS_NEED(LoadMatrixf);
    PSYFPS_NEED(Ortho); PSYFPS_NEED(BlendFunc); PSYFPS_NEED(ColorMask); PSYFPS_NEED(PolygonMode);
    PSYFPS_NEED(Color4f); PSYFPS_NEED(Begin); PSYFPS_NEED(End); PSYFPS_NEED(Vertex2f);
    PSYFPS_FIND(UseProgram); PSYFPS_FIND(ActiveTexture); PSYFPS_FIND(BlendEquation);
#undef PSYFPS_NEED
#undef PSYFPS_FIND
    extensions = (const char *)gl->GetString(0x1F03 /* GL_EXTENSIONS */);
    if (!extensions) return 0;
    g_psyfps_vertex_program = strstr(extensions, "GL_ARB_vertex_program") != NULL;
    g_psyfps_fragment_program = strstr(extensions, "GL_ARB_fragment_program") != NULL;
    g_psyfps_rectangles = strstr(extensions, "_texture_rectangle") != NULL;
    if (gl->ActiveTexture) gl->GetIntegerv(0x84E2 /* GL_MAX_TEXTURE_UNITS */, &g_psyfps_units);
    if (g_psyfps_units < 1) g_psyfps_units = 1;
    if (g_psyfps_units > 8) g_psyfps_units = 8;
    g_psyfps_gl_state = 1;
    return 1;
}

static void psyfps_gl_draw(PsyFpsFind find, int fps) {
    static PsyRect rects[PSYFPS_MAX_RECTS];
    PsyFpsGl *gl = &g_psyfps_gl;
    int screen[4] = {0, 0, 0, 0}, program = 0, unit = 0, count, i;
    float projection[16];

    if (fps <= 0 || !psyfps_gl_ready(find)) return;
    gl->GetIntegerv(0x0BA2 /* GL_VIEWPORT */, screen);
    count = psyfps_rects(rects, fps, screen[2], screen[3]);
    if (count == 0) return;

    if (gl->UseProgram) {
        gl->GetIntegerv(0x8B8D /* GL_CURRENT_PROGRAM */, &program);
        if (program) gl->UseProgram(0);
    }
    if (gl->ActiveTexture) gl->GetIntegerv(0x84E0 /* GL_ACTIVE_TEXTURE */, &unit);
    gl->PushAttrib(0x000FFFFF /* GL_ALL_ATTRIB_BITS */);
    for (i = g_psyfps_units - 1; i >= 0; i--) {
        if (gl->ActiveTexture) gl->ActiveTexture(0x84C0u /* GL_TEXTURE0 */ + (unsigned int)i);
        gl->Disable(0x0DE0 /* GL_TEXTURE_1D */);
        gl->Disable(0x0DE1 /* GL_TEXTURE_2D */);
        gl->Disable(0x806F /* GL_TEXTURE_3D */);
        gl->Disable(0x8513 /* GL_TEXTURE_CUBE_MAP */);
        if (g_psyfps_rectangles) gl->Disable(0x84F5 /* GL_TEXTURE_RECTANGLE */);
    }
    if (g_psyfps_vertex_program) gl->Disable(0x8620 /* GL_VERTEX_PROGRAM_ARB */);
    if (g_psyfps_fragment_program) gl->Disable(0x8804 /* GL_FRAGMENT_PROGRAM_ARB */);
    gl->Disable(0x0B71 /* GL_DEPTH_TEST */);
    gl->Disable(0x0B44 /* GL_CULL_FACE */);
    gl->Disable(0x0C11 /* GL_SCISSOR_TEST */);
    gl->Disable(0x0B50 /* GL_LIGHTING */);
    gl->Disable(0x0B60 /* GL_FOG */);
    gl->Disable(0x0B90 /* GL_STENCIL_TEST */);
    gl->Disable(0x0BC0 /* GL_ALPHA_TEST */);
    gl->Disable(0x0BF2 /* GL_COLOR_LOGIC_OP */);
    gl->Disable(0x809E /* GL_SAMPLE_ALPHA_TO_COVERAGE */);
    gl->Enable(0x0BE2 /* GL_BLEND */);
    if (gl->BlendEquation) gl->BlendEquation(0x8006 /* GL_FUNC_ADD */);
    gl->BlendFunc(0x0302 /* GL_SRC_ALPHA */, 0x0303 /* GL_ONE_MINUS_SRC_ALPHA */);
    gl->ColorMask(1, 1, 1, 1);
    gl->PolygonMode(0x0408 /* GL_FRONT_AND_BACK */, 0x1B02 /* GL_FILL */);

    /* OpenGL promises room for only 2 projection matrices, and the game may use both */
    gl->GetFloatv(0x0BA7 /* GL_PROJECTION_MATRIX */, projection);
    gl->MatrixMode(0x1701 /* GL_PROJECTION */);
    gl->LoadIdentity();
    gl->Ortho(0.0, (double)screen[2], (double)screen[3], 0.0, -1.0, 1.0);
    gl->MatrixMode(0x1700 /* GL_MODELVIEW */);
    gl->PushMatrix();
    gl->LoadIdentity();

    gl->Begin(0x0007 /* GL_QUADS */);
    for (i = 0; i < count; i++) {
        if (i == 0) gl->Color4f(0.04f, 0.05f, 0.11f, 0.72f);
        else if (i == 1) gl->Color4f(1.0f, 1.0f, 1.0f, 1.0f);
        gl->Vertex2f(rects[i].left, rects[i].top);
        gl->Vertex2f(rects[i].right, rects[i].top);
        gl->Vertex2f(rects[i].right, rects[i].bottom);
        gl->Vertex2f(rects[i].left, rects[i].bottom);
    }
    gl->End();

    gl->PopMatrix();
    gl->MatrixMode(0x1701 /* GL_PROJECTION */);
    gl->LoadMatrixf(projection);
    gl->PopAttrib(); /* the matrix mode too */
    if (gl->ActiveTexture) gl->ActiveTexture((unsigned int)unit);
    if (program) gl->UseProgram((unsigned int)program);
}

/* Counts a frame that's about to be shown, and draws the number on it */
static void psyfps_gl_frame(PsyFpsFind find) {
    static PsyFramerate rate;
    static uintptr_t usual_stack;
    const uintptr_t here = (uintptr_t)&find;
    struct timespec now;
    int fps;
    clock_gettime(CLOCK_MONOTONIC, &now);
    fps = psyfps_frame(&rate, (double)now.tv_sec + (double)now.tv_nsec / 1e9);

    /* A script's own movie draws from that script's stack of 24 KB, which may not have room for more OpenGL
     * calls. The number waits for the next frame after it, see src/core/frame_stack.h. */
    if (!usual_stack) usual_stack = here;
    if ((here > usual_stack ? here - usual_stack : usual_stack - here) >= 16u * 1024 * 1024) return;
    psyfps_gl_draw(find, fps);
}

#endif
