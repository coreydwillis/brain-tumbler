#ifdef __linux__

#include "adapter/engine_adapter.h"
#include "adapter/lua_bridge_script.h"
#include "adapter/save_block.h"
#include "adapter/video_skip_filter.h"
#include "core/autosave_path.h"
#include "core/config.h"
#include "core/frame_stack.h"
#include "core/log_names.h"
#include "core/log_tag.h"
#include "core/multiplayer_start.h"
#include "core/server_console.h"
#include "core/profile_settings_sync.h"
#include "mods/character_asset_cache.h"
#include "mods/character_registry.h"
#include "mods/gamemode_manager.h"
#include "mods/lua_mod_host.h"
#include "net/discord_presence.h"
#include "net/network_manager.h"
#include "ui/gl_hud_overlay.h"
#include "ui/brain_menu.h"
#include "ui/ingame_overlay_controller.h"

#include <atomic>
#include <condition_variable>
#include <cerrno>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <elf.h>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <pthread.h>
#include <csignal>
#include <sstream>
#include <string>
#include <sys/mman.h>
#include <thread>
#include <unistd.h>
#include <unordered_map>
#include <vector>

namespace psycoop {

namespace {

struct GameApp;
struct EScriptVM;
struct lua_State;

// Verified fixed virtual addresses from unstripped GOG Linux 2.0.0.4 (32-bit i386, ET_EXEC)
namespace gog_linux_addr {
constexpr std::uintptr_t kGameAppSingleton  = 0x086acee0; // GameApp* global singleton
constexpr std::uintptr_t kGetPrefs          = 0x082e25be; // EGamePrefs* GameApp::GetPrefs()
constexpr std::uintptr_t kScriptVMSingleton = 0x086b17ac; // EScriptVM::m_spScriptVM
constexpr std::uintptr_t kGetGlobalState    = 0x082e212c; // lua_State* EScriptVM::GetGlobalState()
constexpr std::uintptr_t kInCutscene        = 0x084c31f4; // bool EScriptVM::InCutscene()
constexpr std::uintptr_t kMainPageSeenLogos = 0x086aec4b; // static bool EMainPage::RenderMenu()::bSeenLogos
constexpr std::uintptr_t kInitProfileInfo   = 0x08334402; // void ELoadSaveGame::initProfileInfo(bool)
constexpr std::uintptr_t kSetMouseSens      = 0x081e3251; // void DFDInput_SetMouseSensitivity(float)
constexpr std::size_t    kGameAppUiMenuOff   = 0x8ce8;    // GameApp::m_pUIMenu
constexpr std::size_t    kGameAppLoadSaveOff = 0x8d00;    // GameApp::m_pLoadSaveGame
constexpr std::size_t    kGameAppSmartCamOff = 0x00e2;    // GameApp::m_bSmartCamera

// Double Fine modified Lua 4.0 C API (lua_Number = float)
constexpr std::uintptr_t kLuaDoString       = 0x081e8505;
constexpr std::uintptr_t kLuaGetGlobal      = 0x081e4be4;
constexpr std::uintptr_t kLuaGetTop         = 0x081e435a;
constexpr std::uintptr_t kLuaSetTop         = 0x081e4375;
constexpr std::uintptr_t kLuaToNumber       = 0x081e4705;
constexpr std::uintptr_t kLuaToString       = 0x081e4784;
constexpr std::uintptr_t kLuaType           = 0x081e44b9;
} // namespace gog_linux_addr

using GetPrefsFn         = std::uint8_t* (*)(GameApp*);
using InitProfileFn      = void (*)(void*, bool);
using SetMouseSensFn     = void (*)(float);
using GetGlobalStateFn   = lua_State* (*)(EScriptVM*);
using InCutsceneFn       = bool (*)(EScriptVM*);
using IsInGameMenuActFn  = bool (*)(void*);
using LuaDoStringFn      = int (*)(lua_State*, const char*);
using LuaGetGlobalFn     = void (*)(lua_State*, const char*);
using LuaGetTopFn        = int (*)(lua_State*);
using LuaSetTopFn        = void (*)(lua_State*, int);
using LuaToNumberFn      = float (*)(lua_State*, int);
using LuaToStringFn      = const char* (*)(lua_State*, int);
using LuaTypeFn          = int (*)(lua_State*, int);

struct LinuxSymbols {
    std::uintptr_t game_app_singleton = gog_linux_addr::kGameAppSingleton;
    std::uintptr_t get_prefs          = gog_linux_addr::kGetPrefs;
    std::uintptr_t script_vm_singleton = gog_linux_addr::kScriptVMSingleton;
    std::uintptr_t get_global_state   = gog_linux_addr::kGetGlobalState;
    std::uintptr_t in_cutscene        = gog_linux_addr::kInCutscene;
    std::uintptr_t main_page_seen_logos = gog_linux_addr::kMainPageSeenLogos;
    std::uintptr_t init_profile_info  = gog_linux_addr::kInitProfileInfo;
    std::uintptr_t set_mouse_sens     = gog_linux_addr::kSetMouseSens;
    std::uintptr_t lua_dostring       = gog_linux_addr::kLuaDoString;
    std::uintptr_t lua_getglobal      = gog_linux_addr::kLuaGetGlobal;
    std::uintptr_t lua_gettop         = gog_linux_addr::kLuaGetTop;
    std::uintptr_t lua_settop         = gog_linux_addr::kLuaSetTop;
    std::uintptr_t lua_tonumber       = gog_linux_addr::kLuaToNumber;
    std::uintptr_t lua_tostring       = gog_linux_addr::kLuaToString;
    std::uintptr_t lua_type           = gog_linux_addr::kLuaType;
    std::uintptr_t is_debug_menu_active = 0;
    std::uintptr_t is_ingame_menu_active = 0;
    std::uintptr_t can_save_in_slot   = 0;
    std::uintptr_t get_input_binding = 0;
    std::uintptr_t set_input_binding = 0;
    bool resolved_from_elf = false;
};

static LinuxSymbols& linux_syms() {
    static LinuxSymbols* syms = []() {
        auto* s = new LinuxSymbols();
        std::ifstream in("/proc/self/exe", std::ios::binary | std::ios::ate);
        if (!in.is_open()) return s;
        const auto sz = in.tellg();
        if (sz < static_cast<std::streamoff>(sizeof(Elf32_Ehdr))) return s;
        std::vector<std::uint8_t> buf(static_cast<std::size_t>(sz));
        in.seekg(0, std::ios::beg);
        if (!in.read(reinterpret_cast<char*>(buf.data()), sz)) return s;

        const auto* eh = reinterpret_cast<const Elf32_Ehdr*>(buf.data());
        if (eh->e_ident[EI_MAG0] != ELFMAG0 || eh->e_ident[EI_MAG1] != ELFMAG1 ||
            eh->e_ident[EI_MAG2] != ELFMAG2 || eh->e_ident[EI_MAG3] != ELFMAG3 ||
            eh->e_ident[EI_CLASS] != ELFCLASS32 || eh->e_shoff == 0 ||
            eh->e_shentsize < sizeof(Elf32_Shdr)) {
            return s;
        }
        const std::size_t sh_end = static_cast<std::size_t>(eh->e_shoff) +
                                   static_cast<std::size_t>(eh->e_shnum) * eh->e_shentsize;
        if (sh_end > buf.size()) return s;

        std::unordered_map<std::string, std::uintptr_t> wanted = {
            {"gGameApp", 0},
            {"_ZN7GameApp8GetPrefsEv", 0},
            {"_ZN9EScriptVM12m_spScriptVME", 0},
            {"_ZN9EScriptVM14GetGlobalStateEv", 0},
            {"_ZN9EScriptVM10InCutsceneEv", 0},
            {"_ZZN9EMainPage10RenderMenuEvE10bSeenLogos", 0},
            {"_ZN13ELoadSaveGame15initProfileInfoEb", 0},
            {"_Z28DFDInput_SetMouseSensitivityf", 0},
            {"lua_dostring", 0},
            {"lua_getglobal", 0},
            {"lua_gettop", 0},
            {"lua_settop", 0},
            {"lua_tonumber", 0},
            {"lua_tostring", 0},
            {"lua_type", 0},
            {"_ZN11EInGamePage17IsDebugMenuActiveEv", 0},
            {"_ZN7EUIMenu18IsInGameMenuActiveEv", 0},
            {"_ZN13ELoadSaveGame17CanSaveGameInSlotEiPKcb", 0},
            {"_Z10GetBindingii", 0},
            {"_Z10SetBindingiii", 0},
        };

        for (std::uint16_t i = 0; i < eh->e_shnum; ++i) {
            const auto* sh = reinterpret_cast<const Elf32_Shdr*>(
                buf.data() + eh->e_shoff + static_cast<std::size_t>(i) * eh->e_shentsize);
            if (sh->sh_type != SHT_SYMTAB || sh->sh_entsize < sizeof(Elf32_Sym) ||
                sh->sh_link >= eh->e_shnum) {
                continue;
            }
            const auto* strsh = reinterpret_cast<const Elf32_Shdr*>(
                buf.data() + eh->e_shoff + static_cast<std::size_t>(sh->sh_link) * eh->e_shentsize);
            if (static_cast<std::size_t>(sh->sh_offset) + sh->sh_size > buf.size() ||
                static_cast<std::size_t>(strsh->sh_offset) + strsh->sh_size > buf.size()) {
                continue;
            }
            const char* strtab = reinterpret_cast<const char*>(buf.data() + strsh->sh_offset);
            const std::size_t count = sh->sh_size / sh->sh_entsize;
            for (std::size_t k = 0; k < count; ++k) {
                const auto* sym = reinterpret_cast<const Elf32_Sym*>(
                    buf.data() + sh->sh_offset + k * sh->sh_entsize);
                if (sym->st_name == 0 || sym->st_name >= strsh->sh_size || sym->st_value == 0) {
                    continue;
                }
                const char* name = strtab + sym->st_name;
                auto it = wanted.find(name);
                if (it != wanted.end()) {
                    it->second = static_cast<std::uintptr_t>(sym->st_value);
                }
            }
        }

        auto apply = [&](const char* key, std::uintptr_t& dst) {
            auto it = wanted.find(key);
            if (it != wanted.end() && it->second != 0) {
                dst = it->second;
                s->resolved_from_elf = true;
            }
        };
        apply("gGameApp", s->game_app_singleton);
        apply("_ZN7GameApp8GetPrefsEv", s->get_prefs);
        apply("_ZN9EScriptVM12m_spScriptVME", s->script_vm_singleton);
        apply("_ZN9EScriptVM14GetGlobalStateEv", s->get_global_state);
        apply("_ZN9EScriptVM10InCutsceneEv", s->in_cutscene);
        apply("_ZZN9EMainPage10RenderMenuEvE10bSeenLogos", s->main_page_seen_logos);
        apply("_ZN13ELoadSaveGame15initProfileInfoEb", s->init_profile_info);
        apply("_Z28DFDInput_SetMouseSensitivityf", s->set_mouse_sens);
        apply("lua_dostring", s->lua_dostring);
        apply("lua_getglobal", s->lua_getglobal);
        apply("lua_gettop", s->lua_gettop);
        apply("lua_settop", s->lua_settop);
        apply("lua_tonumber", s->lua_tonumber);
        apply("lua_tostring", s->lua_tostring);
        apply("lua_type", s->lua_type);
        apply("_Z10GetBindingii", s->get_input_binding);
        apply("_Z10SetBindingiii", s->set_input_binding);
        apply("_ZN11EInGamePage17IsDebugMenuActiveEv", s->is_debug_menu_active);
        apply("_ZN7EUIMenu18IsInGameMenuActiveEv", s->is_ingame_menu_active);
        apply("_ZN13ELoadSaveGame17CanSaveGameInSlotEiPKcb", s->can_save_in_slot);
        return s;
    }();
    return *syms;
}

static void set_linux_mp_no_pause_menu(bool enable) {
    static bool s_hook_ready = false;
    static bool s_hook_failed = false;
    static bool s_patched = false;
    static std::uint8_t* s_fn = nullptr;
    static std::uint8_t s_orig_bytes[6] = {};
    if (s_hook_failed) return;

    if (!s_hook_ready) {
        const std::uintptr_t addr = linux_syms().is_debug_menu_active;
        if (addr == 0) {
            s_hook_failed = true;
            return;
        }
        auto* fn = reinterpret_cast<std::uint8_t*>(addr);
        // Verify exact i386 prologue (push ebp; mov ebp, esp) before modifying code
        if (fn[0] != 0x55 || fn[1] != 0x89 || fn[2] != 0xE5) {
            s_hook_failed = true;
            return;
        }
        std::memcpy(s_orig_bytes, fn, sizeof(s_orig_bytes));
        s_fn = fn;
        s_hook_ready = true;
    }

    if (s_patched == enable || !s_fn) return;
    const long page_sz = ::sysconf(_SC_PAGESIZE);
    if (page_sz <= 0) {
        s_hook_failed = true;
        return;
    }
    const std::uintptr_t page_start = reinterpret_cast<std::uintptr_t>(s_fn) &
                                      ~static_cast<std::uintptr_t>(page_sz - 1);
    const std::size_t off_in_page = static_cast<std::size_t>(reinterpret_cast<std::uintptr_t>(s_fn) - page_start);
    const std::size_t span = (off_in_page + sizeof(s_orig_bytes) > static_cast<std::size_t>(page_sz))
                                 ? static_cast<std::size_t>(page_sz) * 2
                                 : static_cast<std::size_t>(page_sz);
    if (::mprotect(reinterpret_cast<void*>(page_start), span, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) {
        s_hook_failed = true;
        return;
    }
    static constexpr std::uint8_t kReturnTrue[6] = {0xB8, 0x01, 0x00, 0x00, 0x00, 0xC3}; // mov eax, 1; ret
    std::memcpy(s_fn, enable ? kReturnTrue : s_orig_bytes, sizeof(s_orig_bytes));
    __builtin___clear_cache(reinterpret_cast<char*>(s_fn), reinterpret_cast<char*>(s_fn + sizeof(s_orig_bytes)));
    ::mprotect(reinterpret_cast<void*>(page_start), span, PROT_READ | PROT_EXEC);
    s_patched = enable;
}

static bool write_linux_code(std::uint8_t* at, const std::uint8_t* bytes, std::size_t size) {
    const long page = ::sysconf(_SC_PAGESIZE);
    if (page <= 0) return false;
    const auto start = reinterpret_cast<std::uintptr_t>(at) & ~static_cast<std::uintptr_t>(page - 1);
    const std::size_t span = reinterpret_cast<std::uintptr_t>(at) + size - start;
    if (::mprotect(reinterpret_cast<void*>(start), span, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) return false;
    std::memcpy(at, bytes, size);
    __builtin___clear_cache(reinterpret_cast<char*>(at), reinterpret_cast<char*>(at + size));
    ::mprotect(reinterpret_cast<void*>(start), span, PROT_READ | PROT_EXEC);
    return true;
}

static bool linux_can_save_in_slot(void*, int slot, const char*, bool) { return refuse_save(slot); }

void write_linux_log(const std::string& msg);

static void set_linux_mp_no_save(bool enable) {
    static SaveBlock s_block;
    s_block.set(enable, reinterpret_cast<std::uint8_t*>(linux_syms().can_save_in_slot),
                reinterpret_cast<const void*>(&linux_can_save_in_slot), write_linux_code);
    static bool s_said = false;
    if (enable && !s_block.blocked() && !s_said) {
        s_said = true;
        write_linux_log(kSaveStillOnWarning);
    }
}

// Controllers the game has opened, through SDL 1.2. The hooks at the end of this file fill it.
struct LinuxPad {
    void* joystick = nullptr;
    PadButtonFilter buttons;
    std::array<PadButtonFilter, 4> hats;
    PadAxisFilter axes;
};
static std::array<LinuxPad, PadInput::kPads>& linux_pads() {
    static std::array<LinuxPad, PadInput::kPads> pads;
    return pads;
}
static LinuxPad* find_linux_pad(void* joystick) {
    for (auto& pad : linux_pads()) {
        if (joystick && pad.joystick == joystick) return &pad;
    }
    return nullptr;
}

// The real SDL functions, past our own hooks
using JoyButtonFn = std::uint8_t (*)(void*, int);
using JoyAxisFn = std::int16_t (*)(void*, int);
using JoyCountFn = int (*)(void*);
static std::uint8_t real_joy_button(void* joystick, int button) {
    static const auto fn = reinterpret_cast<JoyButtonFn>(dlsym(RTLD_NEXT, "SDL_JoystickGetButton"));
    return fn ? fn(joystick, button) : 0;
}
static std::int16_t real_joy_axis(void* joystick, int axis) {
    static const auto fn = reinterpret_cast<JoyAxisFn>(dlsym(RTLD_NEXT, "SDL_JoystickGetAxis"));
    return fn ? fn(joystick, axis) : std::int16_t{0};
}
static std::uint8_t real_joy_hat(void* joystick, int hat) {
    static const auto fn = reinterpret_cast<JoyButtonFn>(dlsym(RTLD_NEXT, "SDL_JoystickGetHat"));
    static const auto hats = reinterpret_cast<JoyCountFn>(dlsym(RTLD_NEXT, "SDL_JoystickNumHats"));
    return fn && hats && hat < hats(joystick) ? fn(joystick, hat) : 0;
}

// Both sticks pressed in, which opens the quick menu. Buttons 9 and 10 on the Linux Xbox driver.
static bool both_sticks_in(void* joystick) {
    return pad_input().listening() && real_joy_button(joystick, 9) && real_joy_button(joystick, 10);
}
// The press that completes the shortcut is hidden from the game, even though the menu isn't open yet.
static bool hide_stick_event(const std::uint8_t* event) {   // SDL_JOYBUTTONDOWN: type, which, button, state
    if (event[0] != 10 || (event[2] != 9 && event[2] != 10)) return false;
    for (const auto& pad : linux_pads()) {
        if (pad.joystick && both_sticks_in(pad.joystick)) return true;
    }
    return false;
}

// What the game's controllers hold now. Buttons 0 to 3 are A, B, X and Y, as in the game's own list.
static std::uint32_t read_linux_pads() {
    std::uint32_t out = 0;
    std::size_t index = 0;
    for (const auto& pad : linux_pads()) {
        const std::size_t at = index++;
        if (!pad.joystick) {
            pad_input().set_look(at, 0, 0, false);
            continue;
        }
        pad_input().set_look(at, real_joy_axis(pad.joystick, kLinuxLookX), real_joy_axis(pad.joystick, kLinuxLookY),
                             real_joy_axis(pad.joystick, kLinuxLookTrigger) > 4000);
        out |= pad_stick(real_joy_axis(pad.joystick, 0), real_joy_axis(pad.joystick, 1)) | pad_hat(real_joy_hat(pad.joystick, 0));
        static constexpr std::uint32_t kFace[] = {kPadA, kPadB, kPadX, kPadY};
        for (int i = 0; i < 4; ++i) {
            if (real_joy_button(pad.joystick, i)) out |= kFace[i];
        }
        if (both_sticks_in(pad.joystick)) out |= kPadSticks;
    }
    return out;
}

static bool is_linux_ingame_menu_open() {
    const auto& syms = linux_syms();
    if (syms.is_ingame_menu_active == 0 || syms.script_vm_singleton == 0) return false;
    // EUIMenu is not constructed until after GameApp::InitRender / ScriptVM startup;
    // calling IsInGameMenuActive during ERenderer::initPlatform() crashes with SIGSEGV.
    void* vm = *reinterpret_cast<void**>(syms.script_vm_singleton);
    if (!vm) return false;
    GameApp* app = *reinterpret_cast<GameApp**>(syms.game_app_singleton);
    if (!app) return false;
    void* ui_menu = *reinterpret_cast<void**>(reinterpret_cast<std::uint8_t*>(app) + gog_linux_addr::kGameAppUiMenuOff);
    if (!ui_menu) return false;
    return reinterpret_cast<IsInGameMenuActFn>(syms.is_ingame_menu_active)(ui_menu);
}

// Lua 4.0 type constants: LUA_TUSERDATA=0, LUA_TNIL=1, LUA_TNUMBER=2, LUA_TSTRING=3, LUA_TTABLE=4, LUA_TFUNCTION=5
constexpr int kLuaTNumber = 2;
constexpr int kLuaTString = 3;

static GlHudOverlay& g_hud() {
    static GlHudOverlay* hud = new GlHudOverlay();
    return *hud;
}
static std::string& g_log_role() {
    static std::string* role = new std::string("standby");
    return *role;
}
static std::atomic<bool> g_mp_active{false};
static AutosaveGuard g_autosave_guard;
static std::atomic<bool> g_skip_intro{false};
static std::atomic<bool> g_keep_cutscenes{true};
static std::atomic<bool> g_show_story_intro{false};

std::filesystem::path resolve_linux_exe_path() {
    char buf[4096] = {};
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        return std::filesystem::path(buf);
    }
    return {};
}

bool is_psychonauts_linux_exe() {
    const auto exe = resolve_linux_exe_path();
    if (exe.empty()) return false;
    std::string fname = exe.filename().string();
    for (char& c : fname) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return fname.find("psychonauts") != std::string::npos;
}

std::string resolve_linux_ini_path() {
    const auto exe = resolve_linux_exe_path();
    std::error_code ec;
    if (!exe.empty()) {
        const auto next_to_exe = exe.parent_path() / "brain-tumbler.ini";
        if (std::filesystem::is_regular_file(next_to_exe, ec)) {
            return next_to_exe.string();
        }
    }
    return "brain-tumbler.ini";
}

void init_linux_log_files(const std::string& role) {
    g_log_role() = (role == "host" || role == "client") ? role : "standby";
    if (const char* home = std::getenv("HOME")) {
        const std::string dir = std::string(home) + "/.local/share/brain-tumbler-multiplayer/";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        {
            std::ofstream clear_role(dir + "brain-tumbler-" + g_log_role() + ".log", std::ios::trunc);
        }
        std::ofstream combined(dir + "brain-tumbler.log", std::ios::app);
        if (combined.is_open()) {
            combined << "\n--- multiplayer session (" << g_log_role() << ") " << log_time(std::time(nullptr), "%Y-%m-%d %H:%M") << LogNames::kMark << " ---\n";
        }
    }
}

void write_linux_log(const std::string& msg) {
    const std::string clean = log_names().clean(msg);
    std::fprintf(stderr, "%s\n", clean.c_str());   // the starter keeps this in a file too
    if (const char* home = std::getenv("HOME")) {
        const std::string dir = std::string(home) + "/.local/share/brain-tumbler-multiplayer/";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        {
            std::ofstream out(dir + "brain-tumbler-" + g_log_role() + ".log", std::ios::app);
            if (out.is_open()) {
                out << clean << "\n";
            }
        }
        {
            std::ofstream out(dir + "brain-tumbler.log", std::ios::app);
            if (out.is_open()) {
                out << log_tag().text(g_log_role(), std::time(nullptr)) << clean << "\n";
            }
        }
    }
}

} // namespace

class LinuxPreloadAdapter final : public EngineAdapter {
public:
    bool is_game_menu_open() const override { return is_linux_ingame_menu_open(); }
    int get_input_binding(int action, int slot) const override {
        const auto fn = reinterpret_cast<int (*)(int, int)>(linux_syms().get_input_binding);
        return fn ? fn(action, slot) : -1;
    }
    bool set_input_binding(int action, int input, int slot) override {
        const auto fn = reinterpret_cast<bool (*)(int, int, int)>(linux_syms().set_input_binding);
        return fn && fn(action, input, slot);
    }

    bool initialize() override {
        write_linux_log("[multiplayer] Brain Tumbler v" BRAIN_TUMBLER_VERSION ", multiplayer v" MULTIPLAYER_VERSION);
        write_linux_log("[multiplayer] LinuxPreloadAdapter initialized (32-bit GOG/Steam ELF)");
        return true;
    }

    void shutdown() override {
        write_linux_log("[multiplayer] LinuxPreloadAdapter shutting down");
    }

    bool is_lua_ready() const override {
        return active_lua_state() != nullptr;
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

        if (EScriptVM* vm = active_script_vm()) {
            auto in_cutscene = reinterpret_cast<InCutsceneFn>(linux_syms().in_cutscene);
            state.in_cutscene = in_cutscene(vm);
        }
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
        // Enable unlocked PSI powers via native EnablePower(id, 0).
        // Second arg is bTrainerActive: passing 1 causes DrawPowerLayout (pressing '2') to
        // dereference NULL trainer-icon textures for powers without an active tutorial trainer!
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

    void write_hud_log(const std::string& message) override { write_linux_log(message); }

    void show_hud_message(const std::string& message) override {
        write_linux_log(message);
        g_hud().push_message(without_log_tag(message));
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
        GameApp* app = *reinterpret_cast<GameApp**>(linux_syms().game_app_singleton);
        std::uint8_t* prefs = app && preload_only_ != 0 ? reinterpret_cast<GetPrefsFn>(linux_syms().get_prefs)(app) : nullptr;
        if (prefs) prefs[0x10] = preload_only_;
        preload_only_ = 0;
    }

    bool execute_game_lua(const std::string& lua_chunk) override {
        lua_State* L = active_lua_state();
        if (!L) return false;
        ensure_helpers(L);
        return do_string(L, lua_chunk.c_str()) == 0;
    }

private:
    static EScriptVM* active_script_vm() {
        auto** slot = reinterpret_cast<EScriptVM**>(linux_syms().script_vm_singleton);
        return slot ? *slot : nullptr;
    }

    static lua_State* active_lua_state() {
        EScriptVM* vm = active_script_vm();
        if (!vm) return nullptr;
        auto get_state = reinterpret_cast<GetGlobalStateFn>(linux_syms().get_global_state);
        return get_state(vm);
    }

    static int do_string(lua_State* L, const char* code) {
        const auto& syms = linux_syms();
        auto fn = reinterpret_cast<LuaDoStringFn>(syms.lua_dostring);
        if (!fn) return -1;
        auto get_top = reinterpret_cast<LuaGetTopFn>(syms.lua_gettop);
        auto set_top = reinterpret_cast<LuaSetTopFn>(syms.lua_settop);
        if (get_top && set_top) {
            const int saved_top = get_top(L);
            const int rc = fn(L, code);
            set_top(L, saved_top);
            return rc;
        }
        return fn(L, code);
    }

    void clear_preload_flag() const {
        GameApp* app = linux_syms().game_app_singleton && linux_syms().get_prefs
            ? *reinterpret_cast<GameApp**>(linux_syms().game_app_singleton) : nullptr;
        if (app) {
            auto get_prefs = reinterpret_cast<GetPrefsFn>(linux_syms().get_prefs);
            std::uint8_t* prefs = get_prefs(app);
            if (prefs && prefs[0x10] != 0) {
                preload_only_ = prefs[0x10];
                prefs[0x10] = 0; // Allow loading cached cross-level character .plb/.jan from WorkResource/
            }
        }
    }

    // O(1) guard: avoids reparsing the helper script every frame.
    // Whenever LoadNewLevel resets Lua globals, immediately re-apply keep_cutscenes_
    // BEFORE __psycoop_poll_local() can inspect __psycoop_keep_cutscenes.
    void ensure_helpers(lua_State* L) const {
        if (g_mp_active.load(std::memory_order_relaxed) || dressed_up_ || loose_files_) clear_preload_flag();
        if (read_global_float(L, "__psycoop_helpers_loaded") != 1.0f) {
            for (const char* chunk : kSharedLuaHelperChunks) {
                do_string(L, chunk);
            }
            do_string(L, keep_cutscenes_ ? "__psycoop_keep_cutscenes = 1" : "__psycoop_keep_cutscenes = 0");
        }
    }

    static float read_global_float(lua_State* L, const char* name) {
        const auto& syms = linux_syms();
        auto get_top = reinterpret_cast<LuaGetTopFn>(syms.lua_gettop);
        auto set_top = reinterpret_cast<LuaSetTopFn>(syms.lua_settop);
        auto get_global = reinterpret_cast<LuaGetGlobalFn>(syms.lua_getglobal);
        auto lua_type = reinterpret_cast<LuaTypeFn>(syms.lua_type);
        auto to_number = reinterpret_cast<LuaToNumberFn>(syms.lua_tonumber);

        const int top = get_top(L);
        get_global(L, name);
        float result = 0.0f;
        if (lua_type(L, -1) == kLuaTNumber) {
            result = to_number(L, -1);
        }
        set_top(L, top);
        return result;
    }

    static std::string read_global_string(lua_State* L, const char* name) {
        const auto& syms = linux_syms();
        auto get_top = reinterpret_cast<LuaGetTopFn>(syms.lua_gettop);
        auto set_top = reinterpret_cast<LuaSetTopFn>(syms.lua_settop);
        auto get_global = reinterpret_cast<LuaGetGlobalFn>(syms.lua_getglobal);
        auto lua_type = reinterpret_cast<LuaTypeFn>(syms.lua_type);
        auto to_string = reinterpret_cast<LuaToStringFn>(syms.lua_tostring);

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

    mutable std::uint8_t preload_only_ = 0; // what the game had, while it's changed
    bool loose_files_ = false; // our own files are wanted on the shared brain
    bool dressed_up_ = false; // the shared brain shows another character, whose files are cached ones
    bool keep_cutscenes_ = true;
    mutable bool polled_this_frame_ = false;
    mutable std::string cached_level_;
    std::array<std::string, kMaxPlayers> cached_names_{};
};

struct LinuxRuntime {
    LinuxPreloadAdapter adapter;
    CoopNetworkManager net;
    GameModeManager gamemode;
    ServerConsole console;
    DiscordPresence discord;
    GameModeFxState gamemode_fx;
    CoopHotkeyState hotkeys;
    InGameOverlayController overlay;
    BrainMenu brain_menu;
    LuaModHost mods;
    MultiplayerSwitch power;
    bool initialized = false;
    bool assets_cached = false;
    bool profile_loaded = false;
    bool gameplay_profile_reapplied = false;
    bool was_native_menu_open = false;
    int menu_sound_resume_ticks = 0;
    LoadedProfileSettings profile_settings{};
    std::chrono::steady_clock::time_point last_frame{};

    // Everything runs when the game draws a frame. Linux stops frames when the window can't be seen, so
    // this thread keeps the network going until they come back.
    std::mutex mutex; // held while a frame or the thread uses anything above
    std::chrono::steady_clock::time_point last_net_tick{};
    std::thread net_thread;
    std::condition_variable net_wake;
    std::mutex net_wake_mutex;
    bool net_stopping = false;
};

constexpr auto kNoFramesAfter = std::chrono::seconds(2); // most level loads are over before this

static float seconds_between(std::chrono::steady_clock::time_point from, std::chrono::steady_clock::time_point to) {
    return std::chrono::duration<float>(to - from).count();
}

static void run_net_without_frames(LinuxRuntime& s) {
    std::unique_lock<std::mutex> wake(s.net_wake_mutex);
    while (!s.net_wake.wait_for(wake, std::chrono::milliseconds(50), [&s] { return s.net_stopping; })) {
        // Never wait for the lock: the game can quit, or load a level, while a frame holds it
        std::unique_lock<std::mutex> lock(s.mutex, std::try_to_lock);
        if (!lock.owns_lock()) continue;
        const auto now = std::chrono::steady_clock::now();
        if (now - s.last_frame < kNoFramesAfter) continue;
        s.net.tick_without_game(seconds_between(s.last_net_tick, now));
        s.last_net_tick = now;
    }
}

static void start_net_thread(LinuxRuntime& s) {
    // The game's own threads get its signals
    sigset_t all, before;
    sigfillset(&all);
    pthread_sigmask(SIG_SETMASK, &all, &before);
    try {
        s.net_thread = std::thread(run_net_without_frames, std::ref(s));
    } catch (const std::system_error&) {
        write_linux_log("[multiplayer] Couldn't start the network thread. A hosted game is only listed while the game draws.");
    }
    pthread_sigmask(SIG_SETMASK, &before, nullptr);
}

static void stop_net_thread(LinuxRuntime& s) {
    {
        std::lock_guard<std::mutex> wake(s.net_wake_mutex);
        s.net_stopping = true;
    }
    s.net_wake.notify_all();
    if (s.net_thread.joinable()) s.net_thread.join();
}

static void sync_linux_user_profile(LinuxRuntime& s) {
    if (!s.adapter.is_lua_ready()) {
        return;
    }
    const auto& syms = linux_syms();
    if (!s.profile_loaded) {
        auto* app = *reinterpret_cast<GameApp**>(syms.game_app_singleton);
        if (!app) {
            return;
        }
        void* lsg = *reinterpret_cast<void**>(reinterpret_cast<std::uint8_t*>(app) + gog_linux_addr::kGameAppLoadSaveOff);
        if (!lsg) {
            return;
        }
        s.profile_loaded = true;
        // Load existing Profile 1..3 .ini files (mouse sensitivity, camera invert, controller spin fix, keybinds)
        // before multiplayer warps past STMU's profile selector.
        reinterpret_cast<InitProfileFn>(syms.init_profile_info)(lsg, true);
        const auto exe = resolve_linux_exe_path();
        s.profile_settings = load_user_profile_settings(exe.empty() ? std::filesystem::path{} : exe.parent_path());
        if (s.profile_settings.should_apply()) {
            s.adapter.execute_game_lua(format_apply_profile_settings_lua(s.profile_settings));
            reinterpret_cast<SetMouseSensFn>(syms.set_mouse_sens)(s.profile_settings.mouse_sensitivity);
            *(reinterpret_cast<std::uint8_t*>(app) + gog_linux_addr::kGameAppSmartCamOff) =
                s.profile_settings.smart_camera ? 1 : 0;
        }
        write_linux_log("[multiplayer] Loaded user Psychonauts profile & launcher settings (found_ini=" +
                        std::string(s.profile_settings.found_profile ? "1" : "0") +
                        ", override=" + (s.profile_settings.has_launcher_override ? "1" : "0") +
                        ", invert_h=" + (s.profile_settings.invert_cam_horiz ? "1" : "0") +
                        ", invert_v=" + (s.profile_settings.invert_cam_vert ? "1" : "0") +
                        ", invert_fp=" + (s.profile_settings.invert_fp_cam ? "1" : "0") +
                        ", smart_cam=" + (s.profile_settings.smart_camera ? "1" : "0") +
                        ", mouse_sens=" + std::to_string(s.profile_settings.mouse_sensitivity) + ")");
        return;
    }

    if (!s.gameplay_profile_reapplied && s.profile_settings.should_apply()) {
        const std::string lvl = s.adapter.get_current_level_code();
        if (!lvl.empty() && lvl != "STMU" && lvl != "MENU" && lvl != "INIT" && lvl != "ST00") {
            s.gameplay_profile_reapplied = true;
            s.adapter.execute_game_lua(format_apply_profile_settings_lua(s.profile_settings));
            reinterpret_cast<SetMouseSensFn>(syms.set_mouse_sens)(s.profile_settings.mouse_sensitivity);
            if (auto* app = *reinterpret_cast<GameApp**>(syms.game_app_singleton)) {
                *(reinterpret_cast<std::uint8_t*>(app) + gog_linux_addr::kGameAppSmartCamOff) =
                    s.profile_settings.smart_camera ? 1 : 0;
            }
        }
    }
}

static LinuxRuntime& linux_rt() {
    static LinuxRuntime* rt = new LinuxRuntime();
    return *rt;
}

static void set_linux_movie_rules(const CoopConfig& cfg) {
    g_skip_intro.store(cfg.skip_intro, std::memory_order_relaxed);
    g_keep_cutscenes.store(cfg.keep_cutscenes, std::memory_order_relaxed);
    g_show_story_intro.store(cfg.show_story_intro && (cfg.gamemode.empty() || cfg.gamemode == "coop"),
                             std::memory_order_relaxed);
}

static void prepare_linux_characters(LinuxRuntime& s) {
    if (!s.assets_cached) {
        s.assets_cached = true;
        const auto exe = resolve_linux_exe_path();
        const auto wr = find_work_resource_dir(exe.empty() ? std::filesystem::path{} : exe.parent_path());
        const auto cstats = ensure_character_assets_cached(wr);
        write_linux_log("[multiplayer] WorkResource='" + wr.string() +
                        "' writable=" + (cstats.writable ? "1" : "0") +
                        " cached=" + (cstats.skipped_cached ? "1" : "0") +
                        " wrote=" + std::to_string(cstats.meshes_written) + "m/" +
                        std::to_string(cstats.textures_written) + "t/" +
                        std::to_string(cstats.anims_written) + "a");
    }
}

// On the first frame, and again each time the player goes back to multiplayer
static void start_linux_multiplayer(LinuxRuntime& s, const CoopConfig& cfg) {
    g_mp_active.store(is_session_mode(cfg) || is_menu_mode(cfg), std::memory_order_relaxed);
    set_linux_movie_rules(cfg);
    prepare_linux_characters(s);
    std::filesystem::path mods_dir;
    if (const char* env_mods = std::getenv("BRAIN_TUMBLER_MODS_DIR"); env_mods && env_mods[0] != '\0') {
        mods_dir = env_mods;
    } else if (const char* home = std::getenv("HOME"); home && home[0] != '\0') {
        mods_dir = std::filesystem::path(home) / ".local/share/brain-tumbler-multiplayer/mods";
    }
    start_multiplayer(s, cfg, mods_dir, write_linux_log,
                      [](const std::string& line) {
                          write_linux_log(line);
                          g_hud().push_message(line);
                      },
                      set_linux_movie_rules);
}

static void stop_linux_multiplayer(LinuxRuntime& s) {
    stop_multiplayer(s, g_hud());
    set_linux_mp_no_pause_menu(false);
    g_mp_active.store(false, std::memory_order_relaxed);
    s.was_native_menu_open = false;
    s.menu_sound_resume_ticks = 0;
}

static void init_from_config() {
    auto& s = linux_rt();
    const CoopConfig cfg = load_game_config(resolve_linux_ini_path());
    const bool asleep = starts_asleep();
    if (!asleep && (is_session_mode(cfg) || is_menu_mode(cfg)) && cfg.skip_intro && is_psychonauts_linux_exe() &&
        linux_syms().resolved_from_elf && linux_syms().main_page_seen_logos != 0) {
        *reinterpret_cast<volatile std::uint8_t*>(linux_syms().main_page_seen_logos) = 1;
    }
    init_linux_log_files(asleep ? std::string() : cfg.mode);
    s.adapter.initialize();
    s.last_frame = std::chrono::steady_clock::now();
    s.last_net_tick = s.last_frame;
    s.power.begin(!asleep);
    s.power.set_default_character(cfg.character);
    if (asleep) {
        pad_input().set_listening(false);
        write_linux_log("[multiplayer] Asleep until a script starts it");
        if (uses_shared_brain()) prepare_linux_characters(s);
    } else {
        start_linux_multiplayer(s, cfg);
    }
}

static bool keep_autosave(const char* path) {
    return g_autosave_guard.kept() && is_autosave_path(path);
}

} // namespace psycoop

// The launcher's graphics library asks for this, and leaves Show Framerate to the overlay here
extern "C" __attribute__((visibility("default"), used)) int brain_tumbler_shows_framerate() {
    return 1;
}

extern "C" void SDL_GL_SwapBuffers(void) {
    using SwapFn = void (*)(void);
    static SwapFn real_swap = reinterpret_cast<SwapFn>(dlsym(RTLD_NEXT, "SDL_GL_SwapBuffers"));

    if (!psycoop::is_psychonauts_linux_exe()) {
        if (real_swap) real_swap();
        return;
    }

    auto& s = psycoop::linux_rt();
    // The opening movie plays inside our tick and draws its own frames. This thread already holds the lock.
    static thread_local bool in_frame = false;
    if (in_frame) {
        const auto now = std::chrono::steady_clock::now();
        if (s.net.playing_movie()) s.net.tick_without_game(psycoop::seconds_between(s.last_net_tick, now));
        s.last_frame = s.last_net_tick = now;
        if (real_swap) real_swap();
        return;
    }
    // A script's own movie draws from that script's small stack, where a whole tick may not fit (#323)
    const char here = 0;
    static const psycoop::FirstFrameStack usual_stack(&here);
    if (!usual_stack.is_here(&here)) {
        static std::chrono::steady_clock::time_point last_try;
        const auto now = std::chrono::steady_clock::now();
        if (s.initialized && now - last_try >= std::chrono::duration<float>(psycoop::kScriptMovieTickSec)) {
            last_try = now;
            psycoop::with_room_to_run([&] {
                const std::unique_lock<std::mutex> lock(s.mutex, std::try_to_lock);
                if (!lock.owns_lock()) return;
                const float dt = psycoop::seconds_between(s.last_net_tick, now);
                if (dt < psycoop::kScriptMovieTickSec) return;   // the network's own thread just did it
                s.last_frame = s.last_net_tick = now;
                s.net.tick_without_game(dt);
            });
        }
        if (real_swap) real_swap();
        return;
    }
    struct InFrame {
        InFrame() { in_frame = true; }
        ~InFrame() { in_frame = false; }
    } const in_this_frame;
    std::unique_lock<std::mutex> lock(s.mutex);
    if (!s.initialized) {
        s.initialized = true;
        psycoop::init_from_config();
        psycoop::start_net_thread(s);
    }

    const auto now = std::chrono::steady_clock::now();
    const float dt = psycoop::seconds_between(s.last_frame, now);
    // Shorter than dt if the thread filled in. A round's clock stands still while the host's game draws nothing.
    const float net_dt = psycoop::seconds_between(s.last_net_tick, now);
    s.last_frame = now;
    s.last_net_tick = now;

    s.adapter.begin_frame();
    s.power.tick(s.adapter, dt, psycoop::is_linux_ingame_menu_open, [&s] {
        psycoop::write_linux_log("[multiplayer] Started from single player");
        psycoop::start_linux_multiplayer(s, psycoop::config_for_later_start(psycoop::load_game_config(psycoop::resolve_linux_ini_path())));
    }, [&s] {
        psycoop::write_linux_log("[multiplayer] Stopping, back to single player");
        psycoop::stop_linux_multiplayer(s);
    });
    if (!s.power.on()) {
        if (s.power.off()) psycoop::g_autosave_guard.let_go();
        psycoop::set_linux_mp_no_save(psycoop::g_autosave_guard.kept());
        lock.unlock();
        if (real_swap) real_swap();
        return;
    }

    const bool mp_session_live = (s.net.role() != psycoop::NetworkRole::Disconnected);
    psycoop::log_tag().set(s.net.role());
    psycoop::g_mp_active.store(mp_session_live || s.brain_menu.enabled(), std::memory_order_relaxed);
    psycoop::g_autosave_guard.tick(mp_session_live, [&s] { return s.adapter.get_current_level_code(); });
    psycoop::set_linux_mp_no_save(psycoop::g_autosave_guard.kept());
    if (psycoop::save_message_due(now)) psycoop::g_hud().push_message(psycoop::kSaveOffMessage);
    psycoop::set_linux_mp_no_pause_menu(mp_session_live);
    const bool native_menu_open = mp_session_live && s.adapter.is_lua_ready() && psycoop::is_linux_ingame_menu_open() &&
                                  s.adapter.get_current_level_code() != "STMU"; // the brain is a menu of its own
    if (native_menu_open && !s.was_native_menu_open) {
        s.menu_sound_resume_ticks = 3;
    }
    if (s.menu_sound_resume_ticks > 0) {
        --s.menu_sound_resume_ticks;
        if (native_menu_open && s.adapter.is_lua_ready()) {
            // Keep world audio live instead of muting when opening the pause/journal menu in multiplayer
            s.adapter.execute_game_lua("if SoundResumeAll then SoundResumeAll() end; if SoundResumeNonMenu then SoundResumeNonMenu() end");
        }
    }
    s.was_native_menu_open = native_menu_open;

    psycoop::sync_linux_user_profile(s);
    s.net.tick(s.adapter, net_dt);
    s.gamemode.tick(s.net, net_dt, &s.adapter);
    s.console.tick(net_dt, s.net, s.gamemode, s.adapter);
    take_discord_join(s, psycoop::write_linux_log);
    if (s.discord.due(dt)) {
        s.discord.update(s.net, s.gamemode, s.adapter.is_lua_ready() ? s.adapter.get_current_level_code() : std::string());
    }
    s.mods.tick(s.net, s.adapter, dt);

    using SdlGetKeyStateFn = std::uint8_t* (*)(int*);
    static SdlGetKeyStateFn sdl_key_state = reinterpret_cast<SdlGetKeyStateFn>(dlsym(RTLD_DEFAULT, "SDL_GetKeyState"));
    bool show_roster = s.hotkeys.roster_pinned;
    psycoop::ChatOverlayState chat_state{};
    psycoop::QuickMenuOverlayState menu_state{};
    if (sdl_key_state) {
        int numkeys = 0;
        const std::uint8_t* keys = sdl_key_state(&numkeys);
        const float ui_dt = std::min(dt, 0.1f);
        if (native_menu_open) {
            psycoop::OverlayKeySnapshot empty_snap{};
            empty_snap.focused = false;
            empty_snap.game_menu = true;
            s.overlay.tick(empty_snap, ui_dt, s.net, s.gamemode, s.adapter, chat_state, menu_state, &s.mods);
            s.brain_menu.tick(empty_snap, ui_dt, s.net, s.adapter, chat_state, menu_state);
            s.hotkeys.process(false, false, false, false, false,
                              s.net, s.adapter, false, &s.gamemode,
                              false, ui_dt, false, false, false);
            show_roster = false;
        } else if (keys && numkeys > 308) {
            psycoop::OverlayKeySnapshot snap{};
            snap.focused   = psycoop::overlay_mouse().app_focused();
            snap.f2        = keys[283] != 0;
            snap.f3        = keys[284] != 0;
            snap.slash     = keys[47] != 0;
            snap.enter     = (keys[13] != 0) || (keys[271] != 0);
            snap.escape    = keys[27] != 0;
            snap.backspace = keys[8] != 0;
            snap.tab       = keys[9] != 0;
            snap.up        = keys[273] != 0;
            snap.down      = keys[274] != 0;
            snap.right     = keys[275] != 0;
            snap.left      = keys[276] != 0;
            snap.shift     = (keys[303] != 0) || (keys[304] != 0);
            snap.alt       = (keys[307] != 0) || (keys[308] != 0);
            snap.space     = keys[32] != 0;
            snap.minus     = keys[45] != 0;
            snap.period    = keys[46] != 0;
            snap.comma     = keys[44] != 0;
            snap.quote     = keys[39] != 0;
            snap.semicolon = keys[59] != 0;
            for (std::size_t i = 0; i < 26; ++i) snap.letters[i] = keys[97 + i] != 0;
            for (std::size_t i = 0; i < 10; ++i) snap.digits[i] = keys[48 + i] != 0;
            snap.mouse = psycoop::overlay_mouse().take();
            snap.pad = psycoop::read_linux_pads();
            s.overlay.tick(snap, ui_dt, s.net, s.gamemode, s.adapter, chat_state, menu_state, &s.mods);
            s.brain_menu.tick(snap, ui_dt, s.net, s.adapter, chat_state, menu_state);

            if (!s.overlay.locks_controls()) {
                // SDL1 keycodes: F4=285, F5=286, F6=287, F7=288, F8=289, F9=290, F10=291, F11=292, F12=293 (leave Tab free for native Stats)
                show_roster = s.hotkeys.process(
                    keys[287] != 0, keys[288] != 0, keys[289] != 0, keys[290] != 0, false,
                    s.net, s.adapter, keys[291] != 0, &s.gamemode,
                    keys[293] != 0, ui_dt,
                    keys[285] != 0, keys[286] != 0, keys[292] != 0);
            } else {
                s.hotkeys.process(false, false, false, false, false,
                                  s.net, s.adapter, false, &s.gamemode,
                                  false, ui_dt, false, false, false);
                show_roster = false;
            }
        }
    }
    psycoop::overlay_mouse().set_capturing(s.overlay.hides_game_keys() || s.brain_menu.hides_game_keys());
    psycoop::tick_gamemode_effects(s.net, s.gamemode, s.adapter, s.gamemode_fx, s.overlay.locks_controls() || native_menu_open,
                                   s.brain_menu.first_person());
    psycoop::ModeHudPanel panel = psycoop::build_mode_hud_panel(s.net, s.gamemode);
    if (s.hotkeys.leave_confirm_sec > 0.0f) {
        panel.visible = true;
        panel.accent = psycoop::ModeHudAccent::Red;
        panel.center_alert = "PRESS F12 AGAIN TO LEAVE MULTIPLAYER -> MAIN MENU";
    }
    // The game's journal and pause menu fill the screen, so the HUD makes way for them.
    if (native_menu_open && s.hotkeys.leave_confirm_sec <= 0.0f) panel = psycoop::ModeHudPanel{};
    psycoop::g_hud().set_status_line(native_menu_open ? std::string() : psycoop::build_coop_status_line(s.net, s.gamemode));
    psycoop::g_hud().set_mode_panel(panel);
    psycoop::g_hud().set_roster_lines(psycoop::build_coop_roster_lines(s.net, s.gamemode), show_roster);
    psycoop::g_hud().set_chat_overlay(chat_state);
    psycoop::g_hud().set_quick_menu(menu_state);
    psycoop::g_hud().set_ui_scale(s.brain_menu.ui_scale());
    psycoop::g_hud().render_if_available();
    if (const std::string diag = psycoop::g_hud().take_first_render_diagnostic(); !diag.empty()) {
        psycoop::write_linux_log(diag);
    }

    lock.unlock(); // the real one can wait for as long as the window is hidden
    if (real_swap) {
        real_swap();
    }
}

__attribute__((constructor))
static void psycoop_linux_on_load() {
    if (!psycoop::is_psychonauts_linux_exe()) {
        return;
    }
    const psycoop::CoopConfig cfg = psycoop::load_game_config(psycoop::resolve_linux_ini_path());
    const bool mp_active = !psycoop::starts_asleep() && (psycoop::is_session_mode(cfg) || psycoop::is_menu_mode(cfg));
    psycoop::g_mp_active.store(mp_active, std::memory_order_relaxed);
    psycoop::set_linux_movie_rules(cfg);
    // Skip C++ EMainPage::RenderMenu() opening Double Fine logo (dflogo.bik) BEFORE main() runs.
    if (mp_active && cfg.skip_intro &&
        psycoop::linux_syms().resolved_from_elf && psycoop::linux_syms().main_page_seen_logos != 0) {
        *reinterpret_cast<volatile std::uint8_t*>(psycoop::linux_syms().main_page_seen_logos) = 1;
    }
}

static bool psycoop_in_game() {
    static const bool in_game = psycoop::is_psychonauts_linux_exe();
    return in_game;
}

// The game reads the mouse through SDL 1.2. These see its events first, for the emote wheel.
extern "C" int SDL_PollEvent(void* event) {
    using PollFn = int (*)(void*);
    static PollFn real_poll = reinterpret_cast<PollFn>(dlsym(RTLD_NEXT, "SDL_PollEvent"));
    if (!real_poll) return 0;
    int found = real_poll(event);
    if (!psycoop_in_game()) return found;
    while (found && event &&
           (psycoop::filter_sdl12_event(psycoop::overlay_mouse(), static_cast<const std::uint8_t*>(event)) ||
            psycoop::filter_sdl12_pad_event(psycoop::overlay_mouse().capturing(), static_cast<const std::uint8_t*>(event),
                                            psycoop::overlay_mouse().looking()) ||
            psycoop::hide_stick_event(static_cast<const std::uint8_t*>(event)))) {
        found = real_poll(event);
    }
    return found;
}

extern "C" std::uint8_t SDL_GetRelativeMouseState(int* x, int* y) {
    using RelativeFn = std::uint8_t (*)(int*, int*);
    static RelativeFn real_relative = reinterpret_cast<RelativeFn>(dlsym(RTLD_NEXT, "SDL_GetRelativeMouseState"));
    int dx = 0;
    int dy = 0;
    const std::uint8_t buttons = real_relative ? real_relative(&dx, &dy) : 0;
    const bool hide = psycoop_in_game() && psycoop::overlay_mouse().capturing();
    const bool look = psycoop_in_game() && psycoop::overlay_mouse().looking();
    if (look) psycoop::overlay_mouse().note_relative();
    if (hide || look) psycoop::overlay_mouse().move(dx, dy);
    if (x) *x = hide || look ? 0 : dx;
    if (y) *y = hide || look ? 0 : dy;
    return hide ? 0 : look ? static_cast<std::uint8_t>(buttons & ~1u) : buttons;
}

// Controllers: remember the ones the game opens, and hide new presses from it while a panel is open.
extern "C" void* SDL_JoystickOpen(int index) {
    using OpenFn = void* (*)(int);
    static OpenFn real_open_pad = reinterpret_cast<OpenFn>(dlsym(RTLD_NEXT, "SDL_JoystickOpen"));
    void* joystick = real_open_pad ? real_open_pad(index) : nullptr;
    if (joystick && psycoop_in_game() && !psycoop::find_linux_pad(joystick)) {
        for (auto& pad : psycoop::linux_pads()) {
            if (pad.joystick) continue;
            pad = psycoop::LinuxPad{};
            pad.joystick = joystick;
            break;
        }
    }
    return joystick;
}

extern "C" void SDL_JoystickClose(void* joystick) {
    using CloseFn = void (*)(void*);
    static CloseFn real_close_pad = reinterpret_cast<CloseFn>(dlsym(RTLD_NEXT, "SDL_JoystickClose"));
    if (auto* pad = psycoop::find_linux_pad(joystick)) pad->joystick = nullptr;
    if (real_close_pad) real_close_pad(joystick);
}

extern "C" std::uint8_t SDL_JoystickGetButton(void* joystick, int button) {
    const std::uint8_t down = psycoop::real_joy_button(joystick, button);
    auto* pad = psycoop::find_linux_pad(joystick);
    if (!pad || button < 0 || button >= 32) return down;
    const bool shortcut = (button == 9 || button == 10) && psycoop::both_sticks_in(joystick);
    return pad->buttons.apply_one(shortcut || psycoop::overlay_mouse().capturing(), static_cast<unsigned>(button), down != 0) ? 1 : 0;
}

extern "C" std::int16_t SDL_JoystickGetAxis(void* joystick, int axis) {
    const std::int16_t value = psycoop::real_joy_axis(joystick, axis);
    auto* pad = psycoop::find_linux_pad(joystick);
    if (!pad || axis < 0) return value;
    if (psycoop::overlay_mouse().looking() && psycoop::linux_look_axis(axis)) return psycoop::linux_axis_at_rest(axis);
    return pad->axes.apply(psycoop::overlay_mouse().capturing(), static_cast<std::size_t>(axis), value);
}

extern "C" std::uint8_t SDL_JoystickGetHat(void* joystick, int hat) {
    const std::uint8_t value = psycoop::real_joy_hat(joystick, hat);
    auto* pad = psycoop::find_linux_pad(joystick);
    if (!pad || hat < 0 || hat >= static_cast<int>(pad->hats.size())) return value;
    return pad->hats[static_cast<std::size_t>(hat)].apply_hat(psycoop::overlay_mouse().capturing(), value);
}

// The rest of the functions that could change the autosave. open is below.
#define PSYSAVES_IS_SAVE(path) psycoop::keep_autosave(path)
#define PSYSAVES_OWN_OPEN
#include "../../brain-tumbler/native/shared/psysaves.h"

extern "C" int access(const char* pathname, int mode) noexcept {
    using AccessFn = int (*)(const char*, int);
    static AccessFn real_access = reinterpret_cast<AccessFn>(dlsym(RTLD_NEXT, "access"));
    if (psycoop::should_skip_bink_video(
            pathname,
            psycoop::g_mp_active.load(std::memory_order_relaxed),
            psycoop::g_skip_intro.load(std::memory_order_relaxed),
            psycoop::g_keep_cutscenes.load(std::memory_order_relaxed),
            psycoop::g_show_story_intro.load(std::memory_order_relaxed))) {
        errno = ENOENT;
        return -1;
    }
    return real_access ? real_access(pathname, mode) : -1;
}

extern "C" int open(const char* pathname, int flags, ...) {
    using OpenFn = int (*)(const char*, int, ...);
    static OpenFn real_open = reinterpret_cast<OpenFn>(dlsym(RTLD_NEXT, "open"));
    if (psycoop::should_skip_bink_video(
            pathname,
            psycoop::g_mp_active.load(std::memory_order_relaxed),
            psycoop::g_skip_intro.load(std::memory_order_relaxed),
            psycoop::g_keep_cutscenes.load(std::memory_order_relaxed),
            psycoop::g_show_story_intro.load(std::memory_order_relaxed))) {
        errno = ENOENT;
        return -1;
    }
    if (!real_open) {
        errno = ENOSYS;
        return -1;
    }
    if (psysaves_flags_write(flags) && psysaves_is_save(pathname)) {
        if (psysaves_refused(pathname)) return -1;
        // O_EXCL would refuse /dev/null, which already exists.
        return real_open("/dev/null", flags & ~(O_CREAT | O_EXCL | O_TRUNC));
    }
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        const mode_t mode = static_cast<mode_t>(va_arg(ap, int));
        va_end(ap);
        return real_open(pathname, flags, mode);
    }
    return real_open(pathname, flags);
}

__attribute__((destructor))
static void psycoop_linux_on_unload() {
    if (!psycoop::is_psychonauts_linux_exe()) {
        return;
    }
    auto& s = psycoop::linux_rt();
    if (s.initialized) {
        psycoop::stop_net_thread(s);
        psycoop::set_linux_mp_no_pause_menu(false);
        psycoop::set_linux_mp_no_save(false);
        s.net.stop();
        s.adapter.shutdown();
    }
}

#endif // __linux__
