#ifdef __APPLE__

#include "adapter/engine_adapter.h"
#include "adapter/game_menu_probe.h"
#include "adapter/lua_bridge_script.h"
#include "adapter/save_block.h"
#include "adapter/sdl2_pads.h"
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

#include <CoreFoundation/CoreFoundation.h>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <fstream>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <mach/mach.h>
#include <mach/vm_map.h>
#include <mutex>
#include <objc/message.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <sstream>
#include <string>
#include <type_traits>
#include <unistd.h>
#include <utility>

namespace psycoop {

namespace {

struct EScriptVM;
struct lua_State;

// Verified unstripped Mach-O x86_64 addresses from GOG macOS psychonauts_enUS_gog_3_46977.pkg
namespace gog_macos_addr {
constexpr std::uintptr_t kGameAppSingleton  = 0x1006bf068ULL; // GameApp* global singleton (used by Lua_GetCurrentLevelName)
constexpr std::uintptr_t kGetScriptVM       = 0x1001964a0ULL; // __ZN7GameApp11GetScriptVMEv
constexpr std::uintptr_t kScriptVMSingleton = 0x1006c0210ULL; // __ZN9EScriptVM12m_spScriptVME
constexpr std::uintptr_t kGetGlobalState    = 0x1001964c0ULL; // __ZN9EScriptVM14GetGlobalStateEv
constexpr std::uintptr_t kInCutscene        = 0x10049d470ULL; // __ZN9EScriptVM10InCutsceneEv

// Double Fine modified Lua 4.0 C API (lua_Number = float)
constexpr std::uintptr_t kLuaDoString       = 0x100088890ULL;
constexpr std::uintptr_t kLuaGetGlobal      = 0x100083250ULL;
constexpr std::uintptr_t kLuaGetTop         = 0x100082500ULL;
constexpr std::uintptr_t kLuaSetTop         = 0x100082530ULL;
constexpr std::uintptr_t kLuaToNumber       = 0x100082af0ULL;
constexpr std::uintptr_t kLuaToString       = 0x100082c00ULL;
constexpr std::uintptr_t kLuaType           = 0x100082700ULL;
} // namespace gog_macos_addr

struct GameApp;
using GetScriptVMFn    = EScriptVM* (*)(GameApp*);
using GetPrefsFn       = std::uint8_t* (*)(GameApp*);
using GetGlobalStateFn = lua_State* (*)(EScriptVM*);
using InCutsceneFn     = bool (*)(EScriptVM*);
using LuaDoStringFn    = int (*)(lua_State*, const char*);
using LuaGetGlobalFn   = void (*)(lua_State*, const char*);
using LuaGetTopFn      = int (*)(lua_State*);
using LuaSetTopFn      = void (*)(lua_State*, int);
using LuaToNumberFn    = float (*)(lua_State*, int);
using LuaToStringFn    = const char* (*)(lua_State*, int);
using LuaTypeFn        = int (*)(lua_State*, int);

// Lua 4.0 type constants: LUA_TUSERDATA=0, LUA_TNIL=1, LUA_TNUMBER=2, LUA_TSTRING=3, LUA_TTABLE=4, LUA_TFUNCTION=5
constexpr int kLuaTNumber = 2;
constexpr int kLuaTString = 3;

GlHudOverlay& g_hud() {
    static auto* instance = new GlHudOverlay();
    return *instance;
}

std::string& g_log_role() {
    static auto* instance = new std::string("standby");
    return *instance;
}

static std::atomic<bool> g_mp_active{false};
static AutosaveGuard g_autosave_guard;
static std::atomic<bool> g_skip_intro{false};
static std::atomic<bool> g_keep_cutscenes{true};
static std::atomic<bool> g_show_story_intro{false};

// Libraries that were put into the game can come before it in dyld's list, so the game isn't always image 0.
std::uint32_t main_image_index() {
    static const std::uint32_t index = [] {
        for (std::uint32_t i = 0; i < _dyld_image_count(); ++i) {
            const auto* mh = _dyld_get_image_header(i);
            if (mh && mh->filetype == MH_EXECUTE) return i;
        }
        return std::uint32_t{0};
    }();
    return index;
}

void* find_main_macho_symbol(const char* sym_name) {
    const auto* mh = reinterpret_cast<const mach_header_64*>(_dyld_get_image_header(main_image_index()));
    if (!mh || mh->magic != MH_MAGIC_64 || !sym_name) {
        return nullptr;
    }
    const std::intptr_t slide = _dyld_get_image_vmaddr_slide(main_image_index());
    const symtab_command* symtab = nullptr;
    const segment_command_64* linkedit = nullptr;
    const auto* cmd = reinterpret_cast<const load_command*>(mh + 1);
    for (std::uint32_t i = 0; i < mh->ncmds; ++i) {
        if (cmd->cmd == LC_SYMTAB) {
            symtab = reinterpret_cast<const symtab_command*>(cmd);
        } else if (cmd->cmd == LC_SEGMENT_64) {
            const auto* seg = reinterpret_cast<const segment_command_64*>(cmd);
            if (std::strcmp(seg->segname, "__LINKEDIT") == 0) {
                linkedit = seg;
            }
        }
        cmd = reinterpret_cast<const load_command*>(reinterpret_cast<const std::uint8_t*>(cmd) + cmd->cmdsize);
    }
    if (!symtab || !linkedit || symtab->nsyms == 0 || symtab->strsize == 0) {
        return nullptr;
    }
    const std::uintptr_t linkedit_base = static_cast<std::uintptr_t>(
        static_cast<std::intptr_t>(linkedit->vmaddr) - static_cast<std::intptr_t>(linkedit->fileoff) + slide);
    const auto* syms = reinterpret_cast<const nlist_64*>(linkedit_base + symtab->symoff);
    const char* strtab = reinterpret_cast<const char*>(linkedit_base + symtab->stroff);
    for (std::uint32_t i = 0; i < symtab->nsyms; ++i) {
        if ((syms[i].n_type & N_STAB) != 0) continue;
        if ((syms[i].n_type & N_TYPE) != N_SECT) continue;
        const std::uint32_t strx = syms[i].n_un.n_strx;
        if (strx == 0 || strx >= symtab->strsize) continue;
        if (std::strcmp(strtab + strx, sym_name) == 0) {
            return reinterpret_cast<void*>(static_cast<std::uintptr_t>(
                static_cast<std::intptr_t>(syms[i].n_value) + slide));
        }
    }
    return nullptr;
}

void init_macos_log_files(const std::string& role) {
    g_log_role() = (role == "host" || role == "client") ? role : "standby";
    if (const char* home = std::getenv("HOME")) {
        const std::string dir = std::string(home) + "/Library/Logs/";
        {
            std::ofstream clear_role(dir + "brain-tumbler-" + g_log_role() + ".log", std::ios::trunc);
        }
        std::ofstream combined(dir + "brain-tumbler.log", std::ios::app);
        if (combined.is_open()) {
            combined << "\n--- multiplayer session (" << g_log_role() << ") " << log_time(std::time(nullptr), "%Y-%m-%d %H:%M") << LogNames::kMark << " ---\n";
        }
    }
}

void write_log_line(const std::string& msg) {
    const std::string clean = log_names().clean(msg);
    std::fprintf(stderr, "%s\n", clean.c_str());   // the starter keeps this in a file too
    if (const char* home = std::getenv("HOME")) {
        const std::string dir = std::string(home) + "/Library/Logs/";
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

std::string escape_lua_single_quoted(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '\\' || c == '\'') out.push_back('\\');
        if (c == '\n' || c == '\r') out.push_back(' ');
        else out.push_back(c);
    }
    return out;
}

template <typename T>
T resolve_main_symbol(const char* sym_name, std::uintptr_t unslid_addr) {
    if (void* p = dlsym(RTLD_MAIN_ONLY, sym_name)) {
        write_log_line(std::string("[multiplayer] Resolved ") + sym_name + " via dlsym");
        return reinterpret_cast<T>(p);
    }
    const std::string macho_sym = std::string("_") + sym_name;
    if (void* p = find_main_macho_symbol(macho_sym.c_str())) {
        write_log_line(std::string("[multiplayer] Resolved ") + sym_name + " via Mach-O symtab");
        return reinterpret_cast<T>(p);
    }
    const std::intptr_t slide = _dyld_get_image_vmaddr_slide(main_image_index());
    const auto addr = static_cast<std::uintptr_t>(static_cast<std::intptr_t>(unslid_addr) + slide);
    char buf[160];
    std::snprintf(buf, sizeof(buf), "[multiplayer] Resolved %s via slide (slide=0x%llx addr=0x%llx)",
                  sym_name, static_cast<unsigned long long>(slide), static_cast<unsigned long long>(addr));
    write_log_line(buf);
    return reinterpret_cast<T>(addr);
}

struct MacSymbols {
    GameApp** game_app_slot = nullptr;
    GetScriptVMFn get_script_vm = nullptr;
    GetPrefsFn get_prefs = nullptr;
    EScriptVM** script_vm_slot = nullptr;
    GetGlobalStateFn get_global_state = nullptr;
    InCutsceneFn in_cutscene = nullptr;
    LuaDoStringFn lua_dostring = nullptr;
    LuaGetGlobalFn lua_getglobal = nullptr;
    LuaGetTopFn lua_gettop = nullptr;
    LuaSetTopFn lua_settop = nullptr;
    LuaToNumberFn lua_tonumber = nullptr;
    LuaToStringFn lua_tostring = nullptr;
    LuaTypeFn lua_type = nullptr;

    std::uintptr_t is_debug_menu_active = 0;
    std::uintptr_t can_save_in_slot = 0;
    bool (*is_game_menu_active)(void*) = nullptr; // EUIMenu::IsInGameMenuActive
    std::uint32_t game_menu_offset = 0;           // where GameApp keeps the EUIMenu, 0 if not found

    void resolve() {
        // Mach-O symtab stores C++ symbols with two leading underscores (__ZN9...),
        // and dlsym() prepends one underscore, so pass a single leading underscore here.
        game_app_slot    = resolve_main_symbol<GameApp**>("gGameApp", gog_macos_addr::kGameAppSingleton);
        get_script_vm    = resolve_main_symbol<GetScriptVMFn>("_ZN7GameApp11GetScriptVMEv", gog_macos_addr::kGetScriptVM);
        get_prefs        = reinterpret_cast<GetPrefsFn>(find_main_macho_symbol("__ZN7GameApp8GetPrefsEv"));
        script_vm_slot   = resolve_main_symbol<EScriptVM**>("_ZN9EScriptVM12m_spScriptVME", gog_macos_addr::kScriptVMSingleton);
        get_global_state = resolve_main_symbol<GetGlobalStateFn>("_ZN9EScriptVM14GetGlobalStateEv", gog_macos_addr::kGetGlobalState);
        in_cutscene      = resolve_main_symbol<InCutsceneFn>("_ZN9EScriptVM10InCutsceneEv", gog_macos_addr::kInCutscene);
        lua_dostring     = resolve_main_symbol<LuaDoStringFn>("lua_dostring", gog_macos_addr::kLuaDoString);
        lua_getglobal    = resolve_main_symbol<LuaGetGlobalFn>("lua_getglobal", gog_macos_addr::kLuaGetGlobal);
        lua_gettop       = resolve_main_symbol<LuaGetTopFn>("lua_gettop", gog_macos_addr::kLuaGetTop);
        lua_settop       = resolve_main_symbol<LuaSetTopFn>("lua_settop", gog_macos_addr::kLuaSetTop);
        lua_tonumber     = resolve_main_symbol<LuaToNumberFn>("lua_tonumber", gog_macos_addr::kLuaToNumber);
        lua_tostring     = resolve_main_symbol<LuaToStringFn>("lua_tostring", gog_macos_addr::kLuaToString);
        lua_type         = resolve_main_symbol<LuaTypeFn>("lua_type", gog_macos_addr::kLuaType);
        if (void* p = find_main_macho_symbol("__ZN11EInGamePage17IsDebugMenuActiveEv")) {
            is_debug_menu_active = reinterpret_cast<std::uintptr_t>(p);
        } else if (void* p2 = dlsym(RTLD_MAIN_ONLY, "_ZN11EInGamePage17IsDebugMenuActiveEv")) {
            is_debug_menu_active = reinterpret_cast<std::uintptr_t>(p2);
        }
        can_save_in_slot = reinterpret_cast<std::uintptr_t>(find_main_macho_symbol("__ZN13ELoadSaveGame17CanSaveGameInSlotEiPKcb"));
        if (void* p = find_main_macho_symbol("__ZN7EUIMenu18IsInGameMenuActiveEv")) {
            is_game_menu_active = reinterpret_cast<bool (*)(void*)>(p);
            unsigned long size = 0;
            const auto* mh = reinterpret_cast<const mach_header_64*>(_dyld_get_image_header(main_image_index()));
            const auto* text = getsectiondata(mh, "__TEXT", "__text", &size);
            if (text) game_menu_offset = find_macos_game_menu_offset(text, reinterpret_cast<std::uintptr_t>(text), size,
                                                                     reinterpret_cast<std::uintptr_t>(p));
        }
        write_log_line(game_menu_offset ? "[multiplayer] Found the game's pause menu state"
                                        : "[multiplayer] WARN: the game's pause menu wasn't found; panels won't make way for it");
    }
};

static void set_macos_mp_no_pause_menu(bool enable, std::uintptr_t fn_addr) {
    static bool s_hook_ready = false;
    static bool s_hook_failed = false;
    static bool s_patched = false;
    static std::uint8_t* s_fn = nullptr;
    static std::uint8_t s_orig_bytes[6] = {};
    if (s_hook_failed) return;

    if (!s_hook_ready) {
        if (fn_addr == 0) {
            s_hook_failed = true;
            return;
        }
        auto* fn = reinterpret_cast<std::uint8_t*>(fn_addr);
        // Verify valid x86_64 prologue (push rbp; mov rbp, rsp OR mov reg, [rdi+disp])
        const bool fp_prologue = (fn[0] == 0x55 && fn[1] == 0x48 && fn[2] == 0x89 && fn[3] == 0xE5);
        const bool leaf_prologue = (fn[0] == 0x48 && fn[1] == 0x8B && (fn[2] == 0x87 || fn[2] == 0x8F || fn[2] == 0x47 || fn[2] == 0x4F));
        if (!fp_prologue && !leaf_prologue) {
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
    const vm_address_t page_start = static_cast<vm_address_t>(
        reinterpret_cast<std::uintptr_t>(s_fn) & ~static_cast<std::uintptr_t>(page_sz - 1));
    const std::size_t off_in_page = static_cast<std::size_t>(reinterpret_cast<std::uintptr_t>(s_fn) - static_cast<std::uintptr_t>(page_start));
    const vm_size_t span = (off_in_page + sizeof(s_orig_bytes) > static_cast<std::size_t>(page_sz))
                               ? static_cast<vm_size_t>(page_sz) * 2
                               : static_cast<vm_size_t>(page_sz);
    if (vm_protect(mach_task_self(), page_start, span, FALSE,
                   VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY) != KERN_SUCCESS) {
        s_hook_failed = true;
        return;
    }
    static constexpr std::uint8_t kReturnTrue[6] = {0xB8, 0x01, 0x00, 0x00, 0x00, 0xC3}; // mov eax, 1; ret
    std::memcpy(s_fn, enable ? kReturnTrue : s_orig_bytes, sizeof(s_orig_bytes));
    __builtin___clear_cache(reinterpret_cast<char*>(s_fn), reinterpret_cast<char*>(s_fn + sizeof(s_orig_bytes)));
    vm_protect(mach_task_self(), page_start, span, FALSE, VM_PROT_READ | VM_PROT_EXECUTE);
    s_patched = enable;
}

static bool write_macos_code(std::uint8_t* at, const std::uint8_t* bytes, std::size_t size) {
    const long page = ::sysconf(_SC_PAGESIZE);
    if (page <= 0) return false;
    const auto start = static_cast<vm_address_t>(reinterpret_cast<std::uintptr_t>(at) & ~static_cast<std::uintptr_t>(page - 1));
    const auto span = static_cast<vm_size_t>(reinterpret_cast<std::uintptr_t>(at) + size - start);
    if (vm_protect(mach_task_self(), start, span, FALSE, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY) != KERN_SUCCESS) return false;
    std::memcpy(at, bytes, size);
    __builtin___clear_cache(reinterpret_cast<char*>(at), reinterpret_cast<char*>(at + size));
    vm_protect(mach_task_self(), start, span, FALSE, VM_PROT_READ | VM_PROT_EXECUTE);
    return true;
}

static bool macos_can_save_in_slot(void*, int slot, const char*, bool) { return refuse_save(slot); }

static void set_macos_mp_no_save(bool enable, std::uintptr_t fn_addr) {
    static SaveBlock s_block;
    s_block.set(enable, reinterpret_cast<std::uint8_t*>(fn_addr), reinterpret_cast<const void*>(&macos_can_save_in_slot),
                write_macos_code);
    static bool s_said = false;
    if (enable && !s_block.blocked() && !s_said) {
        s_said = true;
        write_log_line(kSaveStillOnWarning);
    }
}

} // namespace

class MacOSDylibAdapter final : public EngineAdapter {
public:
    int get_input_binding(int action, int slot) const override {
        static const auto fn = reinterpret_cast<int (*)(int, int)>(find_main_macho_symbol("__Z10GetBindingii"));
        return fn ? fn(action, slot) : -1;
    }
    bool set_input_binding(int action, int input, int slot) override {
        static const auto fn = reinterpret_cast<bool (*)(int, int, int)>(find_main_macho_symbol("__Z10SetBindingiii"));
        return fn && fn(action, input, slot);
    }

    bool initialize() override {
        syms_.resolve();
        write_log_line("[multiplayer] Brain Tumbler v" BRAIN_TUMBLER_VERSION ", multiplayer v" MULTIPLAYER_VERSION);
        write_log_line("[multiplayer] MacOSDylibAdapter initialized (native 64-bit x86_64 Mach-O, main-queue timer)");
        return true;
    }

    void shutdown() override {
        write_log_line("[multiplayer] MacOSDylibAdapter shutting down");
    }

    GameApp* resolved_game_app() const {
        return (syms_.game_app_slot && *syms_.game_app_slot) ? *syms_.game_app_slot : nullptr;
    }

    bool is_lua_ready() const override {
        lua_State* L = active_lua_state();
        static bool s_logged_lua = false;
        if (L && !s_logged_lua) {
            s_logged_lua = true;
            write_log_line("[multiplayer] Lua VM is ready!");
        }
        return L != nullptr;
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
        static std::string s_last_logged_lvl = "__unset__";
        if (cached_level_ != s_last_logged_lvl) {
            s_last_logged_lvl = cached_level_;
            write_log_line("[multiplayer] Observed level='" + cached_level_ + "'");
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

        if (EScriptVM* vm = active_script_vm()) {
            state.in_cutscene = syms_.in_cutscene(vm);
        }
        return state;
    }

    bool ensure_remote_puppet(std::uint8_t global_index, CharacterId character) override {
        lua_State* L = active_lua_state();
        if (!L) return false;
        ensure_helpers(L);
        const auto& def = CharacterRegistry::find_by_id(character);
        const std::string cmd = format_ensure_puppet_lua(global_index, def);
        do_string(L, cmd.c_str());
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
        write_log_line("[multiplayer] Warping to level " + level_code);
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
        const std::string cmd = format_set_local_char_lua(def);
        do_string(L, cmd.c_str());
        return read_global_float(L, "__psycoop_local_char_applied") == 1.0f;
    }

    void write_hud_log(const std::string& message) override { write_log_line(message); }

    void show_hud_message(const std::string& message) override {
        write_log_line(message);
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
        if (!L || !syms_.lua_dostring) return {};
        ensure_helpers(L);
        do_string(L, "if __psycoop_scan_heights then __psycoop_scan_heights() end");
        return read_global_string(L, "__psycoop_highest_item");
    }

    std::string read_koth_map_spots() const override {
        lua_State* L = active_lua_state();
        if (!L) return {};
        ensure_helpers(L);
        std::string csv = read_global_string(L, "__psycoop_koth_spots_csv");
        if (csv.empty() && syms_.lua_dostring) {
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
        GameApp* app = resolved_game_app();
        std::uint8_t* prefs = app && preload_only_ != 0 ? syms_.get_prefs(app) : nullptr;
        if (prefs) prefs[0x10] = preload_only_;
        preload_only_ = 0;
    }

    bool execute_game_lua(const std::string& lua_chunk) override {
        lua_State* L = active_lua_state();
        if (!L) return false;
        ensure_helpers(L);
        return do_string(L, lua_chunk.c_str()) == 0;
    }

    // Whether the game's own pause menu or journal is open. False if this build's menu wasn't found.
    bool is_game_menu_open() const {
        if (!syms_.is_game_menu_active || !syms_.game_menu_offset || !syms_.game_app_slot || !*syms_.game_app_slot) return false;
        void* menu = *reinterpret_cast<void**>(reinterpret_cast<std::uint8_t*>(*syms_.game_app_slot) + syms_.game_menu_offset);
        return menu && syms_.is_game_menu_active(menu);
    }

    void set_no_save(bool enable) const {
        set_macos_mp_no_save(enable, syms_.can_save_in_slot);
    }

    void set_no_pause_menu(bool enable) const {
        set_macos_mp_no_pause_menu(enable, syms_.is_debug_menu_active);
    }

private:
    EScriptVM* active_script_vm() const {
        if (syms_.script_vm_slot && *syms_.script_vm_slot) {
            return *syms_.script_vm_slot;
        }
        if (syms_.game_app_slot && *syms_.game_app_slot && syms_.get_script_vm) {
            return syms_.get_script_vm(*syms_.game_app_slot);
        }
        return nullptr;
    }

    lua_State* active_lua_state() const {
        EScriptVM* vm = active_script_vm();
        if (!vm || !syms_.get_global_state) return nullptr;
        return syms_.get_global_state(vm);
    }

    int do_string(lua_State* L, const char* code) const {
        if (!syms_.lua_dostring) return -1;
        if (syms_.lua_gettop && syms_.lua_settop) {
            const int saved_top = syms_.lua_gettop(L);
            const int rc = syms_.lua_dostring(L, code);
            syms_.lua_settop(L, saved_top);
            return rc;
        }
        return syms_.lua_dostring(L, code);
    }

    void clear_preload_flag() const {
        if (syms_.game_app_slot && *syms_.game_app_slot && syms_.get_prefs) {
            std::uint8_t* prefs = syms_.get_prefs(*syms_.game_app_slot);
            if (prefs && prefs[0x10] != 0) {
                preload_only_ = prefs[0x10];
                prefs[0x10] = 0; // Allow loading cached cross-level character .plb/.jan from WorkResource/
            }
        }
    }

    void ensure_helpers(lua_State* L) const {
        if (g_mp_active.load(std::memory_order_relaxed) || dressed_up_ || loose_files_) clear_preload_flag();
        if (read_global_float(L, "__psycoop_helpers_loaded") != 1.0f) {
            for (const char* chunk : kSharedLuaHelperChunks) {
                do_string(L, chunk);
            }
            do_string(L, keep_cutscenes_ ? "__psycoop_keep_cutscenes = 1" : "__psycoop_keep_cutscenes = 0");
        }
    }

    float read_global_float(lua_State* L, const char* name) const {
        const int top = syms_.lua_gettop(L);
        syms_.lua_getglobal(L, name);
        float result = 0.0f;
        if (syms_.lua_type(L, -1) == kLuaTNumber) {
            result = syms_.lua_tonumber(L, -1);
        }
        syms_.lua_settop(L, top);
        return result;
    }

    std::string read_global_string(lua_State* L, const char* name) const {
        const int top = syms_.lua_gettop(L);
        syms_.lua_getglobal(L, name);
        std::string result;
        if (syms_.lua_type(L, -1) == kLuaTString) {
            const char* s = syms_.lua_tostring(L, -1);
            if (s) result = s;
        }
        syms_.lua_settop(L, top);
        return result;
    }

    MacSymbols syms_{};
    mutable std::uint8_t preload_only_ = 0; // what the game had, while it's changed
    bool loose_files_ = false; // our own files are wanted on the shared brain
    bool dressed_up_ = false; // the shared brain shows another character, whose files are cached ones
    bool keep_cutscenes_ = true;
    mutable bool polled_this_frame_ = false;
    mutable std::string cached_level_;
    std::array<std::string, kMaxPlayers> cached_names_{};
};

// Construct-on-first-use runtime container: eliminates C++ static initialization
// order fiasco between __attribute__((constructor)) psycoop_macos_on_load() and
// file-scope C++ constructors (__GLOBAL__sub_I_macos_dylib_adapter.cpp) in Mach-O
// __TEXT,__init_offsets (which previously left std::mutex zero-initialized -> EINVAL SIGABRT).
struct MacRuntimeState {
    MacOSDylibAdapter adapter;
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
    bool assets_cached = false;
    bool profile_loaded = false;
    bool gameplay_profile_reapplied = false;
    bool prev_esc_or_j = false;
    int menu_sound_resume_ticks = 0;
    LoadedProfileSettings profile_settings{};
    std::filesystem::path game_dir;
    std::string ini_path;
    dispatch_source_t tick_timer = nullptr;
    CFRunLoopTimerRef runloop_timer = nullptr;
    std::chrono::steady_clock::time_point last_frame{};
    std::atomic<std::int64_t> last_drawn_ms{0};  // flushBuffer can run off the main thread
    std::mutex tick_mutex;
    IMP orig_flush_buffer = nullptr;
};

static MacRuntimeState& rt() {
    static auto* instance = new MacRuntimeState();
    return *instance;
}

static void sync_macos_user_profile(MacRuntimeState& s) {
    if (!s.adapter.is_lua_ready()) {
        return;
    }
    using InitProfileFn  = void (*)(void*, bool);
    using SetMouseSensFn = void (*)(float);
    if (!s.profile_loaded) {
        s.profile_loaded = true;
        // Dynamically call ELoadSaveGame::initProfileInfo(true) if we can resolve its pointer safely
        bool native_init_called = false;
        auto* app = s.adapter.resolved_game_app();
        auto init_fn = reinterpret_cast<InitProfileFn>(find_main_macho_symbol("__ZN13ELoadSaveGame15initProfileInfoEb"));
        auto refresh_global = reinterpret_cast<const std::uint8_t*>(find_main_macho_symbol("__ZN7GameApp21RefreshGlobalSettingsEv"));
        if (app && init_fn && refresh_global) {
            // Scan prologue of GameApp::RefreshGlobalSettings() for "mov rax, [rdi + disp32]" (48 8b 87 XX XX XX XX)
            for (std::size_t i = 0; i < 64; ++i) {
                if (refresh_global[i] == 0x48 && refresh_global[i + 1] == 0x8B &&
                    (refresh_global[i + 2] == 0x87 || refresh_global[i + 2] == 0x80)) {
                    std::uint32_t disp = 0;
                    std::memcpy(&disp, refresh_global + i + 3, 4);
                    if (disp >= 0x4000u && disp <= 0x20000u) {
                        void* lsg = *reinterpret_cast<void**>(reinterpret_cast<std::uint8_t*>(app) + disp);
                        if (lsg) {
                            init_fn(lsg, true);
                            native_init_called = true;
                        }
                        break;
                    }
                }
            }
        }
        s.profile_settings = load_user_profile_settings(s.game_dir);
        if (s.profile_settings.should_apply()) {
            s.adapter.execute_game_lua(format_apply_profile_settings_lua(s.profile_settings));
            if (auto set_sens = reinterpret_cast<SetMouseSensFn>(find_main_macho_symbol("__Z28DFDInput_SetMouseSensitivityf"))) {
                set_sens(s.profile_settings.mouse_sensitivity);
            }
        }
        write_log_line("[multiplayer] Loaded user Psychonauts profile & launcher settings (native_init=" +
                       std::string(native_init_called ? "1" : "0") +
                       ", found_ini=" + (s.profile_settings.found_profile ? "1" : "0") +
                       ", invert_h=" + (s.profile_settings.invert_cam_horiz ? "1" : "0") +
                       ", invert_v=" + (s.profile_settings.invert_cam_vert ? "1" : "0") +
                       ", mouse_sens=" + std::to_string(s.profile_settings.mouse_sensitivity) + ")");
        return;
    }

    if (!s.gameplay_profile_reapplied && s.profile_settings.should_apply()) {
        const std::string lvl = s.adapter.get_current_level_code();
        if (!lvl.empty() && lvl != "STMU" && lvl != "MENU" && lvl != "INIT" && lvl != "ST00") {
            s.gameplay_profile_reapplied = true;
            s.adapter.execute_game_lua(format_apply_profile_settings_lua(s.profile_settings));
            if (auto set_sens = reinterpret_cast<SetMouseSensFn>(find_main_macho_symbol("__Z28DFDInput_SetMouseSensitivityf"))) {
                set_sens(s.profile_settings.mouse_sensitivity);
            }
        }
    }
}

static void set_macos_movie_rules(const CoopConfig& cfg) {
    g_skip_intro.store(cfg.skip_intro, std::memory_order_relaxed);
    g_keep_cutscenes.store(cfg.keep_cutscenes, std::memory_order_relaxed);
    g_show_story_intro.store(cfg.show_story_intro && (cfg.gamemode.empty() || cfg.gamemode == "coop"),
                             std::memory_order_relaxed);
}

static void prepare_macos_characters(MacRuntimeState& s) {
    if (!s.assets_cached) {
        s.assets_cached = true;
        const auto wr = find_work_resource_dir(s.game_dir);
        const auto cstats = ensure_character_assets_cached(wr);
        write_log_line("[multiplayer] WorkResource='" + wr.string() +
                       "' writable=" + (cstats.writable ? "1" : "0") +
                       " cached=" + (cstats.skipped_cached ? "1" : "0") +
                       " wrote=" + std::to_string(cstats.meshes_written) + "m/" +
                       std::to_string(cstats.textures_written) + "t/" +
                       std::to_string(cstats.anims_written) + "a");
    }
}

// When the game loads this library, and again each time the player goes back to multiplayer
static void start_macos_multiplayer(MacRuntimeState& s, const CoopConfig& cfg) {
    g_mp_active.store(is_session_mode(cfg) || is_menu_mode(cfg), std::memory_order_relaxed);
    set_macos_movie_rules(cfg);
    prepare_macos_characters(s);
    std::filesystem::path mods_dir;
    if (const char* env_mods = std::getenv("BRAIN_TUMBLER_MODS_DIR"); env_mods && env_mods[0] != '\0') {
        mods_dir = env_mods;
    } else if (const char* home = std::getenv("HOME"); home && home[0] != '\0') {
        mods_dir = std::filesystem::path(home) / "Library/Application Support/BrainTumblerMultiplayer/mods";
    }
    start_multiplayer(s, cfg, mods_dir, write_log_line,
                      [](const std::string& line) {
                          write_log_line(line);
                          g_hud().push_message(line);
                      },
                      set_macos_movie_rules);
}

static void stop_macos_multiplayer(MacRuntimeState& s) {
    stop_multiplayer(s, g_hud());
    s.adapter.set_no_pause_menu(false);
    g_mp_active.store(false, std::memory_order_relaxed);
    s.menu_sound_resume_ticks = 0;
    s.prev_esc_or_j = false;
}

static void tick_from_macos_loop() {
    if (!pthread_main_np()) {
        dispatch_async(dispatch_get_main_queue(), ^{
            tick_from_macos_loop();
        });
        return;
    }
    auto& s = rt();
    // The opening movie plays inside our tick and draws its own frames, and timers can run too. This
    // thread already holds the lock.
    static bool in_tick = false;
    if (in_tick) {
        const auto movie_now = std::chrono::steady_clock::now();
        const float movie_dt = std::chrono::duration<float>(movie_now - s.last_frame).count();
        if (s.net.playing_movie() && movie_dt >= 0.005f) {
            s.last_frame = movie_now;
            s.net.tick_without_game(movie_dt);
        }
        return;
    }
    std::lock_guard<std::mutex> lock(s.tick_mutex);
    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float>(now - s.last_frame).count();
    s.last_frame = now;
    struct InTick {
        InTick() { in_tick = true; }
        ~InTick() { in_tick = false; }
    } const in_this_tick;
    static bool s_logged_first_tick = false;
    if (!s_logged_first_tick) {
        s_logged_first_tick = true;
        write_log_line("[multiplayer] First main-thread tick running");
    }
    s.adapter.begin_frame();
    s.power.tick(s.adapter, dt, [&s] { return s.adapter.is_game_menu_open(); }, [&s] {
        write_log_line("[multiplayer] Started from single player");
        start_macos_multiplayer(s, config_for_later_start(load_game_config(s.ini_path)));
    }, [&s] {
        write_log_line("[multiplayer] Stopping, back to single player");
        stop_macos_multiplayer(s);
    });
    if (!s.power.on()) {
        if (s.power.off()) g_autosave_guard.let_go();
        s.adapter.set_no_save(g_autosave_guard.kept());
        return;
    }
    const bool mp_session_live = (s.net.role() != NetworkRole::Disconnected);
    log_tag().set(s.net.role());
    g_mp_active.store(mp_session_live || s.brain_menu.enabled(), std::memory_order_relaxed);
    g_autosave_guard.tick(mp_session_live, [&s] { return s.adapter.get_current_level_code(); });
    s.adapter.set_no_pause_menu(mp_session_live);
    s.adapter.set_no_save(g_autosave_guard.kept());
    if (save_message_due(now)) g_hud().push_message(kSaveOffMessage);
    if (s.menu_sound_resume_ticks > 0) {
        --s.menu_sound_resume_ticks;
        if (s.menu_sound_resume_ticks == 0 && mp_session_live && s.adapter.is_lua_ready()) {
            s.adapter.execute_game_lua("if SoundResumeAll then SoundResumeAll() end; if SoundResumeNonMenu then SoundResumeNonMenu() end");
        }
    }
    sync_macos_user_profile(s);
    s.net.tick(s.adapter, dt);
    s.gamemode.tick(s.net, dt, &s.adapter);
    s.console.tick(dt, s.net, s.gamemode, s.adapter);
    take_discord_join(s, write_log_line);
    if (s.discord.due(dt)) {
        s.discord.update(s.net, s.gamemode, s.adapter.is_lua_ready() ? s.adapter.get_current_level_code() : std::string());
    }
    s.mods.tick(s.net, s.adapter, dt);
    if (!s.orig_flush_buffer) {
        tick_gamemode_effects(s.net, s.gamemode, s.adapter, s.gamemode_fx, s.overlay.locks_controls(), s.brain_menu.first_person());
    }
}

static bool is_macos_app_active() {
    Class ns_app_cls = objc_getClass("NSApplication");
    if (!ns_app_cls) return true;
    using SharedAppFn = id (*)(Class, SEL);
    using IsActiveFn = signed char (*)(id, SEL);
    using KeyWindowFn = id (*)(id, SEL);
    id app = reinterpret_cast<SharedAppFn>(objc_msgSend)(ns_app_cls, sel_registerName("sharedApplication"));
    if (!app) return true;
    if (reinterpret_cast<IsActiveFn>(objc_msgSend)(app, sel_registerName("isActive")) != 0) return true;
    return reinterpret_cast<KeyWindowFn>(objc_msgSend)(app, sel_registerName("keyWindow")) != nullptr;
}

// Keeps controller presses from the game while a panel is open (sdl2_pads.h)
static void hide_macos_pads_from_game() {
    const auto* game = reinterpret_cast<const mach_header_64*>(_dyld_get_image_header(main_image_index()));
    const auto in_segment = [game](const char* name, const void* p) {
        unsigned long size = 0;
        const std::uint8_t* start = getsegmentdata(game, name, &size);
        const auto* at = static_cast<const std::uint8_t*>(p);
        return start && at >= start && at + sizeof(void*) <= start + size;
    };
    const int count = Sdl2PadHider::get().install(
        [](const char* name) { return find_main_macho_symbol((std::string("_") + name).c_str()); },
        [&](void** entry) {
            return reinterpret_cast<std::uintptr_t>(entry) % sizeof(void*) == 0 && in_segment("__DATA", entry) &&
                   in_segment("__TEXT", *entry);
        },
        [] { return overlay_mouse().capturing(); });
    Sdl2PadHider::get().set_looking([] { return overlay_mouse().looking(); });
    write_log_line(count == 6 ? std::string("[multiplayer] Panels hide controller presses from the game")
                              : "[multiplayer] WARN: the game can also get controller presses made in panels (" +
                                    std::to_string(count) + " of 6 ways hidden)");
}

// Controllers, through the SDL 2 built into the game. Its own functions are found by name, and only
// controllers SDL already sees are read.
static std::uint32_t read_macos_pads() {
    struct Sdl {
        std::uint32_t (*was_init)(std::uint32_t) = nullptr;
        int (*is_controller)(int) = nullptr;
        void* (*open)(int) = nullptr;
        void (*close)(void*) = nullptr;
        int (*attached)(void*) = nullptr;
        std::uint8_t (*button)(void*, int) = nullptr;
        std::int16_t (*axis)(void*, int) = nullptr;
        bool ready() const { return was_init && is_controller && open && close && attached && button && axis; }
    };
    static Sdl sdl = [] {
        Sdl f;
        const auto find = [](auto& fn, const char* name) {
            fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(find_main_macho_symbol(name));
        };
        find(f.was_init, "_SDL_WasInit");
        find(f.is_controller, "_SDL_IsGameController");
        find(f.open, "_SDL_GameControllerOpen");
        find(f.close, "_SDL_GameControllerClose");
        find(f.attached, "_SDL_GameControllerGetAttached");
        find(f.button, "_SDL_GameControllerGetButton");
        find(f.axis, "_SDL_GameControllerGetAxis");
        write_log_line(f.ready() ? "[multiplayer] Panels take controllers" : "[multiplayer] WARN: no controller input in panels");
        return f;
    }();
    constexpr std::uint32_t kSdlGameController = 0x2000;
    if (!sdl.ready() || (sdl.was_init(kSdlGameController) & kSdlGameController) == 0) return 0;

    // SDL has started, so its functions are where they stay. The panels keep reading the real ones.
    static const bool hiding = [] {
        hide_macos_pads_from_game();
        const Sdl2PadFunctions& real = Sdl2PadHider::get().real();
        if (real.controller_button) sdl.button = real.controller_button;
        if (real.controller_axis) sdl.axis = real.controller_axis;
        return true;
    }();
    (void)hiding;

    static void* pad = nullptr;
    static auto next_look = std::chrono::steady_clock::time_point{};
    if (pad && !sdl.attached(pad)) {
        sdl.close(pad);
        pad = nullptr;
    }
    const auto now = std::chrono::steady_clock::now();
    if (!pad && now >= next_look) {
        next_look = now + std::chrono::seconds(2);
        for (int i = 0; i < 4 && !pad; ++i) {
            if (sdl.is_controller(i)) pad = sdl.open(i);
        }
    }
    if (!pad) {
        pad_input().set_look(0, 0, 0, false);
        return 0;
    }
    pad_input().set_look(0, sdl.axis(pad, 2), sdl.axis(pad, 3), sdl.axis(pad, 5) > 8000);   // the right stick and trigger
    std::uint32_t out = pad_stick(sdl.axis(pad, 0), sdl.axis(pad, 1));
    static constexpr std::pair<int, std::uint32_t> kButtons[] = {
        {0, kPadA}, {1, kPadB}, {2, kPadX}, {3, kPadY}, {11, kPadUp}, {12, kPadDown}, {13, kPadLeft}, {14, kPadRight}};
    for (const auto& [index, bit] : kButtons) {
        if (sdl.button(pad, index)) out |= bit;
    }
    if (sdl.button(pad, 7) && sdl.button(pad, 8)) out |= kPadSticks; // SDL's left and right stick buttons
    return out;
}

static void psycoop_nsopengl_flush_buffer(id self, SEL _cmd) {
    auto& s = rt();
    s.last_drawn_ms.store(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count(), std::memory_order_relaxed);
    // A script's own movie draws from that script's small stack, where a whole tick may not fit (#323)
    if (pthread_main_np()) {
        const char here = 0;
        static const FirstFrameStack usual_stack(&here);
        if (!usual_stack.is_here(&here)) {
            static std::chrono::steady_clock::time_point last_try;
            const auto now = std::chrono::steady_clock::now();
            if (now - last_try >= std::chrono::duration<float>(kScriptMovieTickSec)) {
                last_try = now;
                with_room_to_run([&] {
                    const std::unique_lock<std::mutex> lock(s.tick_mutex, std::try_to_lock);
                    if (!lock.owns_lock()) return;
                    const float dt = std::chrono::duration<float>(now - s.last_frame).count();
                    if (dt < kScriptMovieTickSec) return;
                    s.last_frame = now;
                    s.net.tick_without_game(dt);
                });
            }
            if (s.orig_flush_buffer) reinterpret_cast<void (*)(id, SEL)>(s.orig_flush_buffer)(self, _cmd);
            return;
        }
    }
    static int s_flush_count = 0;
    ++s_flush_count;
    if (s_flush_count == 1 || s_flush_count == 120) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "[multiplayer] flushBuffer #%d (main=%d lua_ready=%d)",
                      s_flush_count, pthread_main_np() ? 1 : 0, s.adapter.is_lua_ready() ? 1 : 0);
        write_log_line(buf);
    }
    tick_from_macos_loop();
    if (pthread_main_np() && !s.power.on()) {
        if (s.orig_flush_buffer) reinterpret_cast<void (*)(id, SEL)>(s.orig_flush_buffer)(self, _cmd);
        return;
    }

    if (pthread_main_np() && !s.net.playing_movie()) {
        std::unique_lock<std::mutex> lock(s.tick_mutex, std::try_to_lock);
        if (lock.owns_lock()) {
            using CgKeyStateFn = bool (*)(int, std::uint16_t);
            using CgFlagsStateFn = std::uint64_t (*)(int);
            static CgKeyStateFn cg_key_state = reinterpret_cast<CgKeyStateFn>(dlsym(RTLD_DEFAULT, "CGEventSourceKeyState"));
            static CgFlagsStateFn cg_flags_state = reinterpret_cast<CgFlagsStateFn>(dlsym(RTLD_DEFAULT, "CGEventSourceFlagsState"));
            static auto s_last_ui_time = std::chrono::steady_clock::now();
            const auto ui_now = std::chrono::steady_clock::now();
            const float ui_dt = std::min(0.1f, std::max(0.001f, std::chrono::duration<float>(ui_now - s_last_ui_time).count()));
            s_last_ui_time = ui_now;
            bool show_roster = s.hotkeys.roster_pinned;
            ChatOverlayState chat_state{};
            QuickMenuOverlayState menu_state{};
            // The brain is a menu of its own, so only a menu opened during play counts.
            const bool game_menu = s.net.role() != NetworkRole::Disconnected && s.adapter.is_lua_ready() &&
                                   s.adapter.is_game_menu_open() && s.adapter.get_current_level_code() != "STMU";
            // Only process macOS overlay/hotkey input while Psychonauts is active or receiving NSEvents.
            // Prefer in-process NSEvent key tracking (works without Input Monitoring TCC permission),
            // and fall back to CGEventSourceKeyState while active.
            const bool app_active = is_macos_app_active();
            static bool s_prev_active = true;
            if (s_prev_active && !app_active) {
                overlay_mouse().clear_ns_keys();
            }
            s_prev_active = app_active;
            const auto ns_keys = overlay_mouse().take_ns_keys();
            if (s_flush_count == 120) {
                char buf[160];
                std::snprintf(buf, sizeof(buf), "[multiplayer] macOS input state at #120 (active=%d cg=%d ns_recent=%d)",
                              app_active ? 1 : 0, cg_key_state ? 1 : 0, ns_keys.recent_input ? 1 : 0);
                write_log_line(buf);
            }
            if ((app_active || ns_keys.recent_input) && !game_menu) {
                // HID keycodes: 2=0x13, 3=0x14, 4=0x15, 5=0x17, 6=0x16, 7=0x1A, 8=0x1C, 9=0x19, 0=0x1D, Minus=0x1B, Delete=0x33, Tab=0x30
                //               F2=0x78, F3=0x63, F4=0x76, F5=0x60, F6=0x61, F7=0x62, F8=0x64, F9=0x65, F10=0x6D, F11=0x67, F12=0x6F
                const auto key_down = [&](std::uint16_t code) -> bool {
                    if (code < ns_keys.down.size() && ns_keys.down[code]) return true;
                    return app_active && cg_key_state && cg_key_state(1, code);
                };
                const std::uint64_t flags = (app_active && cg_flags_state) ? cg_flags_state(1) : 0;
                const bool opt_held = ns_keys.option || ((flags & 0x00080000ULL) != 0);
                const bool shift_held = ns_keys.shift || ((flags & 0x00020000ULL) != 0);
                static constexpr std::uint16_t kMacLetters[26] = {
                    0x00, 0x0B, 0x08, 0x02, 0x0E, 0x03, 0x05, 0x04, 0x22, 0x26,
                    0x28, 0x25, 0x2E, 0x2D, 0x1F, 0x23, 0x0C, 0x0F, 0x01, 0x11,
                    0x20, 0x09, 0x0D, 0x07, 0x10, 0x06
                };
                static constexpr std::uint16_t kMacDigits[10] = {
                    0x1D, 0x12, 0x13, 0x14, 0x15, 0x17, 0x16, 0x1A, 0x1C, 0x19
                };
                OverlayKeySnapshot snap{};
                snap.f2        = key_down(0x78) || (opt_held && key_down(0x13)); // F2 / Opt+2
                snap.f3        = key_down(0x63) || (opt_held && key_down(0x14)); // F3 / Opt+3
                snap.slash     = key_down(0x2C);
                snap.enter     = key_down(0x24) || key_down(0x4C);
                snap.escape    = key_down(0x35);
                snap.backspace = key_down(0x33);
                snap.tab       = key_down(0x30);
                snap.up        = key_down(0x7E);
                snap.down      = key_down(0x7D);
                snap.left      = key_down(0x7B);
                snap.right     = key_down(0x7C);
                snap.shift     = shift_held;
                snap.alt       = opt_held;
                snap.space     = key_down(0x31);
                snap.minus     = key_down(0x1B);
                snap.period    = key_down(0x2F);
                snap.comma     = key_down(0x2B);
                snap.quote     = key_down(0x27);
                snap.semicolon = key_down(0x29);
                for (std::size_t i = 0; i < 26; ++i) snap.letters[i] = key_down(kMacLetters[i]);
                for (std::size_t i = 0; i < 10; ++i) snap.digits[i] = key_down(kMacDigits[i]);
                snap.mouse = overlay_mouse().take();
                snap.pad = read_macos_pads();
                const bool was_overlay_locked = s.overlay.locks_controls();
                s.overlay.tick(snap, ui_dt, s.net, s.gamemode, s.adapter, chat_state, menu_state, &s.mods);
                s.brain_menu.tick(snap, ui_dt, s.net, s.adapter, chat_state, menu_state);

                if (!s.overlay.locks_controls()) {
                    const bool esc_or_j = snap.escape || snap.letters['j' - 'a'];
                    if (!was_overlay_locked && esc_or_j && !s.prev_esc_or_j && s.net.role() != NetworkRole::Disconnected) {
                        s.menu_sound_resume_ticks = 2;
                    }
                    s.prev_esc_or_j = esc_or_j;
                    const bool k_f4  = key_down(0x76) || (opt_held && key_down(0x15)); // Opt+4
                    const bool k_f5  = key_down(0x60) || (opt_held && key_down(0x17)); // Opt+5
                    const bool k_f6  = key_down(0x61) || (opt_held && key_down(0x16)); // Opt+6
                    const bool k_f7  = key_down(0x62) || (opt_held && key_down(0x1A)); // Opt+7
                    const bool k_f8  = key_down(0x64) || (opt_held && key_down(0x1C)); // Opt+8
                    const bool k_f9  = key_down(0x65) || (opt_held && key_down(0x19)); // Opt+9
                    const bool k_f10 = key_down(0x6D) || (opt_held && key_down(0x1D)); // Opt+0
                    const bool k_f11 = key_down(0x67) || (opt_held && key_down(0x1B)); // Opt+-
                    const bool k_f12 = key_down(0x6F) || (opt_held && key_down(0x33)); // Opt+Delete
                    show_roster = s.hotkeys.process(
                        k_f6, k_f7, k_f8, k_f9, false,
                        s.net, s.adapter, k_f10, &s.gamemode,
                        k_f12, ui_dt,
                        k_f4, k_f5, k_f11);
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
                panel.center_alert = "PRESS OPT+DELETE (OR F12) AGAIN TO LEAVE -> MAIN MENU";
            }
            // The game's journal and pause menu fill the screen, so the HUD makes way for them.
            if (game_menu && s.hotkeys.leave_confirm_sec <= 0.0f) panel = ModeHudPanel{};
            g_hud().set_status_line(game_menu ? std::string() : build_coop_status_line(s.net, s.gamemode));
            g_hud().set_mode_panel(panel);
            g_hud().set_roster_lines(build_coop_roster_lines(s.net, s.gamemode), show_roster);
            g_hud().set_chat_overlay(chat_state);
            g_hud().set_quick_menu(menu_state);
            g_hud().set_ui_scale(s.brain_menu.ui_scale());
        }
    }
    g_hud().render_if_available();
    if (const std::string diag = g_hud().take_first_render_diagnostic(); !diag.empty()) {
        write_log_line(diag);
    }
    if (s.orig_flush_buffer) {
        reinterpret_cast<void (*)(id, SEL)>(s.orig_flush_buffer)(self, _cmd);
    }
}

static void install_nsopengl_flush_hook() {
    SEL sel = sel_registerName("flushBuffer");
    // Swizzle SDLOpenGLContext if it defines its own flushBuffer, otherwise NSOpenGLContext
    Class sdl_cls = objc_getClass("SDLOpenGLContext");
    Class base_cls = objc_getClass("NSOpenGLContext");
    Class target_cls = base_cls;
    if (sdl_cls) {
        Method sdl_m = class_getInstanceMethod(sdl_cls, sel);
        Method base_m = base_cls ? class_getInstanceMethod(base_cls, sel) : nullptr;
        if (sdl_m && sdl_m != base_m) {
            target_cls = sdl_cls;
        }
    }
    if (!target_cls) {
        write_log_line("[multiplayer] WARN: NSOpenGLContext class not found for swizzling");
        return;
    }
    Method method = class_getInstanceMethod(target_cls, sel);
    if (!method) {
        write_log_line("[multiplayer] WARN: flushBuffer method not found");
        return;
    }
    rt().orig_flush_buffer = method_setImplementation(method, reinterpret_cast<IMP>(psycoop_nsopengl_flush_buffer));
    write_log_line(std::string("[multiplayer] Swizzled -[") + class_getName(target_cls) + " flushBuffer] for per-frame ticking");
}

// SDL 2 is built into the macOS game, so its events are read where it takes them from Cocoa.
using NextEventFn = id (*)(id, SEL, unsigned long long, id, id, signed char);
static NextEventFn s_orig_next_event = nullptr;

static id psycoop_next_event(id self, SEL _cmd, unsigned long long mask, id until, id mode, signed char dequeue) {
    id event = s_orig_next_event(self, _cmd, mask, until, mode, dequeue);
    while (event && dequeue) {
        const auto type = reinterpret_cast<unsigned long (*)(id, SEL)>(objc_msgSend)(event, sel_registerName("type"));
        double dx = 0.0;
        double dy = 0.0;
        if (type == 5 || type == 6 || type == 7 || type == 27 || type == 22) { // only mouse and wheel events have a delta
            using DeltaFn = double (*)(id, SEL);
            dx = reinterpret_cast<DeltaFn>(objc_msgSend)(event, sel_registerName("deltaX"));
            dy = reinterpret_cast<DeltaFn>(objc_msgSend)(event, sel_registerName("deltaY"));
        }
        bool command = false;
        bool shift = false;
        bool option = false;
        bool repeat = false;
        std::size_t key = 0;
        if (type == 10 || type == 11) { // key down or up
            key = reinterpret_cast<unsigned short (*)(id, SEL)>(objc_msgSend)(event, sel_registerName("keyCode"));
        }
        if (type == 10 || type == 11 || type == 12) { // key down, key up, or modifier flags changed
            const auto flags = reinterpret_cast<unsigned long (*)(id, SEL)>(objc_msgSend)(event, sel_registerName("modifierFlags"));
            command = (flags & 0x00100000UL) != 0;
            shift = (flags & 0x00020000UL) != 0;
            option = (flags & 0x00080000UL) != 0;
        }
        if (type == 10) {
            repeat = reinterpret_cast<signed char (*)(id, SEL)>(objc_msgSend)(event, sel_registerName("isARepeat")) != 0;
        }
        if (!filter_ns_event(overlay_mouse(), type, dx, dy, command, repeat, key, shift, option)) break;
        event = s_orig_next_event(self, _cmd, mask, until, mode, dequeue);
    }
    return event;
}

static void install_mouse_hook() {
    Class app_cls = objc_getClass("NSApplication");
    Method method = app_cls ? class_getInstanceMethod(app_cls, sel_registerName("nextEventMatchingMask:untilDate:inMode:dequeue:")) : nullptr;
    if (!method) {
        write_log_line("[multiplayer] WARN: no mouse hook; use the arrow keys on the emote wheel");
        return;
    }
    s_orig_next_event = reinterpret_cast<NextEventFn>(method_getImplementation(method));
    method_setImplementation(method, reinterpret_cast<IMP>(psycoop_next_event));
}

// Keep held gameplay keys from opening the macOS press-and-hold accent menu (#545).
// registerDefaults: lives only in memory for this process and never writes global prefs.
static void disable_macos_press_and_hold_for_process() {
    Class ud_cls = objc_getClass("NSUserDefaults");
    Class num_cls = objc_getClass("NSNumber");
    Class str_cls = objc_getClass("NSString");
    Class dict_cls = objc_getClass("NSDictionary");
    if (!ud_cls || !num_cls || !str_cls || !dict_cls) {
        return;
    }
    id ud = reinterpret_cast<id (*)(id, SEL)>(objc_msgSend)(
        reinterpret_cast<id>(ud_cls), sel_registerName("standardUserDefaults"));
    id key = reinterpret_cast<id (*)(id, SEL, const char*)>(objc_msgSend)(
        reinterpret_cast<id>(str_cls), sel_registerName("stringWithUTF8String:"), "ApplePressAndHoldEnabled");
    id val = reinterpret_cast<id (*)(id, SEL, signed char)>(objc_msgSend)(
        reinterpret_cast<id>(num_cls), sel_registerName("numberWithBool:"), 0);
    if (!ud || !key || !val) {
        return;
    }
    id defaults = reinterpret_cast<id (*)(id, SEL, id, id)>(objc_msgSend)(
        reinterpret_cast<id>(dict_cls), sel_registerName("dictionaryWithObject:forKey:"), val, key);
    if (!defaults) {
        return;
    }
    reinterpret_cast<void (*)(id, SEL, id)>(objc_msgSend)(
        ud, sel_registerName("registerDefaults:"), defaults);
}

// The timers keep the game ticking only while it draws nothing
static void tick_from_macos_timer() {
    const auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    if (now_ms - rt().last_drawn_ms.load(std::memory_order_relaxed) >= 100) {
        tick_from_macos_loop();
    }
}

static void psycoop_runloop_timer_cb(CFRunLoopTimerRef /*timer*/, void* /*info*/) {
    if (!rt().orig_flush_buffer) {
        install_nsopengl_flush_hook();
    }
    tick_from_macos_timer();
}

static bool is_psychonauts_macos_exe() {
    char exe_buf[4096] = {};
    uint32_t exe_sz = sizeof(exe_buf);
    if (_NSGetExecutablePath(exe_buf, &exe_sz) != 0) {
        return false;
    }
    std::string name = std::filesystem::path(exe_buf).filename().string();
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name.find("psychonauts") != std::string::npos;
}

__attribute__((constructor))
static void psycoop_macos_on_load() {
    if (!is_psychonauts_macos_exe()) {
        return;
    }
    char exe_buf[4096] = {};
    uint32_t exe_sz = sizeof(exe_buf);
    std::filesystem::path base_dir;
    if (_NSGetExecutablePath(exe_buf, &exe_sz) == 0) {
        base_dir = std::filesystem::path(exe_buf).parent_path();
    }
    std::string ini_path = "brain-tumbler.ini";
    std::error_code ec;
    if (!base_dir.empty() && std::filesystem::is_regular_file(base_dir / "brain-tumbler.ini", ec)) {
        ini_path = (base_dir / "brain-tumbler.ini").string();
    }
    const CoopConfig cfg = load_game_config(ini_path);
    const bool asleep = starts_asleep();
    const bool mp_active = !asleep && (is_session_mode(cfg) || is_menu_mode(cfg));
    g_mp_active.store(mp_active, std::memory_order_relaxed);
    init_macos_log_files(asleep ? std::string() : cfg.mode);
    write_log_line("[multiplayer] libbraintumbler.dylib constructor entered");
    if (mp_active && cfg.skip_intro) {
        if (void* seen_logos = find_main_macho_symbol("__ZZN9EMainPage10RenderMenuEvE10bSeenLogos")) {
            *reinterpret_cast<volatile std::uint8_t*>(seen_logos) = 1;
            write_log_line("[multiplayer] Marked EMainPage::RenderMenu()::bSeenLogos=1 to skip opening logos");
        }
    }
    auto& s = rt();
    s.game_dir = base_dir;
    s.ini_path = ini_path;
    s.adapter.initialize();
    s.last_frame = std::chrono::steady_clock::now();

    s.power.begin(!asleep);
    s.power.set_default_character(cfg.character);
    if (asleep && uses_shared_brain()) prepare_macos_characters(s);
    if (asleep) {
        pad_input().set_listening(false);
        write_log_line("[multiplayer] Asleep until a script starts it");
    } else {
        start_macos_multiplayer(s, cfg);
    }

    // 1. Swizzle -[NSOpenGLContext flushBuffer], which statically linked SDL2 Cocoa_GL_SwapWindow calls every frame.
    install_nsopengl_flush_hook();
    install_mouse_hook();
    disable_macos_press_and_hold_for_process();

    // 2. Attach a 30 Hz CFRunLoopTimer to CFRunLoopGetMain() in kCFRunLoopCommonModes
    //    so ticks also fire whenever SDL2 Cocoa_PumpEvents polls NSApp events.
    s.runloop_timer = CFRunLoopTimerCreate(
        kCFAllocatorDefault,
        CFAbsoluteTimeGetCurrent() + 0.1,
        0.033,
        0,
        0,
        psycoop_runloop_timer_cb,
        nullptr);
    if (s.runloop_timer) {
        CFRunLoopAddTimer(CFRunLoopGetMain(), s.runloop_timer, kCFRunLoopCommonModes);
    }

    // 3. Fallback main-queue GCD timer.
    s.tick_timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
    dispatch_source_set_timer(s.tick_timer,
                              dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC),
                              33 * NSEC_PER_MSEC,
                              5 * NSEC_PER_MSEC);
    dispatch_source_set_event_handler(s.tick_timer, ^{
        tick_from_macos_timer();
    });
    dispatch_resume(s.tick_timer);
}

__attribute__((destructor))
static void psycoop_macos_on_unload() {
    if (!is_psychonauts_macos_exe()) {
        return;
    }
    auto& s = rt();
    if (s.runloop_timer) {
        CFRunLoopTimerInvalidate(s.runloop_timer);
        CFRelease(s.runloop_timer);
        s.runloop_timer = nullptr;
    }
    if (s.tick_timer) {
        dispatch_source_cancel(s.tick_timer);
        s.tick_timer = nullptr;
    }
    std::lock_guard<std::mutex> lock(s.tick_mutex);
    s.adapter.set_no_pause_menu(false);
    s.adapter.set_no_save(false);
    s.net.stop();
    s.adapter.shutdown();
}

static bool keep_autosave(const char* path) {
    return g_autosave_guard.kept() && is_autosave_path(path);
}

} // namespace psycoop

// The rest of the functions that could change the autosave. open is below.
#define PSYSAVES_IS_SAVE(path) psycoop::keep_autosave(path)
#define PSYSAVES_OWN_OPEN
#include "../../brain-tumbler/native/shared/psysaves.h"

// Apple-sanctioned DYLD_INTERPOSE hooks for skipping opening logo & open-world .bik videos
// cleanly across Intel and Apple Silicon (Rosetta 2) macOS without code-patching.
static int psycoop_macos_access(const char* path, int mode) {
    if (psycoop::should_skip_bink_video(
            path,
            psycoop::g_mp_active.load(std::memory_order_relaxed),
            psycoop::g_skip_intro.load(std::memory_order_relaxed),
            psycoop::g_keep_cutscenes.load(std::memory_order_relaxed),
            psycoop::g_show_story_intro.load(std::memory_order_relaxed))) {
        errno = ENOENT;
        return -1;
    }
    return ::access(path, mode);
}

static int psycoop_macos_open(const char* path, int flags, ...) {
    if (psycoop::should_skip_bink_video(
            path,
            psycoop::g_mp_active.load(std::memory_order_relaxed),
            psycoop::g_skip_intro.load(std::memory_order_relaxed),
            psycoop::g_keep_cutscenes.load(std::memory_order_relaxed),
            psycoop::g_show_story_intro.load(std::memory_order_relaxed))) {
        errno = ENOENT;
        return -1;
    }
    if (psysaves_flags_write(flags) && psysaves_is_save(path)) {
        if (psysaves_refused(path)) return -1;
        // O_EXCL would refuse /dev/null, which already exists.
        return ::open("/dev/null", flags & ~(O_CREAT | O_EXCL | O_TRUNC));
    }
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        const mode_t mode = static_cast<mode_t>(va_arg(ap, int));
        va_end(ap);
        return ::open(path, flags, mode);
    }
    return ::open(path, flags);
}

// The launcher's graphics library asks for this, and leaves Show Framerate to the overlay here
extern "C" __attribute__((visibility("default"), used)) int brain_tumbler_shows_framerate() {
    return 1;
}

struct PsyCoopDyldInterposePair {
    const void* replacement;
    const void* replacee;
};

__attribute__((used, section("__DATA,__interpose")))
static const PsyCoopDyldInterposePair kPsyCoopInterposeAccess = {
    reinterpret_cast<const void*>(&psycoop_macos_access),
    reinterpret_cast<const void*>(&::access)
};

__attribute__((used, section("__DATA,__interpose")))
static const PsyCoopDyldInterposePair kPsyCoopInterposeOpen = {
    reinterpret_cast<const void*>(&psycoop_macos_open),
    reinterpret_cast<const void*>(&::open)
};

#define PSYCOOP_INTERPOSE(replacement, name) \
    __attribute__((used, section("__DATA,__interpose"))) \
    static const PsyCoopDyldInterposePair replacement##_pair = { \
        reinterpret_cast<const void*>(&replacement), reinterpret_cast<const void*>(&::name) }

PSYCOOP_INTERPOSE(psysaves_fopen, fopen);
PSYCOOP_INTERPOSE(psysaves_creat, creat);
PSYCOOP_INTERPOSE(psysaves_unlink, unlink);
PSYCOOP_INTERPOSE(psysaves_remove, remove);
PSYCOOP_INTERPOSE(psysaves_rename, rename);

#endif // __APPLE__
