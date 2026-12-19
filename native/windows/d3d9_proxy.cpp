/*
 * psygraphics_d3d9.dll: Optional 32-bit Windows Direct3D 9 graphics enhancer for Psychonauts (2005).
 *
 * Installed as <game_dir>/d3d9.dll only when enhanced graphics options are enabled in
 * Psychonauts Launcher, and removed automatically when all options return to default.
 * Never overwrites third-party d3d9.dll wrappers (identified via PSYGRAPHICS_D3D9_PROXY_V1).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

/* Marker inspected by Psychonauts Launcher before installing/removing d3d9.dll */
extern "C" __declspec(dllexport) const char PSYGRAPHICS_PROXY_SIGNATURE[] = "PSYGRAPHICS_D3D9_PROXY_V1";

enum FogMode {
    FOG_DEFAULT = 0,
    FOG_FAR = 1,
    FOG_MINIMAL = 2,
    FOG_OFF = 3,
};

static HMODULE g_real_d3d9 = nullptr;
static bool    g_cfg_loaded = false;
static bool    g_logged_present = false;

static float g_draw_dist_scale = 1.0f;
static int   g_fog_mode = FOG_DEFAULT;
static int   g_af_level = 0;
static int   g_msaa_samples = 0;
static float g_mip_bias = 0.0f;
static int   g_fov_override = 0;
static int   g_blur_quality = 1;
static int   g_shadow_res = 1;
static int   g_alpha_to_cov = 0;
static int   g_trilinear = 0;

static int   g_blur_tex_upscaled = 0;
static int   g_shadow_tex_upscaled = 0;

typedef IDirect3D9 *(WINAPI *fn_Direct3DCreate9)(UINT);
typedef HRESULT (WINAPI *fn_Direct3DCreate9Ex)(UINT, IDirect3D9Ex **);
typedef int     (WINAPI *fn_D3DPERF_BeginEvent)(D3DCOLOR, LPCWSTR);
typedef int     (WINAPI *fn_D3DPERF_EndEvent)(void);
typedef void    (WINAPI *fn_D3DPERF_SetMarker)(D3DCOLOR, LPCWSTR);
typedef void    (WINAPI *fn_D3DPERF_SetRegion)(D3DCOLOR, LPCWSTR);
typedef BOOL    (WINAPI *fn_D3DPERF_QueryRepeatFrame)(void);
typedef void    (WINAPI *fn_D3DPERF_SetOptions)(DWORD);
typedef DWORD   (WINAPI *fn_D3DPERF_GetStatus)(void);

typedef HRESULT (STDMETHODCALLTYPE *fn_CreateDevice)(
    IDirect3D9 *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, IDirect3DDevice9 **
);
typedef HRESULT (STDMETHODCALLTYPE *fn_Reset)(IDirect3DDevice9 *, D3DPRESENT_PARAMETERS *);
typedef HRESULT (STDMETHODCALLTYPE *fn_Present)(
    IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *
);
typedef HRESULT (STDMETHODCALLTYPE *fn_CreateTexture)(
    IDirect3DDevice9 *, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DTexture9 **, HANDLE *
);
typedef HRESULT (STDMETHODCALLTYPE *fn_SetTransform)(IDirect3DDevice9 *, D3DTRANSFORMSTATETYPE, const D3DMATRIX *);
typedef HRESULT (STDMETHODCALLTYPE *fn_SetRenderState)(IDirect3DDevice9 *, D3DRENDERSTATETYPE, DWORD);
typedef HRESULT (STDMETHODCALLTYPE *fn_SetSamplerState)(IDirect3DDevice9 *, DWORD, D3DSAMPLERSTATETYPE, DWORD);

static fn_CreateDevice    orig_CreateDevice = nullptr;
static fn_Reset           orig_Reset = nullptr;
static fn_Present         orig_Present = nullptr;
static fn_CreateTexture   orig_CreateTexture = nullptr;
static fn_SetTransform    orig_SetTransform = nullptr;
static fn_SetRenderState  orig_SetRenderState = nullptr;
static fn_SetSamplerState orig_SetSamplerState = nullptr;

static void get_game_dir(char *out, size_t out_sz) {
    GetModuleFileNameA(nullptr, out, (DWORD)out_sz);
    char *slash = strrchr(out, '\\');
    if (slash) *slash = '\0';
}

static void write_diag_log(const char *msg, bool truncate) {
    char dir[MAX_PATH];
    get_game_dir(dir, sizeof(dir));
    char path[MAX_PATH];
    _snprintf_s(path, sizeof(path), _TRUNCATE, "%s\\psygraphics.log", dir);
    FILE *fp = nullptr;
    if (fopen_s(&fp, path, truncate ? "w" : "a") != 0 || !fp) return;
    fputs(msg, fp);
    fclose(fp);
}

static void apply_kv(const char *key, const char *val) {
    if (!key || !val || !*val) return;
    if (_stricmp(key, "PSY_GFX_DRAW_DIST") == 0) {
        float f = (float)atof(val);
        if (f >= 1.0f && f <= 4.0f) g_draw_dist_scale = f;
    } else if (_stricmp(key, "PSY_GFX_FOG") == 0) {
        if (_stricmp(val, "off") == 0) g_fog_mode = FOG_OFF;
        else if (_stricmp(val, "minimal") == 0) g_fog_mode = FOG_MINIMAL;
        else if (_stricmp(val, "far") == 0) g_fog_mode = FOG_FAR;
        else g_fog_mode = FOG_DEFAULT;
    } else if (_stricmp(key, "PSY_GFX_AF") == 0) {
        int n = atoi(val);
        if (n == 2 || n == 4 || n == 8 || n == 16) g_af_level = n;
    } else if (_stricmp(key, "PSY_GFX_MSAA") == 0) {
        int n = atoi(val);
        if (n == 2 || n == 4 || n == 8) g_msaa_samples = n;
    } else if (_stricmp(key, "PSY_GFX_MIP_BIAS") == 0) {
        float f = (float)atof(val);
        if (f >= -2.0f && f <= 1.0f) g_mip_bias = f;
    } else if (_stricmp(key, "PSY_GFX_FOV") == 0) {
        int n = atoi(val);
        if (n >= 75 && n <= 120) g_fov_override = n;
    } else if (_stricmp(key, "PSY_GFX_BLUR_QUALITY") == 0) {
        int n = atoi(val);
        if (n == 2 || n == 4 || n == 8) g_blur_quality = n;
    } else if (_stricmp(key, "PSY_GFX_SHADOW_RES") == 0) {
        int n = atoi(val);
        if (n == 2 || n == 4 || n == 8) g_shadow_res = n;
    } else if (_stricmp(key, "PSY_GFX_ALPHA_TO_COV") == 0) {
        g_alpha_to_cov = (atoi(val) != 0) ? 1 : 0;
    } else if (_stricmp(key, "PSY_GFX_TRILINEAR") == 0) {
        g_trilinear = (atoi(val) != 0) ? 1 : 0;
    }
}

static void load_config_once() {
    if (g_cfg_loaded) return;
    g_cfg_loaded = true;

    /* 1. Read psygraphics.ini next to Psychonauts.exe (works even when launched via Steam) */
    char dir[MAX_PATH];
    get_game_dir(dir, sizeof(dir));
    char ini_path[MAX_PATH];
    _snprintf_s(ini_path, sizeof(ini_path), _TRUNCATE, "%s\\psygraphics.ini", dir);
    FILE *fp = nullptr;
    if (fopen_s(&fp, ini_path, "r") == 0 && fp) {
        char line[256];
        while (fgets(line, sizeof(line), fp)) {
            char *eq = strchr(line, '=');
            if (!eq) continue;
            *eq = '\0';
            char *k = line;
            char *v = eq + 1;
            while (*k == ' ' || *k == '\t') k++;
            char *end = v + strlen(v);
            while (end > v && (end[-1] == '\r' || end[-1] == '\n' || end[-1] == ' ' || end[-1] == '\t')) {
                *--end = '\0';
            }
            apply_kv(k, v);
        }
        fclose(fp);
    }

    /* 2. Allow PSY_GFX_* environment variables to override INI values */
    static const char *env_keys[] = {
        "PSY_GFX_DRAW_DIST", "PSY_GFX_FOG", "PSY_GFX_AF", "PSY_GFX_MSAA",
        "PSY_GFX_MIP_BIAS", "PSY_GFX_FOV", "PSY_GFX_BLUR_QUALITY",
        "PSY_GFX_SHADOW_RES", "PSY_GFX_ALPHA_TO_COV", "PSY_GFX_TRILINEAR",
    };
    for (size_t i = 0; i < sizeof(env_keys) / sizeof(env_keys[0]); i++) {
        char buf[64];
        DWORD n = GetEnvironmentVariableA(env_keys[i], buf, sizeof(buf));
        if (n > 0 && n < sizeof(buf)) {
            apply_kv(env_keys[i], buf);
        }
    }

    char msg[512];
    _snprintf_s(
        msg, sizeof(msg), _TRUNCATE,
        "[psygraphics-win] loaded draw_dist=%.2f fog=%d af=%d msaa=%d mip_bias=%.2f fov=%d blur=%dx shadow_res=%dx a2c=%d trilin=%d\n",
        g_draw_dist_scale, g_fog_mode, g_af_level, g_msaa_samples, g_mip_bias,
        g_fov_override, g_blur_quality, g_shadow_res, g_alpha_to_cov, g_trilinear
    );
    write_diag_log(msg, true);
}

static bool load_real_d3d9() {
    if (g_real_d3d9) return true;
    char sys_dir[MAX_PATH];
    UINT n = GetSystemDirectoryA(sys_dir, sizeof(sys_dir));
    if (n == 0 || n >= sizeof(sys_dir)) return false;
    char dll_path[MAX_PATH];
    _snprintf_s(dll_path, sizeof(dll_path), _TRUNCATE, "%s\\d3d9.dll", sys_dir);
    g_real_d3d9 = LoadLibraryA(dll_path);
    return g_real_d3d9 != nullptr;
}

static void *hook_vtable_slot(void *obj, size_t slot, void *detour) {
    if (!obj || !detour) return nullptr;
    void **vtable = *(void ***)obj;
    if (!vtable || vtable[slot] == detour) return nullptr;
    DWORD old_prot = 0;
    if (!VirtualProtect(&vtable[slot], sizeof(void *), PAGE_EXECUTE_READWRITE, &old_prot)) {
        return nullptr;
    }
    void *orig = vtable[slot];
    vtable[slot] = detour;
    VirtualProtect(&vtable[slot], sizeof(void *), old_prot, &old_prot);
    return orig;
}

static void apply_msaa_params(IDirect3D9 *d3d, UINT adapter, D3DDEVTYPE dev_type, D3DPRESENT_PARAMETERS *pp) {
    if (!d3d || !pp || g_msaa_samples <= 0) return;
    D3DMULTISAMPLE_TYPE req = (D3DMULTISAMPLE_TYPE)g_msaa_samples;
    DWORD quality = 0;
    if (SUCCEEDED(d3d->CheckDeviceMultiSampleType(
            adapter, dev_type, pp->BackBufferFormat, pp->Windowed, req, &quality))) {
        pp->MultiSampleType = req;
        pp->MultiSampleQuality = (quality > 0) ? (quality - 1) : 0;
        pp->SwapEffect = D3DSWAPEFFECT_DISCARD;
    }
}

static HRESULT STDMETHODCALLTYPE hook_Reset(IDirect3DDevice9 *dev, D3DPRESENT_PARAMETERS *pp) {
    if (g_msaa_samples > 0 && dev && pp) {
        IDirect3D9 *d3d = nullptr;
        if (SUCCEEDED(dev->GetDirect3D(&d3d)) && d3d) {
            D3DDEVICE_CREATION_PARAMETERS cp;
            if (SUCCEEDED(dev->GetCreationParameters(&cp))) {
                apply_msaa_params(d3d, cp.AdapterOrdinal, cp.DeviceType, pp);
            }
            d3d->Release();
        }
    }
    return orig_Reset(dev, pp);
}

static HRESULT STDMETHODCALLTYPE hook_Present(
    IDirect3DDevice9 *dev, const RECT *src, const RECT *dst, HWND wnd, const RGNDATA *dirty
) {
    if (!g_logged_present) {
        g_logged_present = true;
        char msg[256];
        _snprintf_s(
            msg, sizeof(msg), _TRUNCATE,
            "[psygraphics-win] first frame active: blurTex=%d shadowTex=%d\n",
            g_blur_tex_upscaled, g_shadow_tex_upscaled
        );
        write_diag_log(msg, false);
    }
    return orig_Present(dev, src, dst, wnd, dirty);
}

static HRESULT STDMETHODCALLTYPE hook_CreateTexture(
    IDirect3DDevice9 *dev, UINT w, UINT h, UINT levels, DWORD usage,
    D3DFORMAT fmt, D3DPOOL pool, IDirect3DTexture9 **tex, HANDLE *shared
) {
    if ((usage & D3DUSAGE_RENDERTARGET) != 0 && levels <= 1) {
        if (g_shadow_res > 1 && ((w == 128 && h == 128) || (w == 64 && h == 64))) {
            UINT nw = w * (UINT)g_shadow_res;
            UINT nh = h * (UINT)g_shadow_res;
            if (nw > 2048) nw = 2048;
            if (nh > 2048) nh = 2048;
            w = nw;
            h = nh;
            g_shadow_tex_upscaled++;
        } else if (g_blur_quality > 1 &&
                   ((w == 160 && h == 120) || (w == 320 && h == 240) ||
                    (w == 256 && h == 256) || (w == 80 && h == 60) ||
                    (w == 32 && h == 32))) {
            UINT nw = w * (UINT)g_blur_quality;
            UINT nh = h * (UINT)g_blur_quality;
            if (nw > 2560) {
                nh = (nh * 2560u) / nw;
                nw = 2560;
            }
            if (nh > 2560) {
                nw = (nw * 2560u) / nh;
                nh = 2560;
            }
            w = nw;
            h = nh;
            g_blur_tex_upscaled++;
        }
    }
    return orig_CreateTexture(dev, w, h, levels, usage, fmt, pool, tex, shared);
}

static HRESULT STDMETHODCALLTYPE hook_SetTransform(
    IDirect3DDevice9 *dev, D3DTRANSFORMSTATETYPE state, const D3DMATRIX *mat
) {
    if (state == D3DTS_PROJECTION && mat &&
        (g_draw_dist_scale > 1.01f || (g_fov_override >= 75 && g_fov_override <= 120))) {
        /* Detect D3D perspective projection matrix (m._34 == 1 or -1, m._44 == 0) */
        if (fabsf(mat->_44) < 0.001f && fabsf(fabsf(mat->_34) - 1.0f) < 0.001f &&
            mat->_11 > 0.1f && mat->_22 > 0.3f && mat->_22 < 4.0f) {
            D3DMATRIX copy = *mat;

            if (g_fov_override >= 75 && g_fov_override <= 120) {
                float cur_hfov = 2.0f * atanf(1.0f / copy._11) * (180.0f / 3.14159265f);
                if (cur_hfov > 70.0f && cur_hfov < 115.0f) {
                    float aspect = copy._22 / copy._11;
                    float rad = ((float)g_fov_override * 0.5f) * (3.14159265f / 180.0f);
                    float new_x = 1.0f / tanf(rad);
                    copy._11 = new_x;
                    copy._22 = new_x * aspect;
                }
            }

            if (g_draw_dist_scale > 1.01f) {
                float sign = (copy._34 > 0.0f) ? 1.0f : -1.0f;
                float q = copy._33 * sign;
                if (q > 1.00001f && q < 1.2f && fabsf(copy._43) > 0.001f) {
                    float zn = -copy._43 / q;
                    float zf = (q * zn) / (q - 1.0f);
                    if (zn > 0.01f && zf > zn * 2.0f && zf < 500000.0f) {
                        float nzf = zf * g_draw_dist_scale;
                        if (nzf > 1000000.0f) nzf = 1000000.0f;
                        float nq = nzf / (nzf - zn);
                        copy._33 = nq * sign;
                        copy._43 = -nq * zn;
                    }
                }
            }

            return orig_SetTransform(dev, state, &copy);
        }
    }
    return orig_SetTransform(dev, state, mat);
}

static bool g_d3d_alpha_test_on = false;
static bool g_d3d_alpha_blend_on = false;
static bool g_d3d_zwrite_on = true;
static DWORD g_d3d_alpha_func = D3DCMP_GREATER;
static DWORD g_d3d_alpha_ref = 0;
static bool g_d3d_atoc_active = false;

static void sync_d3d_atoc(IDirect3DDevice9 *dev) {
    if (!g_alpha_to_cov || !orig_SetRenderState) return;
    bool want = g_d3d_alpha_test_on &&
                !g_d3d_alpha_blend_on &&
                g_d3d_zwrite_on &&
                (g_d3d_alpha_func == D3DCMP_GREATER || g_d3d_alpha_func == D3DCMP_GREATEREQUAL) &&
                g_d3d_alpha_ref >= 64;
    if (want != g_d3d_atoc_active) {
        g_d3d_atoc_active = want;
        DWORD atoc = want ? MAKEFOURCC('A', 'T', 'O', 'C') : 0;
        orig_SetRenderState(dev, D3DRS_ADAPTIVETESS_Y, atoc);
    }
}

static HRESULT STDMETHODCALLTYPE hook_SetRenderState(
    IDirect3DDevice9 *dev, D3DRENDERSTATETYPE state, DWORD value
) {
    if (g_fog_mode == FOG_OFF && state == D3DRS_FOGENABLE) {
        value = FALSE;
    } else if ((g_fog_mode == FOG_FAR || g_fog_mode == FOG_MINIMAL) &&
               (state == D3DRS_FOGSTART || state == D3DRS_FOGEND)) {
        float f = 0.0f;
        memcpy(&f, &value, sizeof(float));
        f *= (g_fog_mode == FOG_MINIMAL) ? 4.0f : 2.0f;
        memcpy(&value, &f, sizeof(DWORD));
    }

    HRESULT hr = orig_SetRenderState(dev, state, value);
    if (g_alpha_to_cov) {
        switch (state) {
        case D3DRS_ALPHATESTENABLE:
            g_d3d_alpha_test_on = (value != FALSE);
            sync_d3d_atoc(dev);
            break;
        case D3DRS_ALPHABLENDENABLE:
            g_d3d_alpha_blend_on = (value != FALSE);
            sync_d3d_atoc(dev);
            break;
        case D3DRS_ZWRITEENABLE:
            g_d3d_zwrite_on = (value != FALSE);
            sync_d3d_atoc(dev);
            break;
        case D3DRS_ALPHAFUNC:
            g_d3d_alpha_func = value;
            sync_d3d_atoc(dev);
            break;
        case D3DRS_ALPHAREF:
            g_d3d_alpha_ref = value;
            sync_d3d_atoc(dev);
            break;
        default:
            break;
        }
    }
    return hr;
}

static HRESULT STDMETHODCALLTYPE hook_SetSamplerState(
    IDirect3DDevice9 *dev, DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD value
) {
    if (g_af_level > 0) {
        if (type == D3DSAMP_MAXANISOTROPY) {
            value = (DWORD)g_af_level;
        } else if (type == D3DSAMP_MINFILTER && value == D3DTEXF_LINEAR) {
            value = D3DTEXF_ANISOTROPIC;
            orig_SetSamplerState(dev, sampler, D3DSAMP_MAXANISOTROPY, (DWORD)g_af_level);
        }
    }
    if (g_trilinear && type == D3DSAMP_MIPFILTER && value == D3DTEXF_POINT) {
        value = D3DTEXF_LINEAR;
    }
    if (fabsf(g_mip_bias) > 0.01f && type == D3DSAMP_MIPMAPLODBIAS) {
        memcpy(&value, &g_mip_bias, sizeof(DWORD));
    }
    return orig_SetSamplerState(dev, sampler, type, value);
}

static HRESULT STDMETHODCALLTYPE hook_CreateDevice(
    IDirect3D9 *d3d, UINT adapter, D3DDEVTYPE dev_type, HWND focus_wnd,
    DWORD behavior, D3DPRESENT_PARAMETERS *pp, IDirect3DDevice9 **out_dev
) {
    if (g_msaa_samples > 0 && pp) {
        apply_msaa_params(d3d, adapter, dev_type, pp);
    }
    HRESULT hr = orig_CreateDevice(d3d, adapter, dev_type, focus_wnd, behavior, pp, out_dev);
    if (SUCCEEDED(hr) && out_dev && *out_dev) {
        IDirect3DDevice9 *dev = *out_dev;
        if (!orig_Reset)           orig_Reset           = (fn_Reset)hook_vtable_slot(dev, 16, (void *)hook_Reset);
        if (!orig_Present)         orig_Present         = (fn_Present)hook_vtable_slot(dev, 17, (void *)hook_Present);
        if (!orig_CreateTexture)   orig_CreateTexture   = (fn_CreateTexture)hook_vtable_slot(dev, 23, (void *)hook_CreateTexture);
        if (!orig_SetTransform)    orig_SetTransform    = (fn_SetTransform)hook_vtable_slot(dev, 44, (void *)hook_SetTransform);
        if (!orig_SetRenderState)  orig_SetRenderState  = (fn_SetRenderState)hook_vtable_slot(dev, 57, (void *)hook_SetRenderState);
        if (!orig_SetSamplerState) orig_SetSamplerState = (fn_SetSamplerState)hook_vtable_slot(dev, 69, (void *)hook_SetSamplerState);
    }
    return hr;
}

extern "C" IDirect3D9 *WINAPI Proxy_Direct3DCreate9(UINT sdk_version) {
    load_config_once();
    if (!load_real_d3d9()) return nullptr;
    auto real_fn = (fn_Direct3DCreate9)GetProcAddress(g_real_d3d9, "Direct3DCreate9");
    if (!real_fn) return nullptr;
    IDirect3D9 *d3d = real_fn(sdk_version);
    if (d3d && !orig_CreateDevice) {
        orig_CreateDevice = (fn_CreateDevice)hook_vtable_slot(d3d, 16, (void *)hook_CreateDevice);
    }
    return d3d;
}

extern "C" HRESULT WINAPI Proxy_Direct3DCreate9Ex(UINT sdk_version, IDirect3D9Ex **out) {
    load_config_once();
    if (!load_real_d3d9()) return E_FAIL;
    auto real_fn = (fn_Direct3DCreate9Ex)GetProcAddress(g_real_d3d9, "Direct3DCreate9Ex");
    return real_fn ? real_fn(sdk_version, out) : E_NOTIMPL;
}

extern "C" int WINAPI Proxy_D3DPERF_BeginEvent(D3DCOLOR col, LPCWSTR name) {
    if (!load_real_d3d9()) return 0;
    auto fn = (fn_D3DPERF_BeginEvent)GetProcAddress(g_real_d3d9, "D3DPERF_BeginEvent");
    return fn ? fn(col, name) : 0;
}

extern "C" int WINAPI Proxy_D3DPERF_EndEvent(void) {
    if (!load_real_d3d9()) return 0;
    auto fn = (fn_D3DPERF_EndEvent)GetProcAddress(g_real_d3d9, "D3DPERF_EndEvent");
    return fn ? fn() : 0;
}

extern "C" void WINAPI Proxy_D3DPERF_SetMarker(D3DCOLOR col, LPCWSTR name) {
    if (!load_real_d3d9()) return;
    auto fn = (fn_D3DPERF_SetMarker)GetProcAddress(g_real_d3d9, "D3DPERF_SetMarker");
    if (fn) fn(col, name);
}

extern "C" void WINAPI Proxy_D3DPERF_SetRegion(D3DCOLOR col, LPCWSTR name) {
    if (!load_real_d3d9()) return;
    auto fn = (fn_D3DPERF_SetRegion)GetProcAddress(g_real_d3d9, "D3DPERF_SetRegion");
    if (fn) fn(col, name);
}

extern "C" BOOL WINAPI Proxy_D3DPERF_QueryRepeatFrame(void) {
    if (!load_real_d3d9()) return FALSE;
    auto fn = (fn_D3DPERF_QueryRepeatFrame)GetProcAddress(g_real_d3d9, "D3DPERF_QueryRepeatFrame");
    return fn ? fn() : FALSE;
}

extern "C" void WINAPI Proxy_D3DPERF_SetOptions(DWORD opts) {
    if (!load_real_d3d9()) return;
    auto fn = (fn_D3DPERF_SetOptions)GetProcAddress(g_real_d3d9, "D3DPERF_SetOptions");
    if (fn) fn(opts);
}

extern "C" DWORD WINAPI Proxy_D3DPERF_GetStatus(void) {
    if (!load_real_d3d9()) return 0;
    auto fn = (fn_D3DPERF_GetStatus)GetProcAddress(g_real_d3d9, "D3DPERF_GetStatus");
    return fn ? fn() : 0;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_DETACH && g_real_d3d9) {
        FreeLibrary(g_real_d3d9);
        g_real_d3d9 = nullptr;
    }
    return TRUE;
}
