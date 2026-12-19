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
#include <sys/mman.h>
#include <unistd.h>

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
typedef void *(*fn_GameApp_GetCurrentCamera)(void *app);
typedef void *(*fn_GameApp_GetCameraChannel)(void *app, unsigned int idx);
typedef void *(*fn_GameApp_GetRenderChannel)(void *app);
typedef void *(*fn_GameApp_GetSceneManager)(void *app);
typedef void  (*fn_GameApp_SetAnisotropyLevel)(void *app, float level);
typedef void *(*fn_ESceneManager_GetCurrentScene)(void *mgr);
typedef float (*fn_ECamera_GetViewportFarZ)(void *cam);
typedef void  (*fn_ECamera_SetViewportFarZ)(void *cam, float farz);
typedef float (*fn_ECamera_GetFieldOfView)(void *cam);
typedef void  (*fn_ECamera_SetFieldOfView)(void *cam, float fov, float secs, float a, float b);
typedef void *(*fn_SpriteDataArray_ElementGet)(void *arr, uint32_t id);
typedef void  (*fn_HudRender)(void *self);
typedef uint32_t (*fn_CreateBitmapTexture)(
    void *self, uint32_t fmt, uint32_t w, uint32_t h, uint32_t levels, uint32_t flags, uint32_t extra
);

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
static float g_hud_scale = 1.0f;
static int   g_hud_fix_aspect = 0;
static int   g_blur_quality = 1;

/* Resolved real SDL / GL functions */
static fn_SDL_GL_SetAttribute   real_SDL_GL_SetAttribute = NULL;
static fn_SDL_GL_SwapBuffers    real_SDL_GL_SwapBuffers = NULL;
static fn_SDL_GL_GetProcAddress real_SDL_GL_GetProcAddress = NULL;
static fn_glTexEnvf             real_glTexEnvf = NULL;

/* Resolved Psychonauts engine symbols */
static void **sym_gGameApp = NULL;
static fn_GameApp_GetRenderCamera        sym_GetRenderCamera = NULL;
static fn_GameApp_GetCurrentCamera       sym_GetCurrentCamera = NULL;
static fn_GameApp_GetCameraChannel       sym_GetCameraChannel = NULL;
static fn_GameApp_GetRenderChannel       sym_GetRenderChannel = NULL;
static fn_GameApp_GetSceneManager        sym_GetSceneManager = NULL;
static fn_GameApp_SetAnisotropyLevel     sym_SetAnisotropyLevel = NULL;
static fn_ESceneManager_GetCurrentScene  sym_GetCurrentScene = NULL;
static fn_ECamera_GetViewportFarZ        sym_GetViewportFarZ = NULL;
static fn_ECamera_SetViewportFarZ        sym_SetViewportFarZ = NULL;
static fn_ECamera_GetFieldOfView         sym_GetFieldOfView = NULL;
static fn_ECamera_SetFieldOfView         sym_SetFieldOfView = NULL;
static fn_SpriteDataArray_ElementGet     sym_SpriteElementGet = NULL;

static fn_HudRender orig_PersistentHUD_Render = NULL;
static fn_HudRender orig_HUDCounter_Render = NULL;
static fn_CreateBitmapTexture orig_CreateBitmapTexture = NULL;
static uint8_t *g_trampoline_page = NULL;
static size_t g_trampoline_used = 0;
static int g_hud_hooks_installed = 0;
static int g_blur_hook_installed = 0;
static int g_blur_textures_upscaled = 0;
static int g_logged_hud_scale = 0;

/* Per-scene / per-camera tracking so multipliers never compound frame-over-frame */
static void *g_last_cam = NULL;
static float g_last_applied_farz = 0.0f;
static void *g_last_fog_scene = NULL;
static float g_last_fog_near = 0.0f;
static float g_last_fog_far = 0.0f;
static void *g_last_cull_scene = NULL;
static float g_last_cull_max = 0.0f;
static float g_last_cull_min = 0.0f;
static void *g_last_freeze_mgr = NULL;
static float g_last_thaw_sq = 0.0f;
static float g_last_freeze_sq = 0.0f;
static int   g_logged_first_frame = 0;

static void write_diag_log(const char *msg) {
    const char *home = getenv("HOME");
    if (!home || !*home) return;
    char path[512];
    snprintf(path, sizeof(path), "%s/.local/share/Psychonauts/psygraphics.log", home);
    FILE *fp = fopen(path, "a");
    if (!fp) return;
    fputs(msg, fp);
    fclose(fp);
}

static void reset_diag_log(void) {
    const char *home = getenv("HOME");
    if (!home || !*home) return;
    char path[512];
    snprintf(path, sizeof(path), "%s/.local/share/Psychonauts/psygraphics.log", home);
    FILE *fp = fopen(path, "w");
    if (!fp) return;
    fprintf(
        fp,
        "[psygraphics] loaded pid=%d lod=%d draw_dist=%.2f fog=%d af=%d msaa=%d mip_bias=%.2f fov=%d hud_scale=%.2f hud_aspect=%d blur=%dx\n",
        (int)getpid(), g_lod_mode, g_draw_dist_scale, g_fog_mode,
        g_af_level, g_msaa_samples, g_mip_bias, g_fov_override,
        g_hud_scale, g_hud_fix_aspect, g_blur_quality
    );
    fclose(fp);
}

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

    v = getenv("PSY_GFX_HUD_SCALE");
    if (v && *v) {
        float f = strtof(v, NULL);
        if (f >= 0.50f && f <= 1.00f) g_hud_scale = f;
    }

    v = getenv("PSY_GFX_HUD_ASPECT");
    if (v && *v) {
        g_hud_fix_aspect = (atoi(v) != 0) ? 1 : 0;
    }

    v = getenv("PSY_GFX_BLUR_QUALITY");
    if (v && *v) {
        int n = atoi(v);
        if (n == 2 || n == 4 || n == 8) g_blur_quality = n;
    }
}

static uint32_t get_sprite_data_hwm(void *sprite_mgr) {
    if (!sprite_mgr) return 0;
    void *data_arr = *(void **)sprite_mgr;
    if (!data_arr) return 0;
    return *(uint32_t *)((char *)data_arr + 0x0c);
}

static void scale_hud_sprites_range(void *app, void *sprite_mgr, uint32_t start_hwm) {
    if (!app || !sprite_mgr) return;
    void *data_arr = *(void **)sprite_mgr;
    if (!data_arr) return;
    uint32_t end_hwm = *(uint32_t *)((char *)data_arr + 0x0c);
    uint8_t *base    = *(uint8_t **)((char *)data_arr + 0x18);
    if (!base || end_hwm <= start_hwm) return;

    float sx = g_hud_scale;
    float sy = g_hud_scale;
    if (g_hud_fix_aspect) {
        void *renderer = *(void **)((char *)app + 0x208);
        if (renderer) {
            int sw = *(int *)((char *)renderer + 0x2c4);
            int sh = *(int *)((char *)renderer + 0x2c8);
            if (sw > 0 && sh > 0) {
                float aspect = (float)sw / (float)sh;
                float ratio = (4.0f / 3.0f) / aspect;
                if (ratio > 0.35f && ratio < 0.995f) {
                    sx *= ratio;
                }
            }
        }
    }

    if (fabsf(sx - 1.0f) < 0.005f && fabsf(sy - 1.0f) < 0.005f) return;

    const float margin_x = 12.0f;
    const float margin_y = 10.0f;
    int scaled = 0;

    /* ESprite stride in EDataArray<ESprite> is 0x48 (72) bytes; first uint32 != 0 means active */
    for (uint32_t i = start_hwm; i < end_hwm; i++) {
        uint8_t *sp = base + (size_t)i * 0x48u;
        if (*(uint32_t *)sp == 0) continue;
        float *v = (float *)(sp + 0x24);
        float cx = 0.25f * (v[0] + v[2] + v[4] + v[6]);
        float cy = 0.25f * (v[1] + v[3] + v[5] + v[7]);
        float ax = (cx < 320.0f) ? margin_x : (640.0f - margin_x);
        float ay = (cy < 240.0f) ? margin_y : (480.0f - margin_y);
        for (int k = 0; k < 4; k++) {
            v[k * 2 + 0] = ax + (v[k * 2 + 0] - ax) * sx;
            v[k * 2 + 1] = ay + (v[k * 2 + 1] - ay) * sy;
        }
        scaled++;
    }

    if (scaled > 0 && !g_logged_hud_scale) {
        g_logged_hud_scale = 1;
        char buf[256];
        snprintf(buf, sizeof(buf), "[psygraphics] HUD scaling active: scaled %d sprites (sx=%.3f, sy=%.3f)\n", scaled, sx, sy);
        write_diag_log(buf);
    }
}

static void hook_PersistentHUD_Render(void *self) {
    if (!orig_PersistentHUD_Render) return;
    void *app = (sym_gGameApp) ? *sym_gGameApp : NULL;
    void *sprite_mgr = app ? *(void **)((char *)app + 0x218) : NULL;
    uint32_t start_hwm = get_sprite_data_hwm(sprite_mgr);
    orig_PersistentHUD_Render(self);
    if (app && sprite_mgr) {
        scale_hud_sprites_range(app, sprite_mgr, start_hwm);
    }
}

static void hook_HUDCounter_Render(void *self) {
    if (!orig_HUDCounter_Render) return;
    void *app = (sym_gGameApp) ? *sym_gGameApp : NULL;
    void *sprite_mgr = app ? *(void **)((char *)app + 0x218) : NULL;
    uint32_t start_hwm = get_sprite_data_hwm(sprite_mgr);
    orig_HUDCounter_Render(self);
    if (app && sprite_mgr) {
        scale_hud_sprites_range(app, sprite_mgr, start_hwm);
    }
}

static uint32_t hook_CreateBitmapTexture(
    void *self, uint32_t fmt, uint32_t w, uint32_t h, uint32_t levels, uint32_t flags, uint32_t extra
) {
    if (!orig_CreateBitmapTexture) return 0;
    if (g_blur_quality > 1 && levels <= 1) {
        /* Upscale the 160x120 menu/DOF motion-blur targets and 320x240 glare/bloom targets */
        if ((w == 160 && h == 120) || (w == 320 && h == 240)) {
            uint32_t nw = w * (uint32_t)g_blur_quality;
            uint32_t nh = h * (uint32_t)g_blur_quality;
            if (nw > 2560) {
                nh = (nh * 2560u) / nw;
                nw = 2560;
            }
            g_blur_textures_upscaled++;
            w = nw;
            h = nh;
        }
    }
    return orig_CreateBitmapTexture(self, fmt, w, h, levels, flags, extra);
}

static void *install_x86_hook(void *target, const uint8_t *expected, size_t nbytes, void *detour) {
    if (!target || !detour || nbytes < 5 || nbytes > 16) return NULL;
    if (memcmp(target, expected, nbytes) != 0) return NULL;

    if (!g_trampoline_page) {
        g_trampoline_page = (uint8_t *)mmap(
            NULL, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
            MAP_PRIVATE | MAP_ANONYMOUS, -1, 0
        );
        if (g_trampoline_page == MAP_FAILED) {
            g_trampoline_page = NULL;
            return NULL;
        }
        g_trampoline_used = 0;
    }
    if (g_trampoline_used + nbytes + 5 > 4096) return NULL;

    uint8_t *tramp = g_trampoline_page + g_trampoline_used;
    memcpy(tramp, target, nbytes);
    tramp[nbytes] = 0xE9;
    int32_t back_rel = (int32_t)(((uintptr_t)target + nbytes) - ((uintptr_t)tramp + nbytes + 5));
    memcpy(tramp + nbytes + 1, &back_rel, 4);
    g_trampoline_used += (nbytes + 5 + 15) & ~(size_t)15;

    long page_sz = sysconf(_SC_PAGESIZE);
    if (page_sz <= 0) page_sz = 4096;
    uintptr_t page_start = (uintptr_t)target & ~(uintptr_t)(page_sz - 1);
    size_t protect_len = (size_t)(((uintptr_t)target + nbytes) - page_start);
    if (mprotect((void *)page_start, protect_len, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) {
        return NULL;
    }

    uint8_t *dst = (uint8_t *)target;
    dst[0] = 0xE9;
    int32_t fwd_rel = (int32_t)((uintptr_t)detour - ((uintptr_t)target + 5));
    memcpy(dst + 1, &fwd_rel, 4);
    for (size_t i = 5; i < nbytes; i++) dst[i] = 0x90;

    mprotect((void *)page_start, protect_len, PROT_READ | PROT_EXEC);
    return (void *)tramp;
}

static void install_hud_hooks_if_needed(void) {
    if (g_hud_hooks_installed) return;
    g_hud_hooks_installed = 1;
    if (g_hud_scale >= 0.995f && !g_hud_fix_aspect) return;
    if (!sym_SpriteElementGet) return;

    void *p_hud = dlsym(RTLD_DEFAULT, "_ZN14EPersistentHUD6RenderEv");
    if (p_hud) {
        /* push ebp; mov ebp,esp; push edi; push esi; push ebx */
        static const uint8_t expected_hud[6] = { 0x55, 0x89, 0xE5, 0x57, 0x56, 0x53 };
        orig_PersistentHUD_Render = (fn_HudRender)install_x86_hook(
            p_hud, expected_hud, sizeof(expected_hud), (void *)hook_PersistentHUD_Render
        );
    }

    void *p_cnt = dlsym(RTLD_DEFAULT, "_ZN11EHUDCounter6RenderEv");
    if (p_cnt) {
        /* push ebp; mov ebp,esp; push esi; push ebx */
        static const uint8_t expected_cnt[5] = { 0x55, 0x89, 0xE5, 0x56, 0x53 };
        orig_HUDCounter_Render = (fn_HudRender)install_x86_hook(
            p_cnt, expected_cnt, sizeof(expected_cnt), (void *)hook_HUDCounter_Render
        );
    }
}

static void install_blur_hook_if_needed(void) {
    if (g_blur_hook_installed) return;
    g_blur_hook_installed = 1;
    if (g_blur_quality <= 1) return;

    void *p_cbt = dlsym(RTLD_DEFAULT, "_ZN9ERenderer19CreateBitmapTextureE13TEXTUREFORMATjjjjj");
    if (p_cbt) {
        /* push ebp; mov ebp,esp; push esi; push ebx */
        static const uint8_t expected_cbt[5] = { 0x55, 0x89, 0xE5, 0x56, 0x53 };
        orig_CreateBitmapTexture = (fn_CreateBitmapTexture)install_x86_hook(
            p_cbt, expected_cbt, sizeof(expected_cbt), (void *)hook_CreateBitmapTexture
        );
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
    sym_GetCurrentCamera   = (fn_GameApp_GetCurrentCamera)dlsym(RTLD_DEFAULT, "_ZN7GameApp16GetCurrentCameraEv");
    sym_GetCameraChannel   = (fn_GameApp_GetCameraChannel)dlsym(RTLD_DEFAULT, "_ZN7GameApp16GetCameraChannelEj");
    sym_GetRenderChannel   = (fn_GameApp_GetRenderChannel)dlsym(RTLD_DEFAULT, "_ZN7GameApp16GetRenderChannelEv");
    sym_GetSceneManager    = (fn_GameApp_GetSceneManager)dlsym(RTLD_DEFAULT, "_ZN7GameApp15GetSceneManagerEv");
    sym_SetAnisotropyLevel = (fn_GameApp_SetAnisotropyLevel)dlsym(RTLD_DEFAULT, "_ZN7GameApp18SetAnisotropyLevelEf");
    sym_GetCurrentScene    = (fn_ESceneManager_GetCurrentScene)dlsym(RTLD_DEFAULT, "_ZN13ESceneManager15GetCurrentSceneEv");
    sym_GetViewportFarZ    = (fn_ECamera_GetViewportFarZ)dlsym(RTLD_DEFAULT, "_ZN7ECamera15GetViewportFarZEv");
    sym_SetViewportFarZ    = (fn_ECamera_SetViewportFarZ)dlsym(RTLD_DEFAULT, "_ZN7ECamera15SetViewportFarZEf");
    sym_GetFieldOfView     = (fn_ECamera_GetFieldOfView)dlsym(RTLD_DEFAULT, "_ZN7ECamera14GetFieldOfViewEv");
    sym_SetFieldOfView     = (fn_ECamera_SetFieldOfView)dlsym(RTLD_DEFAULT, "_ZN7ECamera14SetFieldOfViewEffff");
    sym_SpriteElementGet   = (fn_SpriteDataArray_ElementGet)dlsym(RTLD_DEFAULT, "_ZN10EDataArrayI7ESpriteE10ElementGetEj");
    reset_diag_log();
    install_hud_hooks_if_needed();
    install_blur_hook_if_needed();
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
        void *ch = sym_GetCameraChannel ? sym_GetCameraChannel(app, 0) : NULL;
        if (!ch && sym_GetRenderChannel) ch = sym_GetRenderChannel(app);
        if (ch) {
            /* CameraChannel + 0x14 = m_fLODBias added to camera-to-mesh distance */
            *((float *)((char *)ch + 0x14)) = (g_lod_mode == LOD_ULTRA) ? -5000.0f : -2000.0f;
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

    /* 4. Camera Far Clip Plane (Draw Distance) and Field of View on active gameplay camera */
    void *cam = sym_GetCurrentCamera ? sym_GetCurrentCamera(app) : NULL;
    if (!cam && sym_GetRenderCamera) cam = sym_GetRenderCamera(app);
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

    /* 5. EFreezeManager prop/grass freeze & fade distances (GameApp + 0x250 -> +0x44 thawSq, +0x48 freezeSq) */
    float dist_factor = g_draw_dist_scale;
    if (g_lod_mode == LOD_MAX && dist_factor < 4.0f) dist_factor = 4.0f;
    else if (g_lod_mode == LOD_ULTRA && dist_factor < 3.0f) dist_factor = 3.0f;
    else if (g_lod_mode == LOD_EXTENDED && dist_factor < 2.0f) dist_factor = 2.0f;

    if (dist_factor > 1.01f) {
        void *freeze_mgr = *(void **)((char *)app + 0x250);
        if (freeze_mgr) {
            float *thaw_sq   = (float *)((char *)freeze_mgr + 0x44);
            float *freeze_sq = (float *)((char *)freeze_mgr + 0x48);
            float cur_thaw   = *thaw_sq;
            float cur_freeze = *freeze_sq;
            if (cur_thaw > 1.0f && cur_freeze > 1.0f && cur_freeze < 1.0e11f) {
                if (freeze_mgr != g_last_freeze_mgr ||
                    fabsf(cur_thaw - g_last_thaw_sq) > 10.0f ||
                    fabsf(cur_freeze - g_last_freeze_sq) > 10.0f) {
                    float mult_sq = dist_factor * dist_factor;
                    float new_thaw   = cur_thaw * mult_sq;
                    float new_freeze = cur_freeze * mult_sq;
                    if (new_thaw > 1.0e11f) new_thaw = 1.0e11f;
                    if (new_freeze > 1.0e11f) new_freeze = 1.0e11f;
                    *thaw_sq   = new_thaw;
                    *freeze_sq = new_freeze;
                    g_last_freeze_mgr = freeze_mgr;
                    g_last_thaw_sq    = new_thaw;
                    g_last_freeze_sq  = new_freeze;
                }
            }
        }
    }

    /* 6. Scene Detail Culling (grass/small-object pixelated fade-out) and Distance Fog */
    if (sym_GetSceneManager && sym_GetCurrentScene) {
        void *mgr = sym_GetSceneManager(app);
        void *scene = mgr ? sym_GetCurrentScene(mgr) : NULL;
        if (scene) {
            /* Disable Shader LOD on Ultra / Maximum so distant mountains & rocks keep full detail shaders */
            if (g_lod_mode == LOD_ULTRA || g_lod_mode == LOD_MAX) {
                *((uint8_t *)((char *)scene + 0x15c)) = 0;
            }

            /* Detail Culling: EScene + 0x50 = m_fDetailCullMax, + 0x54 = m_fDetailCullMin */
            if (dist_factor > 1.01f || g_lod_mode != LOD_DEFAULT) {
                float *cull_max = (float *)((char *)scene + 0x50);
                float *cull_min = (float *)((char *)scene + 0x54);
                float cur_max = *cull_max;
                float cur_min = *cull_min;
                if (cur_max > 0.002f && cur_max <= 1.0f) {
                    if (scene != g_last_cull_scene ||
                        fabsf(cur_max - g_last_cull_max) > 0.0005f ||
                        fabsf(cur_min - g_last_cull_min) > 0.0005f) {
                        float new_max, new_min;
                        if (g_lod_mode == LOD_MAX) {
                            /* Virtually eliminate small-object/grass stipple fade-out */
                            new_max = 0.001f;
                            new_min = 0.0f;
                        } else {
                            float div = dist_factor;
                            new_max = cur_max / div;
                            new_min = cur_min / div;
                            if (new_max < 0.001f) new_max = 0.001f;
                            if (new_min >= new_max) new_min = new_max * 0.5f;
                        }
                        *cull_max = new_max;
                        *cull_min = new_min;
                        g_last_cull_scene = scene;
                        g_last_cull_max   = new_max;
                        g_last_cull_min   = new_min;
                    }
                }
            }

            /* Distance Fog: EScene +0x1c enable, +0x2c near, +0x30 far */
            if (g_fog_mode != FOG_DEFAULT) {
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

    if (!g_logged_first_frame) {
        g_logged_first_frame = 1;
        char buf[512];
        snprintf(
            buf, sizeof(buf),
            "[psygraphics] first frame active: cam=%p hudHook=%d cntHook=%d blurHook=%d blurTex=%d farZ=%.1f cull=(%.4f,%.4f) freezeSq=(%.1f,%.1f)\n",
            cam,
            orig_PersistentHUD_Render != NULL ? 1 : 0,
            orig_HUDCounter_Render != NULL ? 1 : 0,
            orig_CreateBitmapTexture != NULL ? 1 : 0,
            g_blur_textures_upscaled,
            g_last_applied_farz,
            g_last_cull_max, g_last_cull_min,
            g_last_thaw_sq, g_last_freeze_sq
        );
        write_diag_log(buf);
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
