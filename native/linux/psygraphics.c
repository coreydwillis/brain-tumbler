/*
 * libpsygraphics.so: Optional 32-bit Linux runtime graphics enhancer for Psychonauts (2005).
 *
 * Loaded via LD_PRELOAD only when enhanced graphics options are enabled in Psychonauts Launcher.
 * Resolves engine symbols dynamically via dlsym(RTLD_DEFAULT, ...) with zero hardcoded addresses
 * and exits cleanly as a no-op if loaded into any non-Psychonauts process (such as start.sh).
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SDL_GL_MULTISAMPLESAMPLES_ATTR 14
#define GL_TEXTURE_FILTER_CONTROL_ENUM 0x8500u
#define GL_TEXTURE_LOD_BIAS_ENUM       0x8501u

enum LodMode {
    LOD_DEFAULT = 0,
    LOD_EXTENDED = 1,
    LOD_ULTRA = 2,
    LOD_MAX = 3,
};

enum FogMode {
    FOG_DEFAULT = 0,
    FOG_FAR = 1,
    FOG_MINIMAL = 2,
    FOG_OFF = 3,
};

typedef int   (*fn_SDL_GL_SetAttribute)(int attr, int value);
typedef void  (*fn_SDL_GL_SwapBuffers)(void);
typedef void *(*fn_SDL_GL_GetProcAddress)(const char *proc);
typedef void  (*fn_glTexEnvf)(unsigned int target, unsigned int pname, float param);

typedef void *(*fn_GameApp_GetRenderCamera)(void *app);
typedef void *(*fn_GameApp_GetRenderChannel)(void *app);
typedef void *(*fn_GameApp_GetSceneManager)(void *app);
typedef void  (*fn_GameApp_SetAnisotropyLevel)(void *app, float level);
typedef void *(*fn_ESceneManager_GetCurrentScene)(void *mgr);
typedef float (*fn_ECamera_GetViewportFarZ)(void *cam);
typedef void  (*fn_ECamera_SetViewportFarZ)(void *cam, float farz);
typedef float (*fn_ECamera_GetFieldOfView)(void *cam);
typedef void  (*fn_ECamera_SetFieldOfView)(void *cam, float fov, float secs, float a, float b);

static int g_initialized = 0;
static int g_is_psychonauts = 0;

/* Configuration parsed from PSY_GFX_* environment variables */
static int   g_lod_mode = LOD_DEFAULT;
static float g_draw_dist_scale = 1.0f;
static int   g_fog_mode = FOG_DEFAULT;
static int   g_af_level = 0;
static int   g_msaa_samples = 0;
static float g_mip_bias = 0.0f;
static int   g_fov_override = 0;

/* Resolved real SDL / GL functions */
static fn_SDL_GL_SetAttribute   real_SDL_GL_SetAttribute = NULL;
static fn_SDL_GL_SwapBuffers    real_SDL_GL_SwapBuffers = NULL;
static fn_SDL_GL_GetProcAddress real_SDL_GL_GetProcAddress = NULL;
static fn_glTexEnvf             real_glTexEnvf = NULL;

/* Resolved Psychonauts engine symbols */
static void **sym_gGameApp = NULL;
static fn_GameApp_GetRenderCamera        sym_GetRenderCamera = NULL;
static fn_GameApp_GetRenderChannel       sym_GetRenderChannel = NULL;
static fn_GameApp_GetSceneManager        sym_GetSceneManager = NULL;
static fn_GameApp_SetAnisotropyLevel     sym_SetAnisotropyLevel = NULL;
static fn_ESceneManager_GetCurrentScene  sym_GetCurrentScene = NULL;
static fn_ECamera_GetViewportFarZ        sym_GetViewportFarZ = NULL;
static fn_ECamera_SetViewportFarZ        sym_SetViewportFarZ = NULL;
static fn_ECamera_GetFieldOfView         sym_GetFieldOfView = NULL;
static fn_ECamera_SetFieldOfView         sym_SetFieldOfView = NULL;

/* Per-scene / per-camera tracking so multipliers never compound frame-over-frame */
static void *g_last_cam = NULL;
static float g_last_applied_farz = 0.0f;
static void *g_last_fog_scene = NULL;
static float g_last_fog_near = 0.0f;
static float g_last_fog_far = 0.0f;

static void parse_env_config(void) {
    const char *v;

    v = getenv("PSY_GFX_LOD");
    if (v) {
        if (strcmp(v, "max") == 0) g_lod_mode = LOD_MAX;
        else if (strcmp(v, "ultra") == 0) g_lod_mode = LOD_ULTRA;
        else if (strcmp(v, "extended") == 0) g_lod_mode = LOD_EXTENDED;
        else g_lod_mode = LOD_DEFAULT;
    }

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
        else g_fog_mode = FOG_DEFAULT;
    }

    v = getenv("PSY_GFX_AF");
    if (v && *v) {
        int n = atoi(v);
        if (n == 2 || n == 4 || n == 8 || n == 16) g_af_level = n;
    }

    v = getenv("PSY_GFX_MSAA");
    if (v && *v) {
        int n = atoi(v);
        if (n == 2 || n == 4 || n == 8) g_msaa_samples = n;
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
}

static void init_once(void) {
    if (g_initialized) return;
    g_initialized = 1;

    parse_env_config();

    real_SDL_GL_SetAttribute = (fn_SDL_GL_SetAttribute)dlsym(RTLD_NEXT, "SDL_GL_SetAttribute");
    real_SDL_GL_SwapBuffers = (fn_SDL_GL_SwapBuffers)dlsym(RTLD_NEXT, "SDL_GL_SwapBuffers");
    real_SDL_GL_GetProcAddress = (fn_SDL_GL_GetProcAddress)dlsym(RTLD_NEXT, "SDL_GL_GetProcAddress");

    sym_gGameApp = (void **)dlsym(RTLD_DEFAULT, "gGameApp");
    if (!sym_gGameApp) {
        g_is_psychonauts = 0;
        return;
    }
    g_is_psychonauts = 1;

    sym_GetRenderCamera    = (fn_GameApp_GetRenderCamera)dlsym(RTLD_DEFAULT, "_ZN7GameApp15GetRenderCameraEv");
    sym_GetRenderChannel   = (fn_GameApp_GetRenderChannel)dlsym(RTLD_DEFAULT, "_ZN7GameApp16GetRenderChannelEv");
    sym_GetSceneManager    = (fn_GameApp_GetSceneManager)dlsym(RTLD_DEFAULT, "_ZN7GameApp15GetSceneManagerEv");
    sym_SetAnisotropyLevel = (fn_GameApp_SetAnisotropyLevel)dlsym(RTLD_DEFAULT, "_ZN7GameApp18SetAnisotropyLevelEf");
    sym_GetCurrentScene    = (fn_ESceneManager_GetCurrentScene)dlsym(RTLD_DEFAULT, "_ZN13ESceneManager15GetCurrentSceneEv");
    sym_GetViewportFarZ    = (fn_ECamera_GetViewportFarZ)dlsym(RTLD_DEFAULT, "_ZN7ECamera15GetViewportFarZEv");
    sym_SetViewportFarZ    = (fn_ECamera_SetViewportFarZ)dlsym(RTLD_DEFAULT, "_ZN7ECamera15SetViewportFarZEf");
    sym_GetFieldOfView     = (fn_ECamera_GetFieldOfView)dlsym(RTLD_DEFAULT, "_ZN7ECamera14GetFieldOfViewEv");
    sym_SetFieldOfView     = (fn_ECamera_SetFieldOfView)dlsym(RTLD_DEFAULT, "_ZN7ECamera14SetFieldOfViewEffff");
}

static void apply_frame_enhancements(void) {
    if (!g_is_psychonauts || !sym_gGameApp) return;
    void *app = *sym_gGameApp;
    if (!app) return;

    /* 1. Mesh LOD / Object Detail Distance (EMesh::GetLODForCamera) */
    if (g_lod_mode == LOD_MAX) {
        /* GameApp + 0xf0 = m_iForceLOD (1 = highest polygon detail LOD 1) */
        *((uint8_t *)((char *)app + 0xf0)) = 1;
    } else if (g_lod_mode == LOD_EXTENDED || g_lod_mode == LOD_ULTRA) {
        *((uint8_t *)((char *)app + 0xf0)) = 0;
        if (sym_GetRenderChannel) {
            void *ch = sym_GetRenderChannel(app);
            if (ch) {
                /* RenderChannel + 0x14 = m_fLODBias added to camera-to-mesh distance */
                *((float *)((char *)ch + 0x14)) = (g_lod_mode == LOD_ULTRA) ? -4000.0f : -1500.0f;
            }
        }
    }

    /* 2. Anisotropic Filtering (GameApp::SetAnisotropicFiltering multiplies level by 4.0f) */
    if (g_af_level > 0 && sym_SetAnisotropyLevel) {
        *((uint8_t *)((char *)app + 0xbd)) = 1;
        sym_SetAnisotropyLevel(app, (float)g_af_level / 4.0f);
    }

    /* 3. Texture Sharpness (OpenGL Mipmap LOD Bias) */
    if (fabsf(g_mip_bias) > 0.01f) {
        if (!real_glTexEnvf) {
            if (real_SDL_GL_GetProcAddress) {
                real_glTexEnvf = (fn_glTexEnvf)real_SDL_GL_GetProcAddress("glTexEnvf");
            }
            if (!real_glTexEnvf) {
                real_glTexEnvf = (fn_glTexEnvf)dlsym(RTLD_DEFAULT, "glTexEnvf");
            }
        }
        if (real_glTexEnvf) {
            real_glTexEnvf(GL_TEXTURE_FILTER_CONTROL_ENUM, GL_TEXTURE_LOD_BIAS_ENUM, g_mip_bias);
        }
    }

    /* 4. Camera Far Clip Plane (Draw Distance) and Field of View */
    if (sym_GetRenderCamera) {
        void *cam = sym_GetRenderCamera(app);
        if (cam) {
            if (g_draw_dist_scale > 1.01f && sym_GetViewportFarZ && sym_SetViewportFarZ) {
                float cur_farz = sym_GetViewportFarZ(cam);
                if (cur_farz > 10.0f && cur_farz < 900000.0f) {
                    if (cam != g_last_cam || fabsf(cur_farz - g_last_applied_farz) > 1.0f) {
                        float target = cur_farz * g_draw_dist_scale;
                        if (target > 1000000.0f) target = 1000000.0f;
                        sym_SetViewportFarZ(cam, target);
                        g_last_cam = cam;
                        g_last_applied_farz = target;
                    }
                }
            }

            if (g_fov_override >= 75 && g_fov_override <= 120 && sym_GetFieldOfView && sym_SetFieldOfView) {
                float cur_fov = sym_GetFieldOfView(cam);
                /* Only override default gameplay chase FOV (104 deg) so cutscene zooms stay intact */
                if (fabsf(cur_fov - 104.0f) < 1.5f) {
                    sym_SetFieldOfView(cam, (float)g_fov_override, 0.0f, 0.0f, 0.0f);
                }
            }
        }
    }

    /* 5. Distance Fog (EScene +0x1c enable, +0x2c near, +0x30 far) */
    if (g_fog_mode != FOG_DEFAULT && sym_GetSceneManager && sym_GetCurrentScene) {
        void *mgr = sym_GetSceneManager(app);
        void *scene = mgr ? sym_GetCurrentScene(mgr) : NULL;
        if (scene) {
            uint8_t *fog_enable = (uint8_t *)((char *)scene + 0x1c);
            float   *fog_near   = (float *)((char *)scene + 0x2c);
            float   *fog_far    = (float *)((char *)scene + 0x30);

            if (g_fog_mode == FOG_OFF) {
                *fog_enable = 0;
            } else if (*fog_enable) {
                float mult = (g_fog_mode == FOG_MINIMAL) ? 4.0f : 2.0f;
                float cur_near = *fog_near;
                float cur_far  = *fog_far;
                if (cur_far > cur_near && cur_far > 10.0f && cur_far < 500000.0f) {
                    if (scene != g_last_fog_scene ||
                        fabsf(cur_far - g_last_fog_far) > 1.0f ||
                        fabsf(cur_near - g_last_fog_near) > 1.0f) {
                        float new_near = cur_near * mult;
                        float new_far  = cur_far * mult;
                        if (new_far > 1000000.0f) new_far = 1000000.0f;
                        if (new_near > new_far * 0.8f) new_near = new_far * 0.8f;
                        *fog_near = new_near;
                        *fog_far  = new_far;
                        g_last_fog_scene = scene;
                        g_last_fog_near = new_near;
                        g_last_fog_far  = new_far;
                    }
                }
            }
        }
    }
}

int SDL_GL_SetAttribute(int attr, int value) {
    init_once();
    if (g_is_psychonauts && g_msaa_samples > 0 && attr == SDL_GL_MULTISAMPLESAMPLES_ATTR && value == 4) {
        /* Override the game's hardcoded 4x MSAA request while keeping its 2x/0x fallbacks intact */
        value = g_msaa_samples;
    }
    if (real_SDL_GL_SetAttribute) {
        return real_SDL_GL_SetAttribute(attr, value);
    }
    return -1;
}

void SDL_GL_SwapBuffers(void) {
    init_once();
    apply_frame_enhancements();
    if (real_SDL_GL_SwapBuffers) {
        real_SDL_GL_SwapBuffers();
    }
}
