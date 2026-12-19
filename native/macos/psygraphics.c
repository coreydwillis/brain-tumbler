/*
 * libpsygraphics.dylib: Optional macOS runtime graphics enhancer for Psychonauts (2005).
 *
 * Loaded via DYLD_INSERT_LIBRARIES only when enhanced graphics options are enabled
 * in Psychonauts Launcher. Uses standard macOS OpenGL interposing (DYLD_INTERPOSE)
 * so all hooks work without hardcoded struct offsets across Intel and Rosetta 2.
 */
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl.h>
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_TEXTURE_FILTER_CONTROL
#define GL_TEXTURE_FILTER_CONTROL 0x8500
#endif
#ifndef GL_TEXTURE_LOD_BIAS
#define GL_TEXTURE_LOD_BIAS 0x8501
#endif
#ifndef GL_SAMPLE_ALPHA_TO_COVERAGE
#define GL_SAMPLE_ALPHA_TO_COVERAGE 0x809E
#endif

#define DYLD_INTERPOSE(_replacement, _replacee) \
    __attribute__((used)) static struct { const void *replacement; const void *replacee; } \
    _interpose_##_replacee __attribute__((section("__DATA,__interpose"))) = { \
        (const void *)(unsigned long)&_replacement, \
        (const void *)(unsigned long)&_replacee \
    };

enum FogMode {
    FOG_DEFAULT = 0,
    FOG_FAR = 1,
    FOG_MINIMAL = 2,
    FOG_OFF = 3,
};

static int   g_initialized = 0;
static float g_draw_dist_scale = 1.0f;
static int   g_fog_mode = FOG_DEFAULT;
static int   g_af_level = 0;
static float g_mip_bias = 0.0f;
static int   g_fov_override = 0;
static int   g_blur_quality = 1;
static int   g_shadow_res = 1;
static int   g_alpha_to_cov = 0;
static int   g_trilinear = 0;
static int   g_no_bloom = 0;
static int   g_no_motion_blur = 0;
static int   g_no_distortion = 0;
static int   g_cam_no_auto_level = 0;
static int   g_cam_no_auto_level_patched = 0;

static int   g_logged_first_frame = 0;
static int   g_blur_tex_upscaled = 0;
static int   g_shadow_tex_upscaled = 0;

static void write_diag_log(const char *msg, int truncate) {
    const char *home = getenv("HOME");
    if (!home || !*home) return;
    char path[512];
    snprintf(path, sizeof(path), "%s/Library/Application Support/Psychonauts/psygraphics.log", home);
    FILE *fp = fopen(path, truncate ? "w" : "a");
    if (!fp) return;
    fputs(msg, fp);
    fclose(fp);
}

static int patch_x64_ret(void *target) {
    if (!target) return 0;
#if defined(__x86_64__)
    const uint8_t *p = (const uint8_t *)target;
    /* Standard x86_64 prologue: push rbp; mov rbp, rsp (55 48 89 E5) */
    if (p[0] != 0x55 || p[1] != 0x48 || p[2] != 0x89 || p[3] != 0xE5) return 0;
    long page_sz = sysconf(_SC_PAGESIZE);
    if (page_sz <= 0) page_sz = 4096;
    uintptr_t page_start = (uintptr_t)target & ~(uintptr_t)(page_sz - 1);
    if (mprotect((void *)page_start, (size_t)page_sz, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) {
        return 0;
    }
    *(uint8_t *)target = 0xC3;
    mprotect((void *)page_start, (size_t)page_sz, PROT_READ | PROT_EXEC);
    return 1;
#else
    (void)target;
    return 0;
#endif
}

__attribute__((constructor))
static void psygraphics_init(void) {
    if (g_initialized) return;
    g_initialized = 1;

    const char *v;
    v = getenv("PSY_GFX_DRAW_DIST");
    if (v && *v) {
        float f = strtof(v, NULL);
        if (f >= 1.0f && f <= 4.0f) g_draw_dist_scale = f;
    }

    v = getenv("PSY_GFX_FOG");
    if (v) {
        if (strcmp(v, "off") == 0) g_fog_mode = FOG_OFF;
        else if (strcmp(v, "minimal") == 0) g_fog_mode = FOG_MINIMAL;
        else if (strcmp(v, "far") == 0) g_fog_mode = FOG_FAR;
    }

    v = getenv("PSY_GFX_AF");
    if (v && *v) {
        int n = atoi(v);
        if (n == 2 || n == 4 || n == 8 || n == 16) g_af_level = n;
    }

    v = getenv("PSY_GFX_MIP_BIAS");
    if (v && *v) {
        float f = strtof(v, NULL);
        if (f >= -2.0f && f <= 1.0f) g_mip_bias = f;
    }

    v = getenv("PSY_GFX_FOV");
    if (v && *v) {
        int n = atoi(v);
        if (n >= 75 && n <= 120) g_fov_override = n;
    }

    v = getenv("PSY_GFX_BLUR_QUALITY");
    if (v && *v) {
        int n = atoi(v);
        if (n == 2 || n == 4 || n == 8) g_blur_quality = n;
    }

    v = getenv("PSY_GFX_SHADOW_RES");
    if (v && *v) {
        int n = atoi(v);
        if (n == 2 || n == 4 || n == 8) g_shadow_res = n;
    }

    v = getenv("PSY_GFX_ALPHA_TO_COV");
    if (v && *v) g_alpha_to_cov = (atoi(v) != 0) ? 1 : 0;

    v = getenv("PSY_GFX_TRILINEAR");
    if (v && *v) g_trilinear = (atoi(v) != 0) ? 1 : 0;

    v = getenv("PSY_GFX_NO_BLOOM");
    if (v && *v) g_no_bloom = (atoi(v) != 0) ? 1 : 0;

    v = getenv("PSY_GFX_NO_MOTION_BLUR");
    if (v && *v) g_no_motion_blur = (atoi(v) != 0) ? 1 : 0;

    v = getenv("PSY_GFX_NO_DISTORTION");
    if (v && *v) g_no_distortion = (atoi(v) != 0) ? 1 : 0;

    v = getenv("PSY_CAM_NO_AUTO_LEVEL");
    if (v && *v) g_cam_no_auto_level = (atoi(v) != 0) ? 1 : 0;

    /* Optional symbol-based post-processing toggles (applied only if symbol is exported) */
    patch_x64_ret(dlsym(RTLD_DEFAULT, "_ZN19EGameTextureManager18AutoReduceTexturesEj"));
    if (g_no_bloom) {
        patch_x64_ret(dlsym(RTLD_DEFAULT, "_ZN7GameApp19renderGlareToScreenEPK5EVec2S2_"));
    }
    if (g_no_motion_blur) {
        patch_x64_ret(dlsym(RTLD_DEFAULT, "_ZN7GameApp24renderMotionBlurToScreenEv"));
    }
    if (g_no_distortion) {
        patch_x64_ret(dlsym(RTLD_DEFAULT, "_ZN7GameApp25renderPsychedelicToScreenEv"));
        patch_x64_ret(dlsym(RTLD_DEFAULT, "_ZN7GameApp23ApplyDistortionToScreenEjfRK5EVec3P5ERect"));
    }
#if defined(__x86_64__)
    if (g_cam_no_auto_level) {
        void *fn = dlsym(RTLD_DEFAULT, "_ZN7ECamera17UpdateChaseCameraEPK5Inputf");
        if (fn) {
            /* Match andb $0xfb, 0xa38(%reg) (80 a0..a7 38 0a 00 00 fb) if present */
            uint8_t *code = (uint8_t *)fn;
            for (size_t i = 0; i < 0x2500; i++) {
                if (code[i] == 0x80 && (code[i + 1] >= 0xA0 && code[i + 1] <= 0xA7) &&
                    code[i + 2] == 0x38 && code[i + 3] == 0x0A &&
                    code[i + 4] == 0x00 && code[i + 5] == 0x00 && code[i + 6] == 0xFB) {
                    uint8_t *imm = code + i + 6;
                    long page_sz = sysconf(_SC_PAGESIZE);
                    if (page_sz <= 0) page_sz = 4096;
                    uintptr_t page_start = (uintptr_t)imm & ~(uintptr_t)(page_sz - 1);
                    if (mprotect((void *)page_start, (size_t)page_sz, PROT_READ | PROT_WRITE | PROT_EXEC) == 0) {
                        *imm = 0xFF;
                        mprotect((void *)page_start, (size_t)page_sz, PROT_READ | PROT_EXEC);
                        g_cam_no_auto_level_patched = 1;
                    }
                    break;
                }
            }
        }
    }
#endif

    char buf[512];
    snprintf(
        buf, sizeof(buf),
        "[psygraphics-macos] loaded pid=%d draw_dist=%.2f fog=%d af=%d mip_bias=%.2f fov=%d blur=%dx shadow_res=%dx a2c=%d trilin=%d no_bloom=%d no_mblur=%d no_distort=%d cam_no_autolevel=%d(%d)\n",
        (int)getpid(), g_draw_dist_scale, g_fog_mode, g_af_level, g_mip_bias,
        g_fov_override, g_blur_quality, g_shadow_res, g_alpha_to_cov, g_trilinear,
        g_no_bloom, g_no_motion_blur, g_no_distortion,
        g_cam_no_auto_level, g_cam_no_auto_level_patched
    );
    write_diag_log(buf, 1);
}

static void psy_glTexParameteri(GLenum target, GLenum pname, GLint param) {
    if (g_trilinear && pname == GL_TEXTURE_MIN_FILTER && param == GL_LINEAR_MIPMAP_NEAREST) {
        param = GL_LINEAR_MIPMAP_LINEAR;
    }
    glTexParameteri(target, pname, param);
    if (g_af_level > 0 && target == GL_TEXTURE_2D && pname == GL_TEXTURE_MIN_FILTER) {
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, (GLfloat)g_af_level);
    }
}

static void psy_glEnable(GLenum cap) {
    if (g_fog_mode == FOG_OFF && cap == GL_FOG) {
        return;
    }
    glEnable(cap);
    if (g_alpha_to_cov && cap == GL_ALPHA_TEST) {
        glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    }
}

static void psy_glDisable(GLenum cap) {
    glDisable(cap);
    if (g_alpha_to_cov && cap == GL_ALPHA_TEST) {
        glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    }
}

static void psy_glFogf(GLenum pname, GLfloat param) {
    if ((g_fog_mode == FOG_FAR || g_fog_mode == FOG_MINIMAL) &&
        (pname == GL_FOG_START || pname == GL_FOG_END)) {
        float mult = (g_fog_mode == FOG_MINIMAL) ? 4.0f : 2.0f;
        param *= mult;
    }
    glFogf(pname, param);
}

static void psy_glTexImage2D(
    GLenum target, GLint level, GLint internalformat,
    GLsizei width, GLsizei height, GLint border,
    GLenum format, GLenum type, const GLvoid *pixels
) {
    /* Only upscale render-target allocations (level 0 with NULL pixel data) */
    if (target == GL_TEXTURE_2D && level == 0 && pixels == NULL) {
        if (g_shadow_res > 1 && ((width == 128 && height == 128) || (width == 64 && height == 64))) {
            GLsizei nw = width * g_shadow_res;
            GLsizei nh = height * g_shadow_res;
            if (nw > 2048) nw = 2048;
            if (nh > 2048) nh = 2048;
            width = nw;
            height = nh;
            g_shadow_tex_upscaled++;
        } else if (g_blur_quality > 1 &&
                   ((width == 160 && height == 120) || (width == 320 && height == 240) ||
                    (width == 256 && height == 256) || (width == 80 && height == 60) ||
                    (width == 32 && height == 32))) {
            GLsizei nw = width * g_blur_quality;
            GLsizei nh = height * g_blur_quality;
            if (nw > 2560) {
                nh = (nh * 2560) / nw;
                nw = 2560;
            }
            if (nh > 2560) {
                nw = (nw * 2560) / nh;
                nh = 2560;
            }
            width = nw;
            height = nh;
            g_blur_tex_upscaled++;
        }
    }
    glTexImage2D(target, level, internalformat, width, height, border, format, type, pixels);
}

static void psy_glLoadMatrixf(const GLfloat *m) {
    if (m && (g_draw_dist_scale > 1.01f || (g_fov_override >= 75 && g_fov_override <= 120))) {
        GLint mode = 0;
        glGetIntegerv(GL_MATRIX_MODE, &mode);
        /* Detect standard perspective projection matrix (m[11] == -1, m[15] == 0) */
        if (mode == GL_PROJECTION && fabsf(m[11] + 1.0f) < 0.001f && fabsf(m[15]) < 0.001f &&
            m[0] > 0.1f && m[5] > 0.3f && m[5] < 4.0f) {
            GLfloat copy[16];
            memcpy(copy, m, sizeof(copy));

            if (g_fov_override >= 75 && g_fov_override <= 120) {
                float cur_hfov = 2.0f * atanf(1.0f / copy[0]) * (180.0f / 3.14159265f);
                if (cur_hfov > 70.0f && cur_hfov < 115.0f) {
                    float aspect = copy[5] / copy[0];
                    float rad = ((float)g_fov_override * 0.5f) * (3.14159265f / 180.0f);
                    float new_x = 1.0f / tanf(rad);
                    copy[0] = new_x;
                    copy[5] = new_x * aspect;
                }
            }

            if (g_draw_dist_scale > 1.01f && copy[10] < -1.0f && copy[14] < 0.0f) {
                float denom = copy[10] - 1.0f;
                float n = copy[14] / denom;
                float f = copy[14] / (copy[10] + 1.0f);
                if (n > 0.01f && f > n * 2.0f && f < 500000.0f) {
                    float nf = f * g_draw_dist_scale;
                    if (nf > 1000000.0f) nf = 1000000.0f;
                    copy[10] = -(nf + n) / (nf - n);
                    copy[14] = -(2.0f * nf * n) / (nf - n);
                }
            }

            glLoadMatrixf(copy);
            return;
        }
    }
    glLoadMatrixf(m);
}

static CGLError psy_CGLFlushDrawable(CGLContextObj ctx) {
    if (fabsf(g_mip_bias) > 0.01f) {
        glTexEnvf(GL_TEXTURE_FILTER_CONTROL, GL_TEXTURE_LOD_BIAS, g_mip_bias);
    }
    if (!g_logged_first_frame) {
        g_logged_first_frame = 1;
        char buf[256];
        snprintf(
            buf, sizeof(buf),
            "[psygraphics-macos] first frame active: blurTex=%d shadowTex=%d\n",
            g_blur_tex_upscaled, g_shadow_tex_upscaled
        );
        write_diag_log(buf, 0);
    }
    return CGLFlushDrawable(ctx);
}

DYLD_INTERPOSE(psy_glTexParameteri, glTexParameteri)
DYLD_INTERPOSE(psy_glEnable, glEnable)
DYLD_INTERPOSE(psy_glDisable, glDisable)
DYLD_INTERPOSE(psy_glFogf, glFogf)
DYLD_INTERPOSE(psy_glTexImage2D, glTexImage2D)
DYLD_INTERPOSE(psy_glLoadMatrixf, glLoadMatrixf)
DYLD_INTERPOSE(psy_CGLFlushDrawable, CGLFlushDrawable)
