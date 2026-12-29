#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>

#include "adapter/engine_adapter.h"
#include "adapter/game_menu_probe.h"
#include "adapter/lua_bridge_script.h"
#include "adapter/save_block.h"
#include "adapter/video_skip_filter.h"
#include "adapter/win32_scanner.h"
#include "core/autosave_path.h"
#include "core/config.h"
#include "core/crash_note.h"
#include "core/frame_stack.h"
#include "core/log_names.h"
#include "core/log_tag.h"
#include "core/multiplayer_start.h"
#include "core/server_console.h"
#include "core/profile_settings_sync.h"
#include "core/win32_input_hook.h"
#include "mods/character_asset_cache.h"
#include "mods/character_registry.h"
#include "mods/gamemode_manager.h"
#include "mods/lua_mod_host.h"
#include "net/discord_presence.h"
#include "net/network_manager.h"
#include "ui/brain_menu.h"
#include "ui/ingame_overlay_controller.h"
#include "ui/win32_hud_overlay.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

namespace psycoop {

namespace {

struct EScriptVM;
struct lua_State;

using LuaDoStringFn  = int (__cdecl*)(lua_State*, const char*);
using LuaGetGlobalFn = void (__cdecl*)(lua_State*, const char*);
using LuaGetTopFn    = int (__cdecl*)(lua_State*);
using LuaSetTopFn    = void (__cdecl*)(lua_State*, int);
using LuaToNumberFn  = float (__cdecl*)(lua_State*, int);
using LuaToStringFn  = const char* (__cdecl*)(lua_State*, int);
using LuaTypeFn      = int (__cdecl*)(lua_State*, int);

// Lua 4.0 type constants: LUA_TUSERDATA=0, LUA_TNIL=1, LUA_TNUMBER=2, LUA_TSTRING=3, LUA_TTABLE=4, LUA_TFUNCTION=5
constexpr int kLuaTNumber = 2;
constexpr int kLuaTString = 3;

HMODULE g_self_module = nullptr;

std::string resolve_module_dir() {
    char path[MAX_PATH] = {};
    DWORD len = GetModuleFileNameA(g_self_module, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return {};
    }
    std::string full(path, len);
    const std::size_t slash = full.find_last_of("\\/");
    return (slash == std::string::npos) ? std::string{} : full.substr(0, slash + 1);
}

std::string resolve_win_path(const char* filename) {
    const std::string dir = resolve_module_dir();
    return dir.empty() ? std::string(filename) : (dir + filename);
}

std::string g_win_log_role = "standby";
std::atomic<DWORD> g_main_thread_id{0};

void init_win_log_files(const std::string& role) {
    g_win_log_role = (role == "host" || role == "client") ? role : "standby";
    {
        std::ofstream clear_role(resolve_win_path(("brain-tumbler-" + g_win_log_role + ".log").c_str()), std::ios::trunc);
    }
    std::ofstream combined(resolve_win_path("brain-tumbler.log"), std::ios::app);
    if (combined.is_open()) {
        combined << "\n--- multiplayer session (" << g_win_log_role << ") " << log_time(std::time(nullptr), "%Y-%m-%d %H:%M") << LogNames::kMark << " ---\n";
    }
}

void write_win_log(const std::string& msg) {
    const std::string clean = log_names().clean(msg);
    OutputDebugStringA((clean + "\n").c_str());
    {
        std::ofstream out(resolve_win_path(("brain-tumbler-" + g_win_log_role + ".log").c_str()), std::ios::app);
        if (out.is_open()) {
            out << clean << "\n";
        }
    }
    {
        std::ofstream out(resolve_win_path("brain-tumbler.log"), std::ios::app);
        if (out.is_open()) {
            out << log_tag().text(g_win_log_role, std::time(nullptr)) << clean << "\n";
        }
    }
}

LPTOP_LEVEL_EXCEPTION_FILTER g_prev_exception_filter = nullptr;
PVOID g_first_exception_handler = nullptr;
bool g_watching_for_crashes = false;
CrashNote g_crash_note;
char g_crash_log_paths[2][MAX_PATH] = {};

// Lets one thread at a time write a crash line. Another waits its turn, but not for long: the first may be stuck.
// A crash while writing one gets none of its own.
class CrashTurn {
public:
    CrashTurn() {
        const DWORD me = GetCurrentThreadId();
        for (int tries = 0; tries < 200; ++tries) {
            DWORD owner = 0;
            if (owner_.compare_exchange_strong(owner, me)) {
                mine_ = true;
                return;
            }
            if (owner == me) return;
            Sleep(5);
        }
    }
    ~CrashTurn() {
        if (mine_) owner_.store(0);
    }
    CrashTurn(const CrashTurn&) = delete;
    CrashTurn& operator=(const CrashTurn&) = delete;
    explicit operator bool() const { return mine_; }

private:
    static inline std::atomic<DWORD> owner_{0};
    bool mine_ = false;
};

// Writes where the game stopped. The memory it used may be damaged, so this asks for none.
// `what` says whether the game may still recover.
void write_crash_line(const EXCEPTION_POINTERS* ep, const char* what) {
    static char line[1600];   // only used in a CrashTurn
    std::size_t n = 0;
    const auto add = [&n](const char* format, auto... values) {
        const int wrote = std::snprintf(line + n, sizeof(line) - n, format, values...);
        if (wrote > 0) n = std::min(n + static_cast<std::size_t>(wrote), sizeof(line) - 1);
    };
    const auto addr = reinterpret_cast<std::uintptr_t>(ep->ExceptionRecord->ExceptionAddress);
    char mod_name[MAX_PATH] = "unknown";
    std::uintptr_t mod_base = 0;
    HMODULE hm = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(addr), &hm) && hm) {
        mod_base = reinterpret_cast<std::uintptr_t>(hm);
        GetModuleFileNameA(hm, mod_name, MAX_PATH);
    }
    SYSTEMTIME now{};
    GetLocalTime(&now);
    add("[%02u:%02u:%02u] [multiplayer] CRASH %s exception=0x%lx addr=0x%zx mod=%s offset=0x%zx",
        static_cast<unsigned>(now.wHour), static_cast<unsigned>(now.wMinute), static_cast<unsigned>(now.wSecond),
        what, static_cast<unsigned long>(ep->ExceptionRecord->ExceptionCode), static_cast<std::size_t>(addr), mod_name,
        static_cast<std::size_t>(mod_base ? addr - mod_base : 0));
    if (ep->ExceptionRecord->NumberParameters >= 2) {
        add(" rw=%zx fault_va=0x%zx", static_cast<std::size_t>(ep->ExceptionRecord->ExceptionInformation[0]),
            static_cast<std::size_t>(ep->ExceptionRecord->ExceptionInformation[1]));
    }
    // The game's thread writes the note, so only that thread can read it safely
    if (GetCurrentThreadId() == g_main_thread_id.load(std::memory_order_acquire)) {
        add(" level=%s %s=[%s]", *g_crash_note.level() ? g_crash_note.level() : "none",
            g_crash_note.running() ? "during" : "last", g_crash_note.call());
    } else {
        add(" on another thread");
    }
#if defined(_M_IX86)
    if (const CONTEXT* c = ep->ContextRecord) {
        add(" eax=0x%lx ecx=0x%lx edx=0x%lx esi=0x%lx edi=0x%lx esp=0x%lx ebp=0x%lx callers=[", c->Eax, c->Ecx, c->Edx,
            c->Esi, c->Edi, c->Esp, c->Ebp);
        // Walk the EBP frames to see the callers inside Psychonauts.exe / dinput8.dll
        auto* frame = reinterpret_cast<std::uintptr_t*>(c->Ebp);
        for (int i = 0; i < 16 && frame; ++i) {
            if (IsBadReadPtr(frame, sizeof(std::uintptr_t) * 2)) break;
            add(i > 0 ? ",0x%zx" : "0x%zx", static_cast<std::size_t>(frame[1]));
            auto* next = reinterpret_cast<std::uintptr_t*>(frame[0]);
            if (next <= frame) break;
            frame = next;
        }
        add("]");
    }
#endif
    add("\r\n");
    for (const char* path : g_crash_log_paths) {
        const HANDLE file = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                                        FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) continue;
        DWORD wrote = 0;
        WriteFile(file, line, static_cast<DWORD>(n), &wrote, nullptr);
        CloseHandle(file);
    }
}

// The game runs its main loop inside a catch-all when it starts with Steam's library, so most of its
// crashes end it without a word and never count as unhandled. This sees them first. It also sees the few
// that a library recovers from. Those can come many times over, so each place gets at most one line a second.
LONG CALLBACK psycoop_first_exception_handler(EXCEPTION_POINTERS* ep) {
    static CrashRepeats repeats;
    if (!ep || !ep->ExceptionRecord || !is_crash_code(ep->ExceptionRecord->ExceptionCode)) return EXCEPTION_CONTINUE_SEARCH;
    if (GetCurrentThreadId() != g_main_thread_id.load(std::memory_order_acquire)) return EXCEPTION_CONTINUE_SEARCH;
    const CrashTurn turn;
    if (turn && repeats.worth_a_line(reinterpret_cast<std::uintptr_t>(ep->ExceptionRecord->ExceptionAddress), GetTickCount())) {
        write_crash_line(ep, "seen");
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

// This one always ends the game, so it always gets a line, even right after the same one was seen
LONG WINAPI psycoop_unhandled_exception_filter(EXCEPTION_POINTERS* ep) {
    if (ep && ep->ExceptionRecord) {
        if (const CrashTurn turn; turn) write_crash_line(ep, "unhandled");
    }
    return g_prev_exception_filter ? g_prev_exception_filter(ep) : EXCEPTION_CONTINUE_SEARCH;
}

void watch_for_crashes() {
    const std::string names[] = {"brain-tumbler.log", "brain-tumbler-" + g_win_log_role + ".log"};
    for (std::size_t i = 0; i < 2; ++i) {
        std::snprintf(g_crash_log_paths[i], sizeof(g_crash_log_paths[i]), "%s", resolve_win_path(names[i].c_str()).c_str());
    }
    ULONG spare = 32 * 1024; // room to write the line when the stack is what ran out
    SetThreadStackGuarantee(&spare);
    g_watching_for_crashes = true;
    g_first_exception_handler = AddVectoredExceptionHandler(1, psycoop_first_exception_handler);
    g_prev_exception_filter = SetUnhandledExceptionFilter(psycoop_unhandled_exception_filter);
}

// Before this library leaves a game that goes on, so Windows doesn't call what's no longer there
void stop_watching_for_crashes() {
    if (!g_watching_for_crashes) return;
    g_watching_for_crashes = false;
    if (g_first_exception_handler) RemoveVectoredExceptionHandler(g_first_exception_handler);
    g_first_exception_handler = nullptr;
    const auto current = SetUnhandledExceptionFilter(g_prev_exception_filter);
    if (current != psycoop_unhandled_exception_filter) SetUnhandledExceptionFilter(current);   // someone else's
}

HMODULE g_real_dinput8 = nullptr;
bool multiplayer_requested = false; // on, or asleep
std::atomic<bool> g_running{false};
std::thread g_worker_thread;
Win32HudOverlay g_win_hud;
std::atomic<bool> g_mp_active{false};
AutosaveGuard g_autosave_guard;
std::atomic<bool> g_skip_intro{false};
std::atomic<bool> g_keep_cutscenes{true};
std::atomic<bool> g_show_story_intro{false};

using BinkOpenFn = void* (WINAPI*)(const char*, std::uint32_t);
using GetFileAttributesAFn = DWORD (WINAPI*)(LPCSTR);
using Direct3DCreate9Fn = void* (WINAPI*)(UINT);
using D3D9CreateDeviceFn = HRESULT (WINAPI*)(void*, UINT, UINT, HWND, DWORD, void*, void**);
using D3D9ResetFn = HRESULT (WINAPI*)(void*, void*);
using D3D9PresentFn = HRESULT (WINAPI*)(void*, const RECT*, const RECT*, HWND, const RGNDATA*);

struct PsyD3D9PresentParams {
    UINT BackBufferWidth;
    UINT BackBufferHeight;
    UINT BackBufferFormat;
    UINT BackBufferCount;
    UINT MultiSampleType;
    DWORD MultiSampleQuality;
    UINT SwapEffect;
    HWND hDeviceWindow;
    BOOL Windowed;
    BOOL EnableAutoDepthStencil;
    UINT AutoDepthStencilFormat;
    DWORD Flags;
    UINT FullScreen_RefreshRateInHz;
    UINT PresentationInterval;
};
static_assert(sizeof(PsyD3D9PresentParams) == 56, "D3DPRESENT_PARAMETERS x86 ABI size mismatch");

BinkOpenFn g_real_bink_open = nullptr;
GetFileAttributesAFn g_real_get_file_attributes_a = nullptr;
Direct3DCreate9Fn g_real_d3d9_create = nullptr;
D3D9CreateDeviceFn g_real_d3d9_create_device = nullptr;
D3D9ResetFn g_real_d3d9_reset = nullptr;
D3D9PresentFn g_real_d3d9_present = nullptr;
HWND g_d3d9_device_hwnd = nullptr;

std::atomic<bool> g_d3d9_iat_hooked{false};
std::atomic<bool> g_d3d9_present_hooked{false};
std::atomic<bool> g_d3d9_present_seen{false};
std::once_flag g_config_flags_once;

void tick_win32_game_frame();
void tick_win32_movie_frame();
void tick_win32_script_movie_frame();

bool patch_com_vtable_slot(void* com_obj, std::size_t slot_index, void* hook_fn, void** orig_out) {
    if (!com_obj || !hook_fn) return false;
    auto** vtable = *reinterpret_cast<void***>(com_obj);
    if (!vtable) return false;
    if (vtable[slot_index] == hook_fn) {
        return true;
    }
    DWORD old_prot = 0;
    if (!VirtualProtect(&vtable[slot_index], sizeof(void*), PAGE_READWRITE, &old_prot)) {
        return false;
    }
    if (orig_out && !*orig_out) {
        *orig_out = vtable[slot_index];
    }
    vtable[slot_index] = hook_fn;
    DWORD unused = 0;
    VirtualProtect(&vtable[slot_index], sizeof(void*), old_prot, &unused);
    return true;
}

HRESULT WINAPI hooked_d3d9_present(
    void* device,
    const RECT* src_rect,
    const RECT* dst_rect,
    HWND dst_window,
    const RGNDATA* dirty_region) {
    const DWORD main_tid = g_main_thread_id.load(std::memory_order_acquire);
    const DWORD cur_tid = GetCurrentThreadId();
    // Psychonauts spawns a background loading-screen render thread that calls
    // IDirect3DDevice9::Present() while the main thread runs LoadNewLevel / Lua 4.0.
    // Never touch Lua or netcode from any thread other than the main game thread!
    if (main_tid != 0 && cur_tid != main_tid) {
        return g_real_d3d9_present
            ? g_real_d3d9_present(device, src_rect, dst_rect, dst_window, dirty_region)
            : S_OK;
    }
    if (!g_d3d9_present_seen.exchange(true, std::memory_order_acq_rel)) {
        write_win_log("[multiplayer] IDirect3DDevice9::Present active on main thread tid=" +
                      std::to_string(cur_tid) + " (main-thread Lua ticking enabled)");
    }
    g_win_hud.count_frame();
    const HRESULT hr = g_real_d3d9_present
        ? g_real_d3d9_present(device, src_rect, dst_rect, dst_window, dirty_region)
        : S_OK;
    static thread_local bool in_present_tick = false;
    if (!on_this_threads_stack()) {
        tick_win32_script_movie_frame();
        return hr;
    }
    if (!in_present_tick && g_running.load(std::memory_order_relaxed)) {
        in_present_tick = true;
        tick_win32_game_frame();
        in_present_tick = false;
    } else if (in_present_tick) {
        tick_win32_movie_frame();
    }
    return hr;
}

void apply_borderless_window_style(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return;
    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoA(mon, &mi)) return;
    LONG_PTR style = GetWindowLongPtrA(hwnd, GWL_STYLE);
    style &= ~(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU | WS_BORDER);
    style |= WS_POPUP | WS_VISIBLE;
    SetWindowLongPtrA(hwnd, GWL_STYLE, style);
    LONG_PTR exstyle = GetWindowLongPtrA(hwnd, GWL_EXSTYLE);
    exstyle &= ~(WS_EX_DLGMODALFRAME | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE | WS_EX_WINDOWEDGE);
    SetWindowLongPtrA(hwnd, GWL_EXSTYLE, exstyle);
    const int mw = mi.rcMonitor.right - mi.rcMonitor.left;
    const int mh = mi.rcMonitor.bottom - mi.rcMonitor.top;
    SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mw, mh,
                 SWP_FRAMECHANGED | SWP_SHOWWINDOW);
}

HRESULT WINAPI hooked_d3d9_reset(void* device, void* presentation_params) {
    if (!g_real_d3d9_reset) return E_FAIL;
    auto* pp = reinterpret_cast<PsyD3D9PresentParams*>(presentation_params);
    if (pp && !pp->Windowed) {
        HWND target_hwnd = pp->hDeviceWindow ? pp->hDeviceWindow : g_d3d9_device_hwnd;
        PsyD3D9PresentParams borderless = *pp;
        borderless.Windowed = TRUE;
        borderless.FullScreen_RefreshRateInHz = 0;
        borderless.BackBufferFormat = 0; // D3DFMT_UNKNOWN
        apply_borderless_window_style(target_hwnd);
        const HRESULT hr = g_real_d3d9_reset(device, &borderless);
        if (SUCCEEDED(hr)) {
            if (target_hwnd) g_win_hud.set_game_hwnd(target_hwnd);
            return hr;
        }
    }
    return g_real_d3d9_reset(device, presentation_params);
}

HRESULT WINAPI hooked_d3d9_create_device(
    void* d3d9,
    UINT adapter,
    UINT device_type,
    HWND focus_window,
    DWORD behavior_flags,
    void* presentation_params,
    void** returned_device) {
    auto* pp = reinterpret_cast<PsyD3D9PresentParams*>(presentation_params);
    HWND target_hwnd = (pp && pp->hDeviceWindow) ? pp->hDeviceWindow : focus_window;
    if (target_hwnd) {
        g_d3d9_device_hwnd = target_hwnd;
        g_win_hud.set_game_hwnd(target_hwnd);
    }

    HRESULT hr = E_FAIL;
    if (g_real_d3d9_create_device) {
        bool used_borderless = false;
        if (pp && !pp->Windowed) {
            PsyD3D9PresentParams borderless = *pp;
            borderless.Windowed = TRUE;
            borderless.FullScreen_RefreshRateInHz = 0;
            borderless.BackBufferFormat = 0; // D3DFMT_UNKNOWN
            LONG_PTR prev_style = target_hwnd ? GetWindowLongPtrA(target_hwnd, GWL_STYLE) : 0;
            LONG_PTR prev_exstyle = target_hwnd ? GetWindowLongPtrA(target_hwnd, GWL_EXSTYLE) : 0;
            apply_borderless_window_style(target_hwnd);
            hr = g_real_d3d9_create_device(d3d9, adapter, device_type, focus_window,
                                           behavior_flags, &borderless, returned_device);
            if (SUCCEEDED(hr)) {
                used_borderless = true;
                write_win_log("[multiplayer] Converted exclusive fullscreen D3D9 device to borderless fullscreen for reliable HUD overlay");
            } else if (target_hwnd && IsWindow(target_hwnd)) {
                SetWindowLongPtrA(target_hwnd, GWL_STYLE, prev_style);
                SetWindowLongPtrA(target_hwnd, GWL_EXSTYLE, prev_exstyle);
            }
        }
        if (!used_borderless) {
            hr = g_real_d3d9_create_device(d3d9, adapter, device_type, focus_window,
                                           behavior_flags, presentation_params, returned_device);
        }
    }
    if (SUCCEEDED(hr) && returned_device && *returned_device) {
        // IDirect3DDevice9::Reset is vtable slot 16 (Microsoft D3D9 COM ABI)
        patch_com_vtable_slot(*returned_device, 16,
                              reinterpret_cast<void*>(&hooked_d3d9_reset),
                              reinterpret_cast<void**>(&g_real_d3d9_reset));
        // IDirect3DDevice9::Present is vtable slot 17 (Microsoft D3D9 COM ABI)
        // Store original function pointer BEFORE overwriting the vtable slot!
        if (patch_com_vtable_slot(*returned_device, 17,
                                  reinterpret_cast<void*>(&hooked_d3d9_present),
                                  reinterpret_cast<void**>(&g_real_d3d9_present))) {
            g_d3d9_present_hooked.store(true, std::memory_order_release);
        }
    }
    return hr;
}

void ensure_win_video_skip_hooks();
void ensure_worker_started();

void* WINAPI hooked_direct3d_create9(UINT sdk_version) {
    DWORD expected = 0;
    g_main_thread_id.compare_exchange_strong(expected, GetCurrentThreadId(), std::memory_order_acq_rel);
    ensure_win_video_skip_hooks();
    ensure_worker_started();
    void* d3d9 = g_real_d3d9_create ? g_real_d3d9_create(sdk_version) : nullptr;
    if (d3d9) {
        // IDirect3D9::CreateDevice is vtable slot 16 (Microsoft D3D9 COM ABI)
        patch_com_vtable_slot(d3d9, 16,
                              reinterpret_cast<void*>(&hooked_d3d9_create_device),
                              reinterpret_cast<void**>(&g_real_d3d9_create_device));
    }
    return d3d9;
}

void* WINAPI hooked_bink_open(const char* name, std::uint32_t flags) {
    constexpr std::uint32_t kBinkFromMemory = 0x00800000u;
    if ((flags & kBinkFromMemory) == 0 &&
        should_skip_bink_video(name,
                               g_mp_active.load(std::memory_order_relaxed),
                               g_skip_intro.load(std::memory_order_relaxed),
                               g_keep_cutscenes.load(std::memory_order_relaxed),
                               g_show_story_intro.load(std::memory_order_relaxed))) {
        return nullptr;
    }
    return g_real_bink_open ? g_real_bink_open(name, flags) : nullptr;
}

DWORD WINAPI hooked_get_file_attributes_a(LPCSTR lpFileName) {
    if (should_skip_bink_video(lpFileName,
                               g_mp_active.load(std::memory_order_relaxed),
                               g_skip_intro.load(std::memory_order_relaxed),
                               g_keep_cutscenes.load(std::memory_order_relaxed),
                               g_show_story_intro.load(std::memory_order_relaxed))) {
        SetLastError(ERROR_FILE_NOT_FOUND);
        return INVALID_FILE_ATTRIBUTES;
    }
    return g_real_get_file_attributes_a ? g_real_get_file_attributes_a(lpFileName) : INVALID_FILE_ATTRIBUTES;
}

// Finds the import by name, or by number when `ordinal` isn't 0.
bool patch_main_exe_iat(const char* target_dll, const char* target_func_substr, void* hook_fn, void** orig_out,
                        WORD ordinal = 0) {
    HMODULE exe = GetModuleHandleA(nullptr);
    if (!exe) return false;
    auto* base = reinterpret_cast<std::uint8_t*>(exe);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (dir.VirtualAddress == 0 || dir.Size == 0) return false;

    for (auto* desc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress);
         desc->Name != 0; ++desc) {
        const char* dll_name = reinterpret_cast<const char*>(base + desc->Name);
        if (_stricmp(dll_name, target_dll) != 0) continue;

        auto* orig_thunk = reinterpret_cast<IMAGE_THUNK_DATA*>(
            base + (desc->OriginalFirstThunk ? desc->OriginalFirstThunk : desc->FirstThunk));
        auto* iat_thunk = reinterpret_cast<IMAGE_THUNK_DATA*>(base + desc->FirstThunk);
        for (; orig_thunk->u1.AddressOfData != 0; ++orig_thunk, ++iat_thunk) {
            if (IMAGE_SNAP_BY_ORDINAL(orig_thunk->u1.Ordinal)) {
                if (ordinal == 0 || IMAGE_ORDINAL(orig_thunk->u1.Ordinal) != ordinal) continue;
            } else {
                const auto* imp = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + orig_thunk->u1.AddressOfData);
                const char* imp_name = reinterpret_cast<const char*>(imp->Name);
                const bool exact_match = (_stricmp(imp_name, target_func_substr) == 0);
                const bool bink_match = (_stricmp(target_func_substr, "BinkOpen") == 0 &&
                                         (_stricmp(imp_name, "_BinkOpen@8") == 0 || _stricmp(imp_name, "BinkOpen") == 0));
                if (!exact_match && !bink_match) continue;
            }

            DWORD old_prot = 0;
            if (VirtualProtect(&iat_thunk->u1.Function, sizeof(ULONG_PTR), PAGE_READWRITE, &old_prot)) {
                if (orig_out && !*orig_out) {
                    *orig_out = reinterpret_cast<void*>(iat_thunk->u1.Function);
                }
                iat_thunk->u1.Function = reinterpret_cast<ULONG_PTR>(hook_fn);
                DWORD unused = 0;
                VirtualProtect(&iat_thunk->u1.Function, sizeof(ULONG_PTR), old_prot, &unused);
                return true;
            }
        }
    }
    return false;
}

bool keep_autosave(const char* path) {
    return g_autosave_guard.kept() && is_autosave_path(path);
}

} // namespace

} // namespace psycoop

#define PSYSAVES_IS_SAVE(path) psycoop::keep_autosave(path)
#include "../../brain-tumbler/native/windows/psysaves_win.h"

namespace psycoop {

namespace {

std::atomic<bool> g_autosave_kept{false};

// Safe inside DllMain (no DLL loading, no CRT I/O, no locks): patches the main
// executable's PE Import Address Table before WinMain -> InitRender() runs.
void install_main_exe_iat_hooks() {
    static std::atomic<bool> iat_done{false};
    if (iat_done.exchange(true, std::memory_order_acq_rel)) return;
    patch_main_exe_iat("KERNEL32.dll", "GetFileAttributesA",
                       reinterpret_cast<void*>(&hooked_get_file_attributes_a),
                       reinterpret_cast<void**>(&g_real_get_file_attributes_a));
    patch_main_exe_iat("binkw32.dll", "BinkOpen",
                       reinterpret_cast<void*>(&hooked_bink_open),
                       reinterpret_cast<void**>(&g_real_bink_open));
    patch_main_exe_iat("XINPUT1_3.dll", "XInputGetState",
                       reinterpret_cast<void*>(&win32_input::hooked_xinput_get_state),
                       &win32_input::real_xinput_get_state, win32_input::kXInputGetStateOrdinal);
    if (patch_main_exe_iat("d3d9.dll", "Direct3DCreate9",
                           reinterpret_cast<void*>(&hooked_direct3d_create9),
                           reinterpret_cast<void**>(&g_real_d3d9_create))) {
        g_d3d9_iat_hooked.store(true, std::memory_order_release);
    }
    g_autosave_kept.store(psysaves_block(GetModuleHandleA(nullptr)), std::memory_order_release);
}

void set_win_movie_rules(const CoopConfig& cfg) {
    g_skip_intro.store(cfg.skip_intro, std::memory_order_relaxed);
    g_keep_cutscenes.store(cfg.keep_cutscenes, std::memory_order_relaxed);
    g_show_story_intro.store(cfg.show_story_intro && (cfg.gamemode.empty() || cfg.gamemode == "coop"),
                             std::memory_order_relaxed);
}

void ensure_win_video_skip_hooks() {
    install_main_exe_iat_hooks();
    std::call_once(g_config_flags_once, []() {
        const CoopConfig cfg = load_game_config(resolve_win_path("brain-tumbler.ini"));
        g_mp_active.store(!starts_asleep() && (is_session_mode(cfg) || is_menu_mode(cfg)), std::memory_order_relaxed);
        set_win_movie_rules(cfg);
    });
}

// Phase 1 Windows x86 EngineAdapter (targets Windows Steam/GOG Psychonauts.exe
// natively on Windows and under CrossOver/Whisky/Wine on macOS & Proton on Linux).
class Win32Adapter final : public EngineAdapter {
public:
    bool initialize() override {
        offsets_ = load_win32_offsets(resolve_win_path("brain-tumbler.ini"));
        std::uint32_t pe_timestamp = 0;
        std::size_t pe_image_size = 0;
        std::uintptr_t pe_base = 0;
        if (HMODULE exe = GetModuleHandleA(nullptr)) {
            const auto* base = reinterpret_cast<const std::uint8_t*>(exe);
            pe_base = reinterpret_cast<std::uintptr_t>(exe);
            const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
            if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
                const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
                if (nt->Signature == IMAGE_NT_SIGNATURE) {
                    pe_timestamp = static_cast<std::uint32_t>(nt->FileHeader.TimeDateStamp);
                    pe_image_size = static_cast<std::size_t>(nt->OptionalHeader.SizeOfImage);
                    if (!offsets_.is_complete()) {
                        offsets_ = detect_win32_offsets_in_image(base, pe_base, pe_image_size);
                    }
                }
            }
        }
        std::ostringstream log;
        log << std::hex;
        if (offsets_.is_complete()) {
            log << "[multiplayer] Win32Adapter initialized (build="
                << (offsets_.detected_build.empty() ? "unknown" : offsets_.detected_build)
                << ", base=0x" << pe_base
                << ", size=0x" << pe_image_size
                << ", ts=0x" << pe_timestamp
                << ", g_game=0x" << offsets_.script_vm_singleton
                << ", m_L=0x" << offsets_.lua_state_member_offset
                << ", preload=0x" << offsets_.game_app_preload_flag_offset
                << ", lua_dostring=0x" << offsets_.lua_dostring << ")";
        } else {
            log << "[multiplayer] Win32Adapter initialized (UDP netcode + 2D HUD active; unrecognized PE base=0x"
                << pe_base << ", size=0x" << pe_image_size << ", ts=0x" << pe_timestamp
                << " - configure [win32_offsets] in brain-tumbler.ini)";
        }
        write_win_log("[multiplayer] Brain Tumbler v" BRAIN_TUMBLER_VERSION ", multiplayer v" MULTIPLAYER_VERSION);
        write_win_log(log.str());
        return true;
    }

    void shutdown() override {
        write_win_log("[multiplayer] Win32Adapter shutting down");
    }

    bool is_lua_ready() const override {
        const bool ready = active_lua_state() != nullptr;
        static bool logged_ready = false;
        if (ready && !logged_ready) {
            logged_ready = true;
            write_win_log("[multiplayer] Lua VM is ready!");
        }
        return ready;
    }

    void begin_frame() { polled_this_frame_ = false; }

    std::string get_current_level_code() const override {
        if (polled_this_frame_) return cached_level_;
        lua_State* L = active_lua_state();
        if (!L) return {};
        ensure_helpers(L);
        do_string(L, "__psycoop_poll_local()");
        cached_level_ = read_global_string(L, "__psycoop_level");
        polled_this_frame_ = true;
        static std::string last_logged_lvl;
        if (cached_level_ != last_logged_lvl) {
            last_logged_lvl = cached_level_;
            write_win_log("[multiplayer] Observed level='" + cached_level_ + "'");
            g_crash_note.set_level(cached_level_.c_str());
        }
        return cached_level_;
    }

    std::string get_next_level_code() const override {
        lua_State* L = active_lua_state();
        return L ? read_global_string(L, "__psycoop_next_level") : std::string{};
    }

    PlayerState read_local_player_state() const override {
        PlayerState state{};
        lua_State* L = active_lua_state();
        if (!L) return state;

        ensure_helpers(L);

        state.position.x = read_global_float(L, "__psycoop_px");
        state.position.y = read_global_float(L, "__psycoop_py");
        state.position.z = read_global_float(L, "__psycoop_pz");
        state.rotation_deg.x = read_global_float(L, "__psycoop_rx");
        state.rotation_deg.y = read_global_float(L, "__psycoop_ry");
        state.rotation_deg.z = read_global_float(L, "__psycoop_rz");
        state.radar_camera_forward.x = read_global_float(L, "__psycoop_radar_fx");
        state.radar_camera_forward.z = read_global_float(L, "__psycoop_radar_fz");
        state.radar_camera_right.x = read_global_float(L, "__psycoop_radar_rx");
        state.radar_camera_right.z = read_global_float(L, "__psycoop_radar_rz");
        state.anim_name = read_global_string(L, "__psycoop_anim");
        const float fx_bits = read_global_float(L, "__psycoop_fx_flags");
        state.active_psi_power = static_cast<std::uint32_t>(std::max(0.0f, fx_bits));
        const float hp = read_global_float(L, "__psycoop_hp");
        state.health = static_cast<std::uint16_t>(std::clamp(hp, 0.0f, 65535.0f));
        state.in_cutscene = read_global_float(L, "__psycoop_in_cutscene") == 1.0f;
        return state;
    }

    bool ensure_remote_puppet(std::uint8_t global_index, CharacterId character) override {
        lua_State* L = active_lua_state();
        if (!L) return false;
        ensure_helpers(L);
        const auto& def = CharacterRegistry::find_by_id(character);
        do_string(L, format_ensure_puppet_lua(global_index, def).c_str());
        return read_global_float(L, "__psycoop_puppet_ready") == 1.0f;
    }

    void set_remote_puppet_name(std::uint8_t global_index, const std::string& display_name) override {
        if (global_index < kMaxPlayers) {
            cached_names_[global_index] = display_name;
        }
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        const std::string cmd = "__psycoop_set_puppet_name(" + std::to_string(global_index) + ", '" + escape_lua_single_quoted_str(display_name) + "')";
        do_string(L, cmd.c_str());
    }

    void update_remote_puppet(std::uint8_t global_index, const PlayerState& state) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        const std::string anim = normalize_raz_anim_path(state.anim_name);
        char prefix[256];
        std::snprintf(prefix, sizeof(prefix),
                      "__psycoop_update_puppet(%u, %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, '",
                      static_cast<unsigned>(global_index),
                      sanitize_net_float(state.position.x),
                      sanitize_net_float(state.position.y),
                      sanitize_net_float(state.position.z),
                      sanitize_net_float(state.rotation_deg.x),
                      sanitize_net_float(state.rotation_deg.y),
                      sanitize_net_float(state.rotation_deg.z));
        const std::string cmd = std::string(prefix) + anim + "', " +
                                std::to_string(static_cast<unsigned>(state.active_psi_power)) + ")";
        do_string(L, cmd.c_str());
        if (read_global_float(L, "__psycoop_puppet_missing") == 1.0f) {
            if (ensure_remote_puppet(global_index, state.character)) {
                if (global_index < kMaxPlayers && !cached_names_[global_index].empty()) {
                    set_remote_puppet_name(global_index, cached_names_[global_index]);
                }
                do_string(L, cmd.c_str());
            }
        }
    }

    void despawn_remote_puppet(std::uint8_t global_index) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        char cmd[96];
        std::snprintf(cmd, sizeof(cmd), "__psycoop_despawn_puppet(%u)", static_cast<unsigned>(global_index));
        do_string(L, cmd);
    }

    SavedProgression read_local_saved_progression() const override {
        SavedProgression prog{};
        lua_State* L = active_lua_state();
        if (!L) return prog;
        ensure_helpers(L);
        prog.psi_rank = static_cast<std::uint16_t>(read_global_float(L, "__psycoop_rank"));
        prog.unlocked_powers = static_cast<std::uint32_t>(read_global_float(L, "__psycoop_powers"));
        return prog;
    }

    Purse read_purse() const override {
        Purse purse{};
        lua_State* L = active_lua_state();
        if (!L) return purse;
        ensure_helpers(L);
        for (std::size_t i = 0; i < purse.count.size(); ++i) {
            purse.count[i] = purse_count(read_global_float(L, kPurseGlobals[i]));
        }
        purse.placed = read_global_float(L, "__psycoop_purse_placed") == 1.0f;
        return purse;
    }

    void apply_saved_progression(const SavedProgression& progression) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        std::ostringstream oss;
        oss << "if Global and Global.player and Global.player.stats then "
            << "local st = Global.player.stats "
            << "if st.rank and st.rank < " << progression.psi_rank << " then st.rank = " << progression.psi_rank << " end "
            << "end ";
        if (progression.unlocked_powers != kPsiNone) {
            oss << "if __psycoop_begin_silent_tutorial_window then __psycoop_begin_silent_tutorial_window(90) end ";
            for (int bit = 0; bit < 8; ++bit) {
                if (progression.unlocked_powers & (1u << bit)) {
                    oss << "if EnablePower then EnablePower(" << bit << ", 0) end ";
                }
            }
            if ((progression.unlocked_powers & kPsiAll) == kPsiAll) {
                oss << "if Global and Global.player and Global.player.stats then "
                    << "local st = Global.player.stats "
                    << "if st.psiBlastAmmo and st.psiBlastAmmo < 30 then st.psiBlastAmmo = 30 end "
                    << "if st.confusionAmmo and st.confusionAmmo < 10 then st.confusionAmmo = 10 end "
                    << "end ";
            }
        }
        do_string(L, oss.str().c_str());
    }

    void warp_to_level(const std::string& level_code) override {
        lua_State* L = active_lua_state();
        if (!L || !is_valid_level_code(level_code)) return;
        ensure_helpers(L);
        write_win_log("[multiplayer] Warping to level " + level_code);
        const std::string cmd = "__psycoop_warp_to_level('" + escape_lua_single_quoted_str(level_code, 16) + "')";
        do_string(L, cmd.c_str());
    }

    void teleport_local_player(const Vec3& pos) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        char cmd[128];
        std::snprintf(cmd, sizeof(cmd), "__psycoop_teleport_local(%.3f, %.3f, %.3f)",
                      sanitize_net_float(pos.x), sanitize_net_float(pos.y), sanitize_net_float(pos.z));
        do_string(L, cmd);
    }

    bool set_local_character(CharacterId character) override {
        lua_State* L = active_lua_state();
        if (!L) return false;
        dressed_up_ = character != CharacterId::Raz;
        ensure_helpers(L);
        const auto& def = CharacterRegistry::find_by_id(character);
        do_string(L, format_set_local_char_lua(def).c_str());
        return read_global_float(L, "__psycoop_local_char_applied") == 1.0f;
    }

    void write_hud_log(const std::string& message) override { write_win_log(message); }

    void show_hud_message(const std::string& message) override {
        write_win_log(message);
        g_win_hud.push_message(without_log_tag(message));
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        const std::string cmd = "__psycoop_hud_msg('" + escape_lua_single_quoted_str(without_log_tag(message)) + "')";
        do_string(L, cmd.c_str());
    }

    void allow_story_movie() override { g_show_story_intro.store(true, std::memory_order_relaxed); }

    void set_cutscenes_enabled(bool enabled) override {
        keep_cutscenes_ = enabled;
        g_keep_cutscenes.store(enabled, std::memory_order_relaxed);
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        do_string(L, enabled ? "__psycoop_keep_cutscenes = 1" : "__psycoop_keep_cutscenes = 0");
    }

    std::vector<std::string> drain_local_collected_entities() override {
        lua_State* L = active_lua_state();
        if (!L) return {};
        ensure_helpers(L);
        const std::string csv = read_global_string(L, "__psycoop_collected_csv");
        if (csv.empty()) return {};
        do_string(L, "__psycoop_collected_csv = ''");
        return split_pipe_delimited(csv);
    }

    void mark_remote_entity_collected(const std::string& entity_name) override {
        lua_State* L = active_lua_state();
        if (!L || entity_name.empty()) return;
        ensure_helpers(L);
        const std::string cmd = "__psycoop_mark_collected('" + escape_lua_single_quoted_str(entity_name) + "')";
        do_string(L, cmd.c_str());
    }

    std::vector<WorldEvent> drain_local_world_events() override {
        lua_State* L = active_lua_state();
        if (!L) return {};
        ensure_helpers(L);
        const std::string wire = read_global_string(L, "__psycoop_world_events_csv");
        if (wire.empty()) return {};
        do_string(L, "__psycoop_world_events_csv = ''");
        return parse_world_events_wire(wire);
    }

    void apply_remote_world_event(const WorldEvent& ev) override {
        lua_State* L = active_lua_state();
        if (!L || ev.key.empty()) return;
        ensure_helpers(L);
        const std::string cmd = format_apply_world_event_lua(ev);
        do_string(L, cmd.c_str());
    }

    void stage_story(const std::vector<WorldEvent>& story) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        do_string(L, "__psycoop_staged_story = {} __psycoop_staged_count = 0");
        for (const auto& ev : story) do_string(L, format_stage_story_lua(ev).c_str());
    }

    std::vector<NpcSyncEntry> read_local_npc_states() override {
        lua_State* L = active_lua_state();
        if (!L) return {};
        ensure_helpers(L);
        do_string(L, "__psycoop_poll_npcs()");
        const std::string wire = read_global_string(L, "__psycoop_npc_states_csv");
        if (wire.empty()) return {};
        do_string(L, "__psycoop_npc_states_csv = ''");
        return parse_npc_states_wire(wire);
    }

    void apply_remote_npc_states(const std::vector<NpcSyncEntry>& npcs) override {
        lua_State* L = active_lua_state();
        if (!L || npcs.empty()) return;
        ensure_helpers(L);
        for (const auto& e : npcs) {
            const std::string cmd = format_apply_npc_state_lua(e);
            do_string(L, cmd.c_str());
        }
    }

    void set_local_controls_paused(bool paused) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        do_string(L, paused ? "__psycoop_set_controls_paused(1)" : "__psycoop_set_controls_paused(0)");
    }

    bool is_in_hub_portal() const override {
        lua_State* L = active_lua_state();
        if (!L) return false;
        return read_global_float(L, "__psycoop_in_hub_portal") == 1.0f;
    }

    int read_script_number(const char* name) const override {
        lua_State* L = active_lua_state();
        if (!L || read_global_float(L, "__psycoop_helpers_loaded") != 1.0f) return 0;
        return static_cast<int>(read_global_float(L, name));
    }

    int nearby_world_portal_slot() const override {
        lua_State* L = active_lua_state();
        if (!L || read_global_float(L, "__psycoop_helpers_loaded") != 1.0f) return -1;
        return static_cast<int>(read_global_float(L, "__psycoop_near_portal_slot"));
    }

    std::string read_last_hit_by() const override {
        lua_State* L = active_lua_state();
        if (!L) return {};
        return read_global_string(L, "__psycoop_hit_by");
    }

    std::string read_active_boss_status() const override {
        lua_State* L = active_lua_state();
        if (!L) return {};
        return read_global_string(L, "__psycoop_boss_hud_info");
    }

    std::string read_highest_collectible() const override {
        lua_State* L = active_lua_state();
        if (!L) return {};
        ensure_helpers(L);
        do_string(L, "if __psycoop_scan_heights then __psycoop_scan_heights() end");
        return read_global_string(L, "__psycoop_highest_item");
    }

    std::string read_koth_map_spots() const override {
        lua_State* L = active_lua_state();
        if (!L) return {};
        ensure_helpers(L);
        std::string csv = read_global_string(L, "__psycoop_koth_spots_csv");
        if (csv.empty()) {
            do_string(L, "if __psycoop_scan_koth_spots then __psycoop_scan_koth_spots(1) end");
            csv = read_global_string(L, "__psycoop_koth_spots_csv");
        }
        return csv;
    }

    bool is_in_cutscene() const override {
        lua_State* L = active_lua_state();
        if (!L) return false;
        return read_global_float(L, "__psycoop_in_cutscene") == 1.0f;
    }

    void set_remote_puppet_seeker(std::uint8_t global_index, bool is_seeker) override {
        set_remote_puppet_role(global_index, is_seeker ? RemotePuppetRole::Seeker : RemotePuppetRole::None);
    }

    void set_remote_puppet_role(std::uint8_t global_index, RemotePuppetRole role) override {
        lua_State* L = active_lua_state();
        if (!L) return;
        ensure_helpers(L);
        char cmd[96];
        std::snprintf(cmd, sizeof(cmd), "__psycoop_set_puppet_seeker(%u, %d)",
                      static_cast<unsigned>(global_index), static_cast<int>(role));
        do_string(L, cmd);
    }

    std::string ask_game(const char* script, const char* global) override {
        lua_State* L = active_lua_state();
        if (!L) return {};
        do_string(L, script);
        return read_global_string(L, global);
    }

    void allow_loose_files() override {
        loose_files_ = true;
        clear_preload_flag();
    }

    void restore_game_settings() override {
        dressed_up_ = false;
        loose_files_ = false;
        if (preload_only_ == 0) return;
        if (auto* game_app = *reinterpret_cast<std::uint8_t**>(offsets_.script_vm_singleton)) {
            game_app[offsets_.game_app_preload_flag_offset] = preload_only_;
        }
        preload_only_ = 0;
    }

    bool execute_game_lua(const std::string& lua_chunk) override {
        lua_State* L = active_lua_state();
        if (!L) return false;
        ensure_helpers(L);
        return do_string(L, lua_chunk.c_str()) == 0;
    }

private:
    lua_State* active_lua_state() const {
        if (!offsets_.is_complete()) return nullptr;
        auto** slot = reinterpret_cast<EScriptVM**>(offsets_.script_vm_singleton);
        if (!slot || !*slot) return nullptr;
        auto* state_ptr = reinterpret_cast<lua_State**>(
            reinterpret_cast<std::uintptr_t>(*slot) + offsets_.lua_state_member_offset);
        return state_ptr ? *state_ptr : nullptr;
    }

    int do_string(lua_State* L, const char* code) const {
        auto get_top = reinterpret_cast<LuaGetTopFn>(offsets_.lua_gettop);
        auto set_top = reinterpret_cast<LuaSetTopFn>(offsets_.lua_settop);
        auto fn = reinterpret_cast<LuaDoStringFn>(offsets_.lua_dostring);
        const int top = get_top(L);
        g_crash_note.begin(code);
        const int rc = fn(L, code);
        g_crash_note.end();
        set_top(L, top);
        return rc;
    }

    void clear_preload_flag() const {
        if (offsets_.script_vm_singleton != 0 &&
            offsets_.game_app_preload_flag_offset != 0) {
            auto* game_app = *reinterpret_cast<std::uint8_t**>(offsets_.script_vm_singleton);
            if (game_app) {
                std::uint8_t* flag = game_app + offsets_.game_app_preload_flag_offset;
                if (*flag != 0) {
                    preload_only_ = *flag;
                    *flag = 0; // Allow loading cached cross-level character .plb/.jan from WorkResource/
                }
            }
        }
    }

    void ensure_helpers(lua_State* L) const {
        if (g_mp_active.load(std::memory_order_relaxed) || dressed_up_ || loose_files_) clear_preload_flag();
        const float loaded = read_global_float(L, "__psycoop_helpers_loaded");
        if (loaded != 1.0f) {
            std::size_t idx = 0;
            for (const char* chunk : kSharedLuaHelperChunks) {
                const int rc = do_string(L, chunk);
                if (rc != 0) {
                    write_win_log("[multiplayer] Lua helper chunk " + std::to_string(idx) + " failed (rc=" + std::to_string(rc) + ")");
                }
                ++idx;
            }
            do_string(L, keep_cutscenes_ ? "__psycoop_keep_cutscenes = 1" : "__psycoop_keep_cutscenes = 0");
        }
    }

    float read_global_float(lua_State* L, const char* name) const {
        auto get_top = reinterpret_cast<LuaGetTopFn>(offsets_.lua_gettop);
        auto set_top = reinterpret_cast<LuaSetTopFn>(offsets_.lua_settop);
        auto get_global = reinterpret_cast<LuaGetGlobalFn>(offsets_.lua_getglobal);
        auto lua_type = reinterpret_cast<LuaTypeFn>(offsets_.lua_type);
        auto to_number = reinterpret_cast<LuaToNumberFn>(offsets_.lua_tonumber);

        const int top = get_top(L);
        get_global(L, name);
        float result = 0.0f;
        if (lua_type(L, -1) == kLuaTNumber) {
            result = to_number(L, -1);
        }
        set_top(L, top);
        return result;
    }

    std::string read_global_string(lua_State* L, const char* name) const {
        auto get_top = reinterpret_cast<LuaGetTopFn>(offsets_.lua_gettop);
        auto set_top = reinterpret_cast<LuaSetTopFn>(offsets_.lua_settop);
        auto get_global = reinterpret_cast<LuaGetGlobalFn>(offsets_.lua_getglobal);
        auto lua_type = reinterpret_cast<LuaTypeFn>(offsets_.lua_type);
        auto to_string = reinterpret_cast<LuaToStringFn>(offsets_.lua_tostring);

        const int top = get_top(L);
        get_global(L, name);
        std::string result;
        if (lua_type(L, -1) == kLuaTString) {
            const char* s = to_string(L, -1);
            if (s) result = s;
        }
        set_top(L, top);
        return result;
    }

    Win32LuaOffsets offsets_{};
    mutable std::uint8_t preload_only_ = 0; // what the game had, while it's changed
    bool loose_files_ = false; // our own files are wanted on the shared brain
    bool dressed_up_ = false; // the shared brain shows another character, whose files are cached ones
    bool keep_cutscenes_ = true;
    mutable bool polled_this_frame_ = false;
    mutable std::string cached_level_;
    std::array<std::string, kMaxPlayers> cached_names_{};
};

struct WinRuntimeState {
    Win32Adapter adapter;
    CoopNetworkManager net;
    GameModeManager gamemode;
    ServerConsole console;
    DiscordPresence discord;
    CoopHotkeyState hotkeys;
    InGameOverlayController overlay;
    BrainMenu brain_menu;
    LuaModHost mods;
    MultiplayerSwitch power;
    bool profile_loaded = false;
    bool gameplay_profile_reapplied = false;
    LoadedProfileSettings profile_settings{};
    std::filesystem::path game_dir;
    GameModeFxState gamemode_fx;
    int menu_sound_resume_ticks = 0;
    bool prev_esc_or_j = false;
    std::chrono::steady_clock::time_point last_frame{};
    std::chrono::steady_clock::time_point last_net_tick{}; // later than last_frame when the worker filled in
    std::mutex tick_mutex;
};

WinRuntimeState& win_rt() {
    static auto* instance = new WinRuntimeState();
    return *instance;
}

std::once_flag g_win_runtime_init_once;
std::atomic<bool> g_win_runtime_ready{false};
std::atomic<bool> g_win_started{false}; // multiplayer was on at least once, so the overlay has its window

void set_win_mp_no_pause_menu(bool enable);
void set_win_mp_no_save(bool enable);
void set_win_mp_no_away_box(bool enable);

void prepare_win_characters() {
    const auto base_dir = std::filesystem::path(resolve_win_path("WorkResource")).parent_path();
    const auto wr = find_work_resource_dir(base_dir);
    const auto cstats = ensure_character_assets_cached(wr);
    if (cstats.meshes_written > 0 || cstats.textures_written > 0 || cstats.anims_written > 0) {
        write_win_log("[multiplayer] Cached cross-level characters from local packfiles: " +
                      std::to_string(cstats.meshes_written) + " meshes, " +
                      std::to_string(cstats.textures_written) + " textures, " +
                      std::to_string(cstats.anims_written) + " anims");
    }
}

// On the first frame, and again each time the player goes back to multiplayer
void start_win_multiplayer(WinRuntimeState& s, const CoopConfig& cfg) {
    g_mp_active.store(is_session_mode(cfg) || is_menu_mode(cfg), std::memory_order_relaxed);
    set_win_movie_rules(cfg);
    if (!g_win_started.load(std::memory_order_acquire)) {
        watch_for_crashes();
        prepare_win_characters();
    }
    std::filesystem::path mods_dir;
    char env_buf[1024] = {};
    const DWORD env_n = GetEnvironmentVariableA("BRAIN_TUMBLER_MODS_DIR", env_buf, sizeof(env_buf));
    if (env_n > 0 && env_n < sizeof(env_buf)) {
        mods_dir = env_buf;
    } else if (!s.game_dir.empty()) {
        mods_dir = s.game_dir / "brain_tumbler_mods";
    }
    start_multiplayer(s, cfg, mods_dir, write_win_log,
                      [](const std::string& line) {
                          write_win_log(line);
                          g_win_hud.push_message(line);
                      },
                      set_win_movie_rules);
    g_win_started.store(true, std::memory_order_release);
}

void stop_win_multiplayer(WinRuntimeState& s) {
    stop_multiplayer(s, g_win_hud);
    set_win_mp_no_pause_menu(false);
    set_win_mp_no_away_box(false);
    g_mp_active.store(false, std::memory_order_relaxed);
    s.menu_sound_resume_ticks = 0;
    s.prev_esc_or_j = false;
}

void ensure_win_runtime_initialized() {
    std::call_once(g_win_runtime_init_once, []() {
        const CoopConfig cfg = load_game_config(resolve_win_path("brain-tumbler.ini"));
        const bool asleep = starts_asleep();
        ensure_win_video_skip_hooks();
        init_win_log_files(asleep ? std::string() : cfg.mode);
        write_win_log(std::string("[multiplayer] Win32 IAT hooks: d3d9=") +
                      (g_d3d9_iat_hooked.load() ? "1" : "0") +
                      ", bink=" + (g_real_bink_open ? "1" : "0") +
                      ", autosave_kept=" + (g_autosave_kept.load() ? "1" : "0") +
                      ", file_attr=" + (g_real_get_file_attributes_a ? "1" : "0"));

        auto& s = win_rt();
        {
            char mod_path[MAX_PATH] = {};
            if (GetModuleFileNameA(nullptr, mod_path, MAX_PATH) > 0) {
                s.game_dir = std::filesystem::path(mod_path).parent_path();
            }
        }
        s.adapter.initialize();
        s.last_frame = s.last_net_tick = std::chrono::steady_clock::now();
        s.power.begin(!asleep);
        s.power.set_default_character(cfg.character);
        if (asleep) {
            pad_input().set_listening(false);
            write_win_log("[multiplayer] Asleep until a script starts it");
            if (uses_shared_brain()) prepare_win_characters();
        } else {
            start_win_multiplayer(s, cfg);
        }
        g_win_runtime_ready.store(true, std::memory_order_release);
        std::atexit([]() {
            if (g_win_runtime_ready.load(std::memory_order_acquire)) {
                auto& s = win_rt();
                std::unique_lock<std::mutex> lock(s.tick_mutex, std::try_to_lock);
                if (lock.owns_lock()) {
                    s.net.stop();
                }
            }
        });
    });
}

// Whether the game's own pause menu or journal is open. False if this build's menu wasn't found.
bool is_win_game_menu_open() {
    static const std::optional<GameMenuLocation> at = [] {
        const auto* exe = reinterpret_cast<const std::uint8_t*>(GetModuleHandleA(nullptr));
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(exe + reinterpret_cast<const IMAGE_DOS_HEADER*>(exe)->e_lfanew);
        const auto found = find_win32_game_menu(exe, reinterpret_cast<std::uintptr_t>(exe), nt->OptionalHeader.SizeOfImage);
        write_win_log(found ? "[multiplayer] Found the game's pause menu state"
                            : "[multiplayer] WARN: the game's pause menu wasn't found; panels won't make way for it");
        return found;
    }();
    if (!at) return false;
    const auto* app = *reinterpret_cast<const std::uint8_t* const*>(at->game_app_slot);
    if (!app) return false;
    const auto* menu = *reinterpret_cast<const int* const*>(app + at->menu_offset);
    return menu && *menu == 1;
}

// The opening movie plays inside our tick and draws its own frames. This thread already holds the lock.
void tick_win32_movie_frame() {
    auto& s = win_rt();
    if (!s.net.playing_movie()) return;
    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float>(now - s.last_net_tick).count();
    if (dt < 0.004f) return;
    s.last_frame = s.last_net_tick = now;
    s.net.tick_without_game(dt);
}

// The game stops drawing when it's minimized or loads for long. This keeps the network going until it
// draws again. It never waits for the lock: the game can quit, or load a level, while a frame holds it.
void run_win32_net_without_frames() {
    if (!g_win_runtime_ready.load(std::memory_order_acquire)) return;
    auto& s = win_rt();
    std::unique_lock<std::mutex> lock(s.tick_mutex, std::try_to_lock);
    if (!lock.owns_lock()) return;
    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float>(now - s.last_net_tick).count();
    if (now - s.last_frame < std::chrono::seconds(2) || dt < 0.05f) return;
    s.last_net_tick = now;
    s.net.tick_without_game(dt);
}

// A movie that one of the game's scripts plays draws its frames from that script's own stack. It holds
// 24 KB, and a tick needs more: it wrote over other memory or crashed the game (#323). So multiplayer
// waits for the movie to end, like it does for the opening movie.
void tick_win32_script_movie_frame() {
    if (!g_win_runtime_ready.load(std::memory_order_acquire)) return;
    static std::chrono::steady_clock::time_point last_try;
    const auto now = std::chrono::steady_clock::now();
    if (now - last_try < std::chrono::duration<float>(kScriptMovieTickSec)) return;
    last_try = now;
    with_room_to_run([&] {
        auto& s = win_rt();
        const std::unique_lock<std::mutex> lock(s.tick_mutex, std::try_to_lock);
        if (!lock.owns_lock()) return;
        const float dt = std::chrono::duration<float>(now - s.last_net_tick).count();
        if (dt < kScriptMovieTickSec) return;
        s.last_frame = s.last_net_tick = now;
        s.net.tick_without_game(dt);
    });
}

void tick_win32_game_frame() {
    ensure_win_runtime_initialized();
    auto& s = win_rt();
    std::lock_guard<std::mutex> lock(s.tick_mutex);
    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float>(now - s.last_frame).count();
    if (dt < 0.004f) {
        frame_first_person(s.net, s.adapter, s.gamemode, s.overlay.locks_controls() || is_win_game_menu_open(), s.brain_menu.first_person());
        return;
    }
    // Shorter than dt if the worker filled in. A round's clock stands still while the host's game draws nothing.
    const float tick_dt = std::chrono::duration<float>(now - s.last_net_tick).count();
    s.last_frame = s.last_net_tick = now;

    s.adapter.begin_frame();
    s.power.tick(s.adapter, dt, is_win_game_menu_open, [&s] {
        write_win_log("[multiplayer] Started from single player");
        start_win_multiplayer(s, config_for_later_start(load_game_config(resolve_win_path("brain-tumbler.ini"))));
    }, [&s] {
        write_win_log("[multiplayer] Stopping, back to single player");
        stop_win_multiplayer(s);
    });
    if (!s.power.on()) {
        if (s.power.off()) g_autosave_guard.let_go();
        set_win_mp_no_save(g_autosave_guard.kept());
        return;
    }

    if (!s.profile_loaded) {
        const std::string lvl = s.adapter.get_current_level_code();
        if (!lvl.empty()) {
            s.profile_loaded = true;
            s.profile_settings = load_user_profile_settings(s.game_dir);
            if (s.profile_settings.should_apply()) {
                s.adapter.execute_game_lua(format_apply_profile_settings_lua(s.profile_settings));
                write_win_log("[multiplayer] Applied user Psychonauts profile & launcher camera settings (invert_h=" +
                              std::string(s.profile_settings.invert_cam_horiz ? "1" : "0") +
                              ", invert_v=" + (s.profile_settings.invert_cam_vert ? "1" : "0") + ")");
            }
        }
    } else if (!s.gameplay_profile_reapplied && s.profile_settings.should_apply()) {
        const std::string lvl = s.adapter.get_current_level_code();
        if (!lvl.empty() && lvl != "STMU" && lvl != "MENU" && lvl != "INIT" && lvl != "ST00") {
            s.gameplay_profile_reapplied = true;
            s.adapter.execute_game_lua(format_apply_profile_settings_lua(s.profile_settings));
        }
    }

    const bool mp_session_live = (s.net.role() != NetworkRole::Disconnected);
    log_tag().set(s.net.role());
    g_mp_active.store(mp_session_live || s.brain_menu.enabled(), std::memory_order_relaxed);
    g_autosave_guard.tick(mp_session_live, [&s] { return s.adapter.get_current_level_code(); });
    set_win_mp_no_pause_menu(mp_session_live);
    set_win_mp_no_save(g_autosave_guard.kept());
    if (save_message_due(std::chrono::steady_clock::now())) g_win_hud.push_message(kSaveOffMessage);
    set_win_mp_no_away_box(mp_session_live);
    if (s.menu_sound_resume_ticks > 0) {
        --s.menu_sound_resume_ticks;
        if (s.menu_sound_resume_ticks == 0 && mp_session_live && s.adapter.is_lua_ready()) {
            // Keep world audio live instead of muting when opening the native Escape/Journal menu in multiplayer
            s.adapter.execute_game_lua("if SoundResumeAll then SoundResumeAll() end; if SoundResumeNonMenu then SoundResumeNonMenu() end");
        }
    }
    s.net.tick(s.adapter, tick_dt);
    s.gamemode.tick(s.net, tick_dt, &s.adapter);
    s.console.tick(tick_dt, s.net, s.gamemode, s.adapter);
    take_discord_join(s, write_win_log);
    if (s.discord.due(dt)) {
        s.discord.update(s.net, s.gamemode, s.adapter.is_lua_ready() ? s.adapter.get_current_level_code() : std::string());
    }
    s.mods.tick(s.net, s.adapter, dt);

    // The brain is a menu of its own, so only a menu opened during play counts.
    const bool game_menu = mp_session_live && s.adapter.is_lua_ready() && is_win_game_menu_open() &&
                           s.adapter.get_current_level_code() != "STMU";

    DWORD fg_pid = 0;
    if (HWND fg = GetForegroundWindow()) {
        GetWindowThreadProcessId(fg, &fg_pid);
    }
    const float ui_dt = std::min(dt, 0.1f);
    bool show_roster = s.hotkeys.roster_pinned;
    ChatOverlayState chat_state{};
    QuickMenuOverlayState menu_state{};
    if (fg_pid == GetCurrentProcessId() && !game_menu) {
        auto kd = [](int vk) -> bool { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
        OverlayKeySnapshot snap{};
        snap.f2        = kd(VK_F2);
        snap.f3        = kd(VK_F3);
        snap.slash     = kd(VK_OEM_2);
        snap.enter     = kd(VK_RETURN);
        snap.escape    = kd(VK_ESCAPE);
        snap.backspace = kd(VK_BACK);
        snap.tab       = kd(VK_TAB);
        snap.up        = kd(VK_UP);
        snap.down      = kd(VK_DOWN);
        snap.left      = kd(VK_LEFT);
        snap.right     = kd(VK_RIGHT);
        snap.shift     = kd(VK_SHIFT);
        snap.alt       = kd(VK_MENU);
        snap.space     = kd(VK_SPACE);
        snap.minus     = kd(VK_OEM_MINUS);
        snap.period    = kd(VK_OEM_PERIOD);
        snap.comma     = kd(VK_OEM_COMMA);
        snap.quote     = kd(VK_OEM_7);
        snap.semicolon = kd(VK_OEM_1);
        for (int i = 0; i < 26; ++i) snap.letters[static_cast<std::size_t>(i)] = kd('A' + i);
        for (int i = 0; i < 10; ++i) snap.digits[static_cast<std::size_t>(i)] = kd('0' + i);
        snap.mouse = overlay_mouse().take();
        snap.pad = pad_input().held();
        const bool was_overlay_locked = s.overlay.locks_controls();
        s.overlay.tick(snap, ui_dt, s.net, s.gamemode, s.adapter, chat_state, menu_state, &s.mods);
        s.brain_menu.tick(snap, ui_dt, s.net, s.adapter, chat_state, menu_state);

        if (!s.overlay.locks_controls()) {
            const bool esc_or_j = snap.escape || snap.letters['j' - 'a'];
            if (!was_overlay_locked && esc_or_j && !s.prev_esc_or_j && mp_session_live) {
                s.menu_sound_resume_ticks = 2;
            }
            s.prev_esc_or_j = esc_or_j;
            // Use F9 for Roster (leave Tab free for Psychonauts' native Stats screen)
            show_roster = s.hotkeys.process(
                kd(VK_F6), kd(VK_F7), kd(VK_F8), kd(VK_F9), false,
                s.net, s.adapter,
                kd(VK_F10), &s.gamemode,
                kd(VK_F12), ui_dt,
                kd(VK_F4), kd(VK_F5), kd(VK_F11));
        } else {
            s.hotkeys.process(false, false, false, false, false,
                              s.net, s.adapter, false, &s.gamemode,
                              false, ui_dt, false, false, false);
            show_roster = false;
        }
    } else {
        OverlayKeySnapshot empty_snap{};
        empty_snap.focused = false;
        empty_snap.game_menu = game_menu;
        s.overlay.tick(empty_snap, ui_dt, s.net, s.gamemode, s.adapter, chat_state, menu_state, &s.mods);
        s.brain_menu.tick(empty_snap, ui_dt, s.net, s.adapter, chat_state, menu_state);
        s.hotkeys.process(false, false, false, false, false,
                          s.net, s.adapter, false, &s.gamemode,
                          false, ui_dt, false, false, false);
        if (s.overlay.locks_controls() || game_menu) {
            show_roster = false;
        }
    }
    overlay_mouse().set_capturing(s.overlay.hides_game_keys() || s.brain_menu.hides_game_keys());
    tick_gamemode_effects(s.net, s.gamemode, s.adapter, s.gamemode_fx, s.overlay.locks_controls(),
                          s.brain_menu.first_person(), game_menu);
    ModeHudPanel panel = build_mode_hud_panel(s.net, s.gamemode);
    if (s.hotkeys.leave_confirm_sec > 0.0f) {
        panel.visible = true;
        panel.accent = ModeHudAccent::Red;
        panel.center_alert = "PRESS F12 AGAIN TO LEAVE MULTIPLAYER -> MAIN MENU";
    }
    // The game's journal and pause menu fill the screen, so the HUD makes way for them.
    if (game_menu && s.hotkeys.leave_confirm_sec <= 0.0f) panel = ModeHudPanel{};
    g_win_hud.set_status_line(game_menu ? std::string() : build_coop_status_line(s.net, s.gamemode));
    g_win_hud.set_mode_panel(panel);
    g_win_hud.set_roster_lines(build_coop_roster_lines(s.net, s.gamemode), show_roster);
    g_win_hud.set_chat_overlay(chat_state);
    g_win_hud.set_quick_menu(menu_state);
    g_win_hud.set_ui_scale(s.brain_menu.ui_scale());
}

void worker_loop() {
    while (g_running.load()) {
        // When D3D9 Present is hooked, all runtime init, Lua, and netcode ticks run on
        // Psychonauts.exe's main render thread inside hooked_d3d9_present() to avoid
        // Lua 4.0 thread races and cross-thread HWND deadlocks.
        const bool present_active = g_d3d9_present_seen.load(std::memory_order_acquire);
        const bool d3d9_expected = g_d3d9_iat_hooked.load(std::memory_order_acquire) ||
                                   g_d3d9_present_hooked.load(std::memory_order_acquire);
        if (!present_active && !d3d9_expected) {
            tick_win32_game_frame();
        } else {
            run_win32_net_without_frames();
        }
        // Always pump the Win32 layered HUD overlay window on the thread that created its HWND.
        if (g_win_started.load(std::memory_order_acquire)) g_win_hud.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

    set_win_mp_no_pause_menu(false);
    set_win_mp_no_save(false);
    set_win_mp_no_away_box(false);
    g_win_hud.shutdown();
    if (g_win_runtime_ready.load(std::memory_order_acquire)) {
        auto& s = win_rt();
        std::lock_guard<std::mutex> lock(s.tick_mutex);
        s.net.stop();
        s.adapter.shutdown();
    }
}

void ensure_worker_started() {
    static std::atomic<bool> started{false};
    if (!started.exchange(true, std::memory_order_acq_rel)) {
        g_running.store(true, std::memory_order_release);
        g_worker_thread = std::thread(worker_loop);
    }
}

void ensure_real_dinput8() {
    if (g_real_dinput8) return;
    char sys_dir[MAX_PATH] = {};
    if (GetSystemDirectoryA(sys_dir, MAX_PATH) > 0) {
        std::string full_path = std::string(sys_dir) + "\\dinput8.dll";
        g_real_dinput8 = LoadLibraryA(full_path.c_str());
    }
}

// In multiplayer, alt-tabbing away must not leave a pause box waiting. Single player keeps it.
void set_win_mp_no_away_box(bool enable) {
    static std::mutex s_mutex; // the game's thread ticks, and the worker restores on the way out
    const std::lock_guard<std::mutex> lock(s_mutex);
    static bool s_scanned = false;
    static bool s_patched = false;
    static std::uint8_t* s_jump = nullptr;

    if (!s_scanned) {
        s_scanned = true;
        auto* img = reinterpret_cast<std::uint8_t*>(GetModuleHandleA(nullptr));
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(img);
        if (dos && dos->e_magic == IMAGE_DOS_SIGNATURE) {
            const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(img + dos->e_lfanew);
            if (nt->Signature == IMAGE_NT_SIGNATURE) {
                const auto off = find_away_box_jump(img, nt->OptionalHeader.SizeOfImage,
                                                    reinterpret_cast<std::uintptr_t>(img));
                if (off) s_jump = img + *off;
            }
        }
        if (!s_jump) write_win_log("[multiplayer] WARN: the game's away-pause box wasn't found; it still appears");
    }

    if (!s_jump || s_patched == enable) return;
    DWORD old_prot = 0;
    if (VirtualProtect(s_jump, 1, PAGE_EXECUTE_READWRITE, &old_prot)) {
        *s_jump = enable ? 0xEB : 0x75; // jmp, or the game's own jne
        FlushInstructionCache(GetCurrentProcess(), s_jump, 1);
        VirtualProtect(s_jump, 1, old_prot, &old_prot);
        s_patched = enable;
    }
}

bool write_win_code(std::uint8_t* at, const std::uint8_t* bytes, std::size_t size) {
    DWORD old_prot = 0;
    if (!VirtualProtect(at, size, PAGE_EXECUTE_READWRITE, &old_prot)) return false;
    std::memcpy(at, bytes, size);
    FlushInstructionCache(GetCurrentProcess(), at, size);
    VirtualProtect(at, size, old_prot, &old_prot);
    return true;
}

// The game calls this as a member function: the object is in ecx, and the function takes the rest off the stack.
bool __fastcall win_can_save_in_slot(void*, void*, int slot, const char*, bool) { return refuse_save(slot); }

void set_win_mp_no_save(bool enable) {
    static std::mutex s_mutex; // the game's thread ticks, and the worker restores on the way out
    const std::lock_guard<std::mutex> lock(s_mutex);
    static bool s_scanned = false;
    static std::uint8_t* s_check = nullptr;
    static SaveBlock s_block;
    if (enable && !s_scanned) {
        s_scanned = true;
        auto* img = reinterpret_cast<std::uint8_t*>(GetModuleHandleA(nullptr));
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(img);
        if (dos && dos->e_magic == IMAGE_DOS_SIGNATURE) {
            const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(img + dos->e_lfanew);
            if (nt->Signature == IMAGE_NT_SIGNATURE) {
                if (const auto at = find_win32_save_check(img, nt->OptionalHeader.SizeOfImage)) s_check = img + *at;
            }
        }
    }
    s_block.set(enable, s_check, reinterpret_cast<const void*>(&win_can_save_in_slot), write_win_code);
    static bool s_said = false;
    if (enable && !s_block.blocked() && !s_said) {
        s_said = true;
        write_win_log(kSaveStillOnWarning);
        if (!g_autosave_kept.load(std::memory_order_acquire)) {
            write_win_log("[multiplayer] WARN: the game's file functions weren't found either; the autosave isn't protected");
            g_win_hud.push_message("Multiplayer can't protect your autosave in this copy of the game. Save to a numbered slot before you play.", 30.0f);
        }
    }
}

void set_win_mp_no_pause_menu(bool enable) {
    struct PatchSite {
        std::uint8_t* addr;
        std::uint8_t orig[3];
        std::uint8_t patched[3];
    };
    static bool s_scanned = false;
    static bool s_patched = false;
    static std::vector<PatchSite> s_sites;

    if (!s_scanned) {
        s_scanned = true;
        HMODULE exe = GetModuleHandleA(nullptr);
        if (exe) {
            auto* img = reinterpret_cast<std::uint8_t*>(exe);
            auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(img);
            if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
                auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(img + dos->e_lfanew);
                if (nt->Signature == IMAGE_NT_SIGNATURE) {
                    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
                    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
                        if (std::memcmp(sec[i].Name, ".text", 5) == 0) {
                            std::uint8_t* base = img + sec[i].VirtualAddress;
                            const std::size_t len = sec[i].Misc.VirtualSize;
                            // Match inlined EInGamePage::IsDebugMenuActive():
                            //   mov r1, [page+0x100]; xor r2, r2; cmp r1, [page+0x15c]; sete r2_lo (0F 94 C0/C2)
                            for (std::size_t off = 0; off + 16 < len; ++off) {
                                if (base[off] == 0x00 && base[off + 1] == 0x01 &&
                                    base[off + 2] == 0x00 && base[off + 3] == 0x00 &&
                                    base[off + 4] == 0x33 && base[off + 6] == 0x3B &&
                                    base[off + 8] == 0x5C && base[off + 9] == 0x01 &&
                                    base[off + 10] == 0x00 && base[off + 11] == 0x00 &&
                                    base[off + 12] == 0x0F && base[off + 13] == 0x94 &&
                                    (base[off + 14] == 0xC0 || base[off + 14] == 0xC2)) {
                                    PatchSite site{};
                                    site.addr = base + off + 12;
                                    std::memcpy(site.orig, site.addr, 3);
                                    // Replace `sete al` (0F 94 C0) with `mov al, 1; nop` (B0 01 90)
                                    // or `sete dl` (0F 94 C2) with `mov dl, 1; nop` (B2 01 90)
                                    site.patched[0] = (base[off + 14] == 0xC0) ? 0xB0 : 0xB2;
                                    site.patched[1] = 0x01;
                                    site.patched[2] = 0x90;
                                    s_sites.push_back(site);
                                }
                            }
                            break;
                        }
                    }
                }
            }
        }
    }

    if (s_sites.empty() || s_patched == enable) return;
    for (const auto& site : s_sites) {
        DWORD old_prot = 0;
        if (VirtualProtect(site.addr, 3, PAGE_EXECUTE_READWRITE, &old_prot)) {
            std::memcpy(site.addr, enable ? site.patched : site.orig, 3);
            FlushInstructionCache(GetCurrentProcess(), site.addr, 3);
            VirtualProtect(site.addr, 3, old_prot, &old_prot);
        }
    }
    s_patched = enable;
}

} // namespace

} // namespace psycoop

extern "C" HRESULT WINAPI PsyCoop_DirectInput8Create(
    HINSTANCE hinst,
    DWORD dwVersion,
    REFIID riidltf,
    LPVOID* ppvOut,
    void* punkOuter) {
    if (psycoop::multiplayer_requested) {
        psycoop::ensure_win_video_skip_hooks();
        psycoop::ensure_worker_started();
    }
    psycoop::ensure_real_dinput8();
    if (!psycoop::g_real_dinput8) {
        return E_FAIL;
    }

    using DirectInput8CreateFn = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, void*);
    auto real_fn = reinterpret_cast<DirectInput8CreateFn>(
        GetProcAddress(psycoop::g_real_dinput8, "DirectInput8Create"));
    if (!real_fn) {
        return E_FAIL;
    }
    const HRESULT result = real_fn(hinst, dwVersion, riidltf, ppvOut, punkOuter);
    if (SUCCEEDED(result) && ppvOut && *ppvOut && psycoop::multiplayer_requested) {
        psycoop::win32_input::hook_direct_input(*ppvOut);
    }
    return result;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        psycoop::g_self_module = hModule;
        // Only patch PE IAT under loader lock (no thread spawn / DLL load / std::call_once here).
        // An installed proxy is shared with single-player and direct launches. Asleep needs the hooks too: the game
        // makes its input devices and its picture once.
        char requested[8] = {};
        const DWORD size = GetEnvironmentVariableA(psycoop::kMultiplayerVariable, requested, sizeof(requested));
        psycoop::multiplayer_requested =
            size > 0 && size < sizeof(requested) && (!std::strcmp(requested, "1") || !std::strcmp(requested, "asleep"));
        if (psycoop::multiplayer_requested) {
            psycoop::install_main_exe_iat_hooks();
        }
    } else if (ul_reason_for_call == DLL_PROCESS_DETACH) {
        psycoop::g_running.store(false, std::memory_order_release);
        // Per Windows loader-lock rules, never join threads or call FreeLibrary during ExitProcess (lpReserved != nullptr).
        if (lpReserved == nullptr) {
            psycoop::stop_watching_for_crashes();
            if (psycoop::g_worker_thread.joinable()) {
                psycoop::g_worker_thread.join();
            }
            if (psycoop::g_real_dinput8) {
                FreeLibrary(psycoop::g_real_dinput8);
                psycoop::g_real_dinput8 = nullptr;
            }
        } else if (psycoop::g_worker_thread.joinable()) {
            // Windows has already stopped it. Destroying a thread that nobody let go of ends the game with an error (#329).
            psycoop::g_worker_thread.detach();
        }
    }
    return TRUE;
}

#endif // _WIN32
