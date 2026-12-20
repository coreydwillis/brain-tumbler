/*
 * xinput1_3.dll: Optional 32-bit Windows XInput proxy for Psychonauts (2005).
 *
 * Installed as <game_dir>/xinput1_3.dll only when controller hot-plug / slot routing
 * or Switch A/B & X/Y button swap is enabled in Psychonauts Launcher, and removed
 * automatically when disabled. Never overwrites third-party xinput1_3.dll wrappers
 * (identified via PSYLAUNCHER_XINPUT_PROXY_V1).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <guiddef.h>
#include <xinput.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

/* Marker inspected by Psychonauts Launcher before installing/removing xinput1_3.dll */
extern "C" __declspec(dllexport) const char PSYCONTROLLER_PROXY_SIGNATURE[] = "PSYLAUNCHER_XINPUT_PROXY_V1";

typedef DWORD (WINAPI *fn_XInputGetState)(DWORD, XINPUT_STATE *);
typedef DWORD (WINAPI *fn_XInputSetState)(DWORD, XINPUT_VIBRATION *);
typedef DWORD (WINAPI *fn_XInputGetCapabilities)(DWORD, DWORD, XINPUT_CAPABILITIES *);
typedef void  (WINAPI *fn_XInputEnable)(BOOL);
typedef DWORD (WINAPI *fn_XInputGetBatteryInformation)(DWORD, BYTE, XINPUT_BATTERY_INFORMATION *);
typedef DWORD (WINAPI *fn_XInputGetKeystroke)(DWORD, DWORD, PXINPUT_KEYSTROKE);
typedef DWORD (WINAPI *fn_XInputGetDSoundAudioDeviceGuids)(DWORD, GUID *, GUID *);

static HMODULE g_real_xinput = nullptr;
static fn_XInputGetState                 p_XInputGetState = nullptr;
static fn_XInputSetState                 p_XInputSetState = nullptr;
static fn_XInputGetCapabilities          p_XInputGetCapabilities = nullptr;
static fn_XInputEnable                   p_XInputEnable = nullptr;
static fn_XInputGetBatteryInformation    p_XInputGetBatteryInformation = nullptr;
static fn_XInputGetKeystroke             p_XInputGetKeystroke = nullptr;
static fn_XInputGetDSoundAudioDeviceGuids p_XInputGetDSoundAudioDeviceGuids = nullptr;

static bool  g_cfg_loaded = false;
static int   g_hotplug_enabled = 1;
static int   g_swap_abxy = 0;
static int   g_trigger_deadzone = 12;
static DWORD g_active_slot = 0;

static void get_game_dir_w(wchar_t *out, size_t out_sz) {
    DWORD n = GetModuleFileNameW(nullptr, out, (DWORD)out_sz);
    if (n == 0 || n >= out_sz) {
        out[0] = L'\0';
        return;
    }
    wchar_t *slash = wcsrchr(out, L'\\');
    if (slash) *slash = L'\0';
}

static void apply_ctrl_kv(const char *key, const char *val) {
    if (!key || !val || !*val) return;
    if (_stricmp(key, "PSY_CTRL_HOTPLUG") == 0) {
        g_hotplug_enabled = (atoi(val) != 0) ? 1 : 0;
    } else if (_stricmp(key, "PSY_CTRL_SWAP_ABXY") == 0) {
        g_swap_abxy = (atoi(val) != 0) ? 1 : 0;
    } else if (_stricmp(key, "PSY_CTRL_TRIGGER_DEADZONE") == 0) {
        int dz = atoi(val);
        if (dz >= 0 && dz <= 128) g_trigger_deadzone = dz;
    }
}

static void load_config_once() {
    if (g_cfg_loaded) return;
    g_cfg_loaded = true;

    wchar_t dir[MAX_PATH];
    get_game_dir_w(dir, MAX_PATH);
    if (dir[0]) {
        wchar_t ini_path[MAX_PATH];
        _snwprintf_s(ini_path, MAX_PATH, _TRUNCATE, L"%s\\psycontroller.ini", dir);
        FILE *fp = nullptr;
        if (_wfopen_s(&fp, ini_path, L"r") == 0 && fp) {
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
                apply_ctrl_kv(k, v);
            }
            fclose(fp);
        }
    }

    static const char *env_keys[] = {
        "PSY_CTRL_HOTPLUG",
        "PSY_CTRL_SWAP_ABXY",
        "PSY_CTRL_TRIGGER_DEADZONE",
    };
    for (size_t i = 0; i < sizeof(env_keys) / sizeof(env_keys[0]); i++) {
        char buf[64];
        DWORD n = GetEnvironmentVariableA(env_keys[i], buf, sizeof(buf));
        if (n > 0 && n < sizeof(buf)) {
            apply_ctrl_kv(env_keys[i], buf);
        }
    }
}

static bool load_real_xinput() {
    if (g_real_xinput) return true;
    wchar_t sys_dir[MAX_PATH];
    UINT n = GetSystemDirectoryW(sys_dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return false;

    static const wchar_t *candidates[] = {
        L"xinput1_3.dll",
        L"xinput1_4.dll",
        L"xinput9_1_0.dll",
    };
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        wchar_t dll_path[MAX_PATH];
        _snwprintf_s(dll_path, MAX_PATH, _TRUNCATE, L"%s\\%s", sys_dir, candidates[i]);
        g_real_xinput = LoadLibraryW(dll_path);
        if (g_real_xinput) break;
    }
    if (!g_real_xinput) return false;

    p_XInputGetState                  = (fn_XInputGetState)GetProcAddress(g_real_xinput, "XInputGetState");
    p_XInputSetState                  = (fn_XInputSetState)GetProcAddress(g_real_xinput, "XInputSetState");
    p_XInputGetCapabilities           = (fn_XInputGetCapabilities)GetProcAddress(g_real_xinput, "XInputGetCapabilities");
    p_XInputEnable                    = (fn_XInputEnable)GetProcAddress(g_real_xinput, "XInputEnable");
    p_XInputGetBatteryInformation     = (fn_XInputGetBatteryInformation)GetProcAddress(g_real_xinput, "XInputGetBatteryInformation");
    p_XInputGetKeystroke              = (fn_XInputGetKeystroke)GetProcAddress(g_real_xinput, "XInputGetKeystroke");
    p_XInputGetDSoundAudioDeviceGuids = (fn_XInputGetDSoundAudioDeviceGuids)GetProcAddress(g_real_xinput, "XInputGetDSoundAudioDeviceGuids");
    return p_XInputGetState != nullptr;
}

static bool has_active_input(const XINPUT_GAMEPAD &gp) {
    if (gp.wButtons != 0) return true;
    if (gp.bLeftTrigger >= (BYTE)g_trigger_deadzone || gp.bRightTrigger >= (BYTE)g_trigger_deadzone) return true;
    if (gp.sThumbLX > 10000 || gp.sThumbLX < -10000 || gp.sThumbLY > 10000 || gp.sThumbLY < -10000) return true;
    if (gp.sThumbRX > 10000 || gp.sThumbRX < -10000 || gp.sThumbRY > 10000 || gp.sThumbRY < -10000) return true;
    return false;
}

static void filter_and_remap_state(XINPUT_STATE *pState) {
    if (!pState) return;
    XINPUT_GAMEPAD &gp = pState->Gamepad;

    /* Filter tiny trigger noise */
    if (gp.bLeftTrigger < (BYTE)g_trigger_deadzone) gp.bLeftTrigger = 0;
    if (gp.bRightTrigger < (BYTE)g_trigger_deadzone) gp.bRightTrigger = 0;

    /* Optional Nintendo Switch face-button swap (A <-> B, X <-> Y) */
    if (g_swap_abxy) {
        WORD b = gp.wButtons;
        WORD swapped = b & (WORD)~(XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B | XINPUT_GAMEPAD_X | XINPUT_GAMEPAD_Y);
        if (b & XINPUT_GAMEPAD_A) swapped |= XINPUT_GAMEPAD_B;
        if (b & XINPUT_GAMEPAD_B) swapped |= XINPUT_GAMEPAD_A;
        if (b & XINPUT_GAMEPAD_X) swapped |= XINPUT_GAMEPAD_Y;
        if (b & XINPUT_GAMEPAD_Y) swapped |= XINPUT_GAMEPAD_X;
        gp.wButtons = swapped;
    }
}

extern "C" DWORD WINAPI Proxy_XInputGetState(DWORD dwUserIndex, XINPUT_STATE *pState) {
    load_config_once();
    if (!pState) return ERROR_BAD_ARGUMENTS;
    if (!load_real_xinput() || !p_XInputGetState) {
        if (dwUserIndex == 0 && g_hotplug_enabled) {
            memset(pState, 0, sizeof(XINPUT_STATE));
            pState->dwPacketNumber = 1;
            return ERROR_SUCCESS;
        }
        return ERROR_DEVICE_NOT_CONNECTED;
    }

    if (dwUserIndex != 0) {
        DWORD r = p_XInputGetState(dwUserIndex, pState);
        if (r == ERROR_SUCCESS) filter_and_remap_state(pState);
        return r;
    }

    /* Route any active XInput slot (0..3) to slot 0 */
    XINPUT_STATE cur_state;
    memset(&cur_state, 0, sizeof(cur_state));
    DWORD cur_res = p_XInputGetState(g_active_slot, &cur_state);

    if (cur_res == ERROR_SUCCESS) {
        /* If the current slot is idle, check whether another slot has active input */
        if (!has_active_input(cur_state.Gamepad)) {
            for (DWORD s = 0; s < XUSER_MAX_COUNT; s++) {
                if (s == g_active_slot) continue;
                XINPUT_STATE cand;
                memset(&cand, 0, sizeof(cand));
                if (p_XInputGetState(s, &cand) == ERROR_SUCCESS && has_active_input(cand.Gamepad)) {
                    g_active_slot = s;
                    cur_state = cand;
                    break;
                }
            }
        }
        *pState = cur_state;
        filter_and_remap_state(pState);
        return ERROR_SUCCESS;
    }

    /* Active slot disconnected; scan all 4 slots for any connected controller */
    for (DWORD s = 0; s < XUSER_MAX_COUNT; s++) {
        XINPUT_STATE cand;
        memset(&cand, 0, sizeof(cand));
        if (p_XInputGetState(s, &cand) == ERROR_SUCCESS) {
            g_active_slot = s;
            *pState = cand;
            filter_and_remap_state(pState);
            return ERROR_SUCCESS;
        }
    }

    /* No controller attached yet: report neutral connected state so Psychonauts enables hot-plug */
    if (g_hotplug_enabled) {
        memset(pState, 0, sizeof(XINPUT_STATE));
        pState->dwPacketNumber = 1;
        return ERROR_SUCCESS;
    }
    return ERROR_DEVICE_NOT_CONNECTED;
}

extern "C" DWORD WINAPI Proxy_XInputSetState(DWORD dwUserIndex, XINPUT_VIBRATION *pVibration) {
    load_config_once();
    if (!load_real_xinput() || !p_XInputSetState) {
        return (dwUserIndex == 0 && g_hotplug_enabled) ? ERROR_SUCCESS : ERROR_DEVICE_NOT_CONNECTED;
    }
    DWORD slot = (dwUserIndex == 0) ? g_active_slot : dwUserIndex;
    DWORD r = p_XInputSetState(slot, pVibration);
    if (r != ERROR_SUCCESS && dwUserIndex == 0 && g_hotplug_enabled) {
        return ERROR_SUCCESS;
    }
    return r;
}

extern "C" DWORD WINAPI Proxy_XInputGetCapabilities(DWORD dwUserIndex, DWORD dwFlags, XINPUT_CAPABILITIES *pCapabilities) {
    load_config_once();
    if (!pCapabilities) return ERROR_BAD_ARGUMENTS;
    if (load_real_xinput() && p_XInputGetCapabilities) {
        if (dwUserIndex == 0) {
            if (p_XInputGetCapabilities(g_active_slot, dwFlags, pCapabilities) == ERROR_SUCCESS) {
                return ERROR_SUCCESS;
            }
            for (DWORD s = 0; s < XUSER_MAX_COUNT; s++) {
                if (p_XInputGetCapabilities(s, dwFlags, pCapabilities) == ERROR_SUCCESS) {
                    g_active_slot = s;
                    return ERROR_SUCCESS;
                }
            }
        } else {
            return p_XInputGetCapabilities(dwUserIndex, dwFlags, pCapabilities);
        }
    }

    if (dwUserIndex == 0 && g_hotplug_enabled) {
        memset(pCapabilities, 0, sizeof(XINPUT_CAPABILITIES));
        pCapabilities->Type = XINPUT_DEVTYPE_GAMEPAD;
        pCapabilities->SubType = XINPUT_DEVSUBTYPE_GAMEPAD;
        pCapabilities->Gamepad.wButtons = 0xFFFF;
        pCapabilities->Gamepad.bLeftTrigger = 0xFF;
        pCapabilities->Gamepad.bRightTrigger = 0xFF;
        pCapabilities->Gamepad.sThumbLX = -1;
        pCapabilities->Gamepad.sThumbLY = -1;
        pCapabilities->Gamepad.sThumbRX = -1;
        pCapabilities->Gamepad.sThumbRY = -1;
        pCapabilities->Vibration.wLeftMotorSpeed = 0xFFFF;
        pCapabilities->Vibration.wRightMotorSpeed = 0xFFFF;
        return ERROR_SUCCESS;
    }
    return ERROR_DEVICE_NOT_CONNECTED;
}

extern "C" void WINAPI Proxy_XInputEnable(BOOL enable) {
    load_config_once();
    if (load_real_xinput() && p_XInputEnable) {
        p_XInputEnable(enable);
    }
}

extern "C" DWORD WINAPI Proxy_XInputGetBatteryInformation(DWORD dwUserIndex, BYTE devType, XINPUT_BATTERY_INFORMATION *pBatteryInformation) {
    load_config_once();
    if (!load_real_xinput() || !p_XInputGetBatteryInformation) {
        return ERROR_DEVICE_NOT_CONNECTED;
    }
    DWORD slot = (dwUserIndex == 0) ? g_active_slot : dwUserIndex;
    return p_XInputGetBatteryInformation(slot, devType, pBatteryInformation);
}

extern "C" DWORD WINAPI Proxy_XInputGetKeystroke(DWORD dwUserIndex, DWORD dwReserved, PXINPUT_KEYSTROKE pKeystroke) {
    load_config_once();
    if (!load_real_xinput() || !p_XInputGetKeystroke) {
        return ERROR_EMPTY;
    }
    DWORD slot = (dwUserIndex == 0) ? g_active_slot : dwUserIndex;
    return p_XInputGetKeystroke(slot, dwReserved, pKeystroke);
}

extern "C" DWORD WINAPI Proxy_XInputGetDSoundAudioDeviceGuids(DWORD dwUserIndex, GUID *pDSoundRenderGuid, GUID *pDSoundCaptureGuid) {
    load_config_once();
    if (!load_real_xinput() || !p_XInputGetDSoundAudioDeviceGuids) {
        if (pDSoundRenderGuid) memset(pDSoundRenderGuid, 0, sizeof(GUID));
        if (pDSoundCaptureGuid) memset(pDSoundCaptureGuid, 0, sizeof(GUID));
        return ERROR_DEVICE_NOT_CONNECTED;
    }
    DWORD slot = (dwUserIndex == 0) ? g_active_slot : dwUserIndex;
    return p_XInputGetDSoundAudioDeviceGuids(slot, pDSoundRenderGuid, pDSoundCaptureGuid);
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID lpvReserved) {
    if (reason == DLL_PROCESS_DETACH && lpvReserved == nullptr && g_real_xinput) {
        FreeLibrary(g_real_xinput);
        g_real_xinput = nullptr;
    }
    return TRUE;
}
