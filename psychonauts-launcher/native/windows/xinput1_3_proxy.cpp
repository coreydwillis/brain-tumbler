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
#include <atomic>
#include <mutex>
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
static std::atomic<DWORD> g_active_slot{0};   /* also written by the watcher thread */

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

static void load_config() {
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

/* The game may call in from several threads. Whoever comes second waits until the settings are complete. */
static void load_config_once() {
    static std::once_flag once;
    std::call_once(once, load_config);
}

static bool find_real_xinput() {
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

static bool load_real_xinput() {
    static std::once_flag once;
    std::call_once(once, [] { find_real_xinput(); });
    return g_real_xinput != nullptr;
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

/*
 * Hot-plug. Psychonauts asks for a controller once, at startup, and keeps the answer in a one-byte
 * flag. While the flag is set it shows controller button names everywhere, so the answer has to be true:
 * saying "connected" with no controller there gives keyboard players controller prompts. Instead, a
 * watcher keeps the flag right as a controller comes and goes.
 *
 * The flag's address comes from the game's own instruction that sets it, "mov byte ptr [flag], 1".
 * In a version where that instruction isn't found, a controller has to be on when the game starts.
 */
static const DWORD kWatchMs = 1000;
static const DWORD kSetFlagRva = 0x2A57;
static volatile unsigned char *g_pad_flag = nullptr;
static std::atomic<bool> g_pad_seen{false};   /* a real controller was there at some point this session */
static std::atomic<DWORD> g_last_scan{0};

static bool find_connected_slot(XINPUT_STATE *pState) {
    for (DWORD s = 0; s < XUSER_MAX_COUNT; s++) {
        XINPUT_STATE cand;
        memset(&cand, 0, sizeof(cand));
        if (p_XInputGetState(s, &cand) == ERROR_SUCCESS) {
            g_active_slot = s;
            if (pState) *pState = cand;
            return true;
        }
    }
    return false;
}

static volatile unsigned char *find_pad_flag(unsigned char *base) {
    if (!base) return nullptr;
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    const IMAGE_NT_HEADERS32 *nt = (const IMAGE_NT_HEADERS32 *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386) return nullptr;
    const DWORD size = nt->OptionalHeader.SizeOfImage;
    if (size < kSetFlagRva + 9) return nullptr;

    /* mov byte ptr [flag], 1 / xor eax, eax */
    const unsigned char *code = base + kSetFlagRva;
    if (code[0] != 0xC6 || code[1] != 0x05 || code[6] != 1 || code[7] != 0x33 || code[8] != 0xC0) return nullptr;
    DWORD address = 0;
    memcpy(&address, code + 2, sizeof(address));
    const DWORD rva = address - (DWORD)(ULONG_PTR)base;
    if (rva >= size) return nullptr;
    const IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
        if (rva >= sec->VirtualAddress && rva - sec->VirtualAddress < sec->Misc.VirtualSize)
            return (sec->Characteristics & IMAGE_SCN_MEM_WRITE) ? base + rva : nullptr;
    }
    return nullptr;
}

/* One look at the controllers. `misses` counts looks in a row without one: the flag is cleared on the
 * second, so the game first sees every button let go. */
static void watch_once(int *misses) {
    if (find_connected_slot(nullptr)) {
        *misses = 0;
        g_pad_seen = true;
        if (g_pad_flag) *g_pad_flag = 1;
    } else if (++*misses >= 2 && g_pad_flag) {
        *g_pad_flag = 0;
    }
}

static DWORD WINAPI watch_controllers(LPVOID) {
    int misses = 0;
    for (;;) {
        Sleep(kWatchMs);
        watch_once(&misses);
    }
}

static void start_watching_once() {
    static std::atomic<bool> started{false};
    if (!g_hotplug_enabled || started.exchange(true)) return; /* one thread, whoever calls first */
    g_pad_flag = find_pad_flag((unsigned char *)GetModuleHandleW(nullptr));
    if (!g_pad_flag) return;
    /* The thread runs until the game exits, so this DLL must stay loaded that long too, even if the game
     * calls FreeLibrary. Waiting for the thread in DllMain instead could deadlock. */
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                            (LPCWSTR)(void *)&watch_controllers, &self)) {
        return;
    }
    HANDLE thread = CreateThread(nullptr, 0, watch_controllers, nullptr, 0, nullptr);
    if (thread) CloseHandle(thread);
}

extern "C" DWORD WINAPI Proxy_XInputGetState(DWORD dwUserIndex, XINPUT_STATE *pState) {
    load_config_once();
    if (!pState) return ERROR_BAD_ARGUMENTS;
    if (!load_real_xinput() || !p_XInputGetState) return ERROR_DEVICE_NOT_CONNECTED;

    if (dwUserIndex != 0) {
        DWORD r = p_XInputGetState(dwUserIndex, pState);
        if (r == ERROR_SUCCESS) filter_and_remap_state(pState);
        return r;
    }
    start_watching_once();

    /* Route any active XInput slot (0..3) to slot 0 */
    const DWORD active = g_active_slot;
    XINPUT_STATE cur_state;
    memset(&cur_state, 0, sizeof(cur_state));
    DWORD cur_res = p_XInputGetState(active, &cur_state);

    if (cur_res == ERROR_SUCCESS) {
        g_pad_seen = true;
        /* If the current slot is idle, check whether another slot has active input */
        if (!has_active_input(cur_state.Gamepad)) {
            for (DWORD s = 0; s < XUSER_MAX_COUNT; s++) {
                if (s == active) continue;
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

    /* Active slot disconnected. Asking about empty slots is slow, so after the first look this only
     * looks again once a second. */
    const DWORD now = GetTickCount();
    DWORD last = g_last_scan;
    if ((last == 0 || now - last >= kWatchMs) && g_last_scan.compare_exchange_strong(last, now ? now : 1)) {
        if (find_connected_slot(pState)) {
            g_pad_seen = true;
            filter_and_remap_state(pState);
            return ERROR_SUCCESS;
        }
    }

    /* A controller that was there and dropped out: every button let go, until it's back */
    if (g_hotplug_enabled && g_pad_seen) {
        memset(pState, 0, sizeof(XINPUT_STATE));
        pState->dwPacketNumber = now;
        return ERROR_SUCCESS;
    }
    return ERROR_DEVICE_NOT_CONNECTED;
}

extern "C" DWORD WINAPI Proxy_XInputSetState(DWORD dwUserIndex, XINPUT_VIBRATION *pVibration) {
    load_config_once();
    if (!load_real_xinput() || !p_XInputSetState) {
        return ERROR_DEVICE_NOT_CONNECTED;
    }
    DWORD slot = (dwUserIndex == 0) ? g_active_slot.load() : dwUserIndex;
    DWORD r = p_XInputSetState(slot, pVibration);
    if (r != ERROR_SUCCESS && dwUserIndex == 0 && g_hotplug_enabled && g_pad_seen) {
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
    DWORD slot = (dwUserIndex == 0) ? g_active_slot.load() : dwUserIndex;
    return p_XInputGetBatteryInformation(slot, devType, pBatteryInformation);
}

extern "C" DWORD WINAPI Proxy_XInputGetKeystroke(DWORD dwUserIndex, DWORD dwReserved, PXINPUT_KEYSTROKE pKeystroke) {
    load_config_once();
    if (!load_real_xinput() || !p_XInputGetKeystroke) {
        return ERROR_EMPTY;
    }
    DWORD slot = (dwUserIndex == 0) ? g_active_slot.load() : dwUserIndex;
    return p_XInputGetKeystroke(slot, dwReserved, pKeystroke);
}

extern "C" DWORD WINAPI Proxy_XInputGetDSoundAudioDeviceGuids(DWORD dwUserIndex, GUID *pDSoundRenderGuid, GUID *pDSoundCaptureGuid) {
    load_config_once();
    if (!load_real_xinput() || !p_XInputGetDSoundAudioDeviceGuids) {
        if (pDSoundRenderGuid) memset(pDSoundRenderGuid, 0, sizeof(GUID));
        if (pDSoundCaptureGuid) memset(pDSoundCaptureGuid, 0, sizeof(GUID));
        return ERROR_DEVICE_NOT_CONNECTED;
    }
    DWORD slot = (dwUserIndex == 0) ? g_active_slot.load() : dwUserIndex;
    return p_XInputGetDSoundAudioDeviceGuids(slot, pDSoundRenderGuid, pDSoundCaptureGuid);
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID lpvReserved) {
    if (reason == DLL_PROCESS_DETACH && lpvReserved == nullptr && g_real_xinput) {
        FreeLibrary(g_real_xinput);
        g_real_xinput = nullptr;
    }
    return TRUE;
}
