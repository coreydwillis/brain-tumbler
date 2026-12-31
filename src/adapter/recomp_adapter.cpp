// Multiplayer and the launcher's options for Recomp, the version of the game that's built from the player's own
// Windows copy for Macs and Linux. Recomp loads this library and calls it (recomp_plugin.h), so nothing is patched.
// The game's addresses, scripts and input are those of the Windows game, and dll_main.cpp does the same work there.
//
// Multiplayer starts with BRAIN_TUMBLER_MULTIPLAYER=1. With asleep it waits until a script in the game starts it
// (multiplayer_switch.h). Otherwise this is single player with the player's options (recomp_options.h). In multiplayer,
// both run: the options for the picture are the player's, and the rules are the host's.

#include "adapter/game_menu_probe.h"
#include "adapter/lua_adapter.h"
#include "adapter/macos_press_and_hold.h"
#include "adapter/recomp_input.h"
#include "adapter/recomp_options.h"
#include "adapter/recomp_plugin.h"
#include "adapter/save_block.h"
#include "adapter/video_skip_filter.h"
#include "adapter/win32_scanner.h"
#include "adapter/win32_web_bindings.h"
#include "core/autosave_path.h"
#include "core/config.h"
#include "core/frame_stack.h"
#include "core/log_names.h"
#include "core/log_tag.h"
#include "core/menu_settings.h"
#include "core/profile_settings_sync.h"
#include "core/server_console.h"
#include "core/multiplayer_start.h"
#include "mods/character_asset_cache.h"
#include "mods/gamemode_manager.h"
#include "mods/lua_mod_host.h"
#include "net/discord_presence.h"
#include "net/network_manager.h"
#include "ui/brain_menu.h"
#include "ui/gl_hud_overlay.h"
#include "ui/ingame_overlay_controller.h"
#include "ui/overlay_mouse.h"
#include "ui/pad_input.h"
#include "ui/triangle_recorder.h"

#include <array>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <unordered_map>

namespace psycoop {
namespace {

using Clock = std::chrono::steady_clock;

const RecompHost* g_host = nullptr;
GlHudOverlay g_hud;
std::string g_role = "standby";

std::filesystem::path save_file(const char* name) { return std::filesystem::path(g_host->save_folder) / name; }

void write_log(const std::string& line) {
    const std::string clean = log_names().clean(line);
    g_host->log(clean.c_str());   // Recomp may keep its own log
    std::ofstream out(save_file("brain-tumbler.log"), std::ios::app);
    if (out.is_open()) out << log_tag().text(g_role, std::time(nullptr)) << clean << "\n";
}

float seconds_between(Clock::time_point from, Clock::time_point to) { return std::chrono::duration<float>(to - from).count(); }

// Runs scripts in the game's Lua by calling the Windows game's own functions
class RecompAdapter final : public LuaAdapter {
public:
    bool initialize() override {
        constexpr std::uint32_t kBase = 0x400000;
        const std::uint8_t* image = g_host->memory + kBase;
        const std::size_t size = read(kBase + read(kBase + 0x3C) + 0x50);   // SizeOfImage
        at_ = detect_win32_offsets_in_image(image, kBase, size);
        bindings_ = find_win32_input_bindings(image, kBase, size);
        menu_ = find_win32_game_menu(image, kBase, size);
        write_log("[multiplayer] Brain Tumbler v" BRAIN_TUMBLER_VERSION ", multiplayer v" MULTIPLAYER_VERSION " for Recomp");
        if (!at_.is_complete()) write_log("[multiplayer] ERROR: the game's script functions weren't found");
        if (!menu_) write_log("[multiplayer] WARN: the game's pause menu wasn't found; panels won't make way for it");
        return at_.is_complete();
    }
    void shutdown() override {}

    int get_input_binding(int action, int slot) const override {
        return bindings_ ? static_cast<int>(call(bindings_.get, static_cast<std::uint32_t>(action),
                                                 static_cast<std::uint32_t>(slot))) : -1;
    }
    bool set_input_binding(int action, int input, int slot) override {
        return bindings_ && (call(bindings_.set, static_cast<std::uint32_t>(action),
                                  static_cast<std::uint32_t>(input), static_cast<std::uint32_t>(slot)) & 0xffu) != 0;
    }

    // The game's own pause menu or journal
    bool is_game_menu_open() const override {
        if (!menu_) return false;
        const std::uint32_t app = read(static_cast<std::uint32_t>(menu_->game_app_slot));
        const std::uint32_t menu = app ? read(app + menu_->menu_offset) : 0;
        return menu && read(menu) == 1;
    }

protected:
    bool find_lua() const override { return state() != 0; }

    int run(const char* code) const override {
        const std::size_t size = std::strlen(code) + 1;
        const std::uint32_t copy = g_host->allocate(static_cast<std::uint32_t>(size));
        if (!copy) return -1;
        std::memcpy(g_host->memory + copy, code, size);
        const std::uint32_t lua = state();
        const std::uint32_t top = call(at_.lua_gettop, lua);
        const int error = static_cast<int>(call(at_.lua_dostring, lua, copy));
        call(at_.lua_settop, lua, top);
        g_host->release(copy);
        return error;
    }

    float number(const char* global) const override {
        const std::uint32_t lua = state();
        const std::uint32_t top = push(lua, global);
        float result = 0.0f;
        if (call(at_.lua_type, lua, kLast) == kNumber) {
            const std::uint32_t arguments[] = {lua, kLast};
            result = static_cast<float>(g_host->call_number(static_cast<std::uint32_t>(at_.lua_tonumber), 2, arguments));
        }
        call(at_.lua_settop, lua, top);
        return result;
    }

    std::string text(const char* global) const override {
        const std::uint32_t lua = state();
        const std::uint32_t top = push(lua, global);
        std::string result;
        if (call(at_.lua_type, lua, kLast) == kString) {
            if (const std::uint32_t s = call(at_.lua_tostring, lua, kLast)) result = reinterpret_cast<const char*>(g_host->memory + s);
        }
        call(at_.lua_settop, lua, top);
        return result;
    }

    // Lets characters load in levels that weren't made for them
    bool set_local_character(CharacterId character) override {
        dressed_up_ = character != CharacterId::Raz;
        return LuaAdapter::set_local_character(character);
    }

    void before_helpers() const override {
        if (movies.multiplayer || dressed_up_ || loose_files_) clear_preload_flag();
    }

    void allow_loose_files() override {
        loose_files_ = true;
        clear_preload_flag();
    }

    void clear_preload_flag() const {
        if (!at_.is_complete() || !at_.game_app_preload_flag_offset) return;
        if (const std::uint32_t app = read(static_cast<std::uint32_t>(at_.script_vm_singleton))) {
            std::uint8_t& flag = g_host->memory[app + at_.game_app_preload_flag_offset];
            if (flag != 0) preload_only_ = flag;
            flag = 0;
        }
    }

    void restore_game_settings() override {
        dressed_up_ = false;
        loose_files_ = false;
        if (preload_only_ == 0) return;
        if (const std::uint32_t app = read(static_cast<std::uint32_t>(at_.script_vm_singleton))) {
            g_host->memory[app + at_.game_app_preload_flag_offset] = preload_only_;
        }
        preload_only_ = 0;
    }

    void log(const std::string& line) const override { write_log(line); }
    void show(const std::string& line) const override { g_hud.push_message(line); }

private:
    static constexpr std::uint32_t kLast = 0xFFFFFFFFu;   // -1, the top of Lua's stack
    static constexpr std::uint32_t kNumber = 2, kString = 3;

    static std::uint32_t read(std::uint32_t address) {
        std::uint32_t value = 0;
        std::memcpy(&value, g_host->memory + address, sizeof(value));
        return value;
    }
    template <typename... Arguments>
    static std::uint32_t call(std::uintptr_t function, Arguments... arguments) {
        const std::uint32_t list[] = {arguments...};
        return g_host->call(static_cast<std::uint32_t>(function), sizeof...(arguments), list);
    }
    std::uint32_t state() const {
        if (!at_.is_complete()) return 0;
        const std::uint32_t app = read(static_cast<std::uint32_t>(at_.script_vm_singleton));
        return app ? read(app + static_cast<std::uint32_t>(at_.lua_state_member_offset)) : 0;
    }
    // Puts a global on Lua's stack. Returns where the top was. The names are few, so their copies in the
    // game's memory are kept.
    std::uint32_t push(std::uint32_t lua, const char* global) const {
        std::uint32_t& name = names_[global];
        if (!name) {
            const std::size_t size = std::strlen(global) + 1;
            name = g_host->allocate(static_cast<std::uint32_t>(size));
            std::memcpy(g_host->memory + name, global, size);
        }
        const std::uint32_t top = call(at_.lua_gettop, lua);
        call(at_.lua_getglobal, lua, name);
        return top;
    }

    Win32LuaOffsets at_{};
    Win32InputBindings bindings_{};
    mutable std::uint8_t preload_only_ = 0;   // what the game had, while it's changed
    bool loose_files_ = false;                 // our own files are wanted on the shared brain
    bool dressed_up_ = false;                  // the shared brain shows another character, whose files are cached ones
    std::optional<GameMenuLocation> menu_;
    mutable std::unordered_map<std::string, std::uint32_t> names_;
};

struct Runtime {
    RecompAdapter adapter;
    CoopNetworkManager net;
    GameModeManager gamemode;
    ServerConsole console;
    DiscordPresence discord;
    CoopHotkeyState hotkeys;
    InGameOverlayController overlay;
    BrainMenu brain_menu;
    LuaModHost mods;
    GameModeFxState gamemode_fx;
    LoadedProfileSettings profile_settings{};
    CoopConfig config;
    AutosaveGuard autosaves;
    MultiplayerSwitch power;
    bool asleep = false;   // the game was started in single player
    bool started = false;
    bool profile_loaded = false;
    bool profile_applied_in_level = false;
    bool was_focused = true;
    bool was_game_menu = false;
    int menu_sound_ticks = 0;
    Clock::time_point last_frame{};
    Clock::time_point last_net_tick{};   // later than last_frame when something else filled in

    // Keeps the network going when the game draws nothing, such as during a long load
    std::mutex mutex;   // held while anything above is used
    std::thread net_thread;
    std::condition_variable net_wake;
    std::mutex net_wake_mutex;
    bool net_stopping = false;
};

Runtime& rt() {
    static auto* runtime = new Runtime();
    return *runtime;
}

void set_movie_rules(Runtime& s, const CoopConfig& cfg) {
    s.adapter.movies.skip_intro = cfg.skip_intro;
    s.adapter.movies.keep_cutscenes = cfg.keep_cutscenes;
    s.adapter.movies.show_story_intro = cfg.show_story_intro && (cfg.gamemode.empty() || cfg.gamemode == "coop");
}

void run_net_without_frames(Runtime& s) {
    std::unique_lock<std::mutex> wake(s.net_wake_mutex);
    while (!s.net_wake.wait_for(wake, std::chrono::milliseconds(50), [&s] { return s.net_stopping; })) {
        // Never wait for the lock: the game can quit, or load a level, while a frame holds it
        const std::unique_lock<std::mutex> lock(s.mutex, std::try_to_lock);
        if (!lock.owns_lock()) continue;
        const auto now = Clock::now();
        if (now - s.last_frame < std::chrono::seconds(2)) continue;
        s.net.tick_without_game(seconds_between(s.last_net_tick, now));
        s.last_net_tick = now;
    }
}

void start_net_thread(Runtime& s) {
    sigset_t all, before;   // the game's own threads get its signals
    sigfillset(&all);
    pthread_sigmask(SIG_SETMASK, &all, &before);
    try {
        s.net_thread = std::thread(run_net_without_frames, std::ref(s));
    } catch (const std::system_error&) {
        write_log("[multiplayer] Couldn't start the network thread. A hosted game is only listed while the game draws.");
    }
    pthread_sigmask(SIG_SETMASK, &before, nullptr);
}

std::filesystem::path mods_folder() {
    if (const char* set = std::getenv("BRAIN_TUMBLER_MODS_DIR"); set && *set) return set;
    const char* home = std::getenv("HOME");
    if (!home || !*home) return {};
#ifdef __APPLE__
    return std::filesystem::path(home) / "Library/Application Support/BrainTumblerMultiplayer/mods";
#else
    return std::filesystem::path(home) / ".local/share/brain-tumbler-multiplayer/mods";
#endif
}

void prepare_characters() {
    // The game looks in the save folder first, so the characters go there and the game's folder isn't touched
    const auto made = ensure_character_assets_cached(save_file("WorkResource"), find_work_resource_dir(g_host->game_folder));
    if (made.meshes_written > 0 || made.textures_written > 0 || made.anims_written > 0) {
        write_log("[multiplayer] Prepared other characters from the game's files: " + std::to_string(made.meshes_written) + " meshes, " +
                  std::to_string(made.textures_written) + " textures, " + std::to_string(made.anims_written) + " anims");
    }
}

// On the first frame, and again each time the player goes back to multiplayer
void start(Runtime& s) {
    s.adapter.movies.multiplayer = is_session_mode(s.config) || is_menu_mode(s.config);
    set_movie_rules(s, s.config);
    start_multiplayer(s, s.config, mods_folder(), write_log,
                      [](const std::string& line) {
                          write_log(line);
                          g_hud.push_message(line);
                      },
                      [&s](const CoopConfig& picked) { set_movie_rules(s, picked); });
}

void stop(Runtime& s) {
    stop_multiplayer(s, g_hud);
    s.adapter.movies.multiplayer = false;
    s.was_game_menu = false;
    s.menu_sound_ticks = 0;
    g_host->choose(recomp_options::choices());
}

void first_frame(Runtime& s) {
    s.adapter.initialize();
    s.last_frame = s.last_net_tick = Clock::now();
    s.power.begin(!s.asleep);
    // Asleep, the config isn't loaded yet
    s.power.set_default_character(load_game_config(save_file("brain-tumbler.ini").string()).character);
    if (s.asleep) {
        pad_input().set_listening(false);
        write_log("[multiplayer] Asleep until a script starts it");
        if (uses_shared_brain()) prepare_characters();
    } else {
        start(s);
    }
    start_net_thread(s);
}

// The player's camera settings, which multiplayer would skip by going past the game's profile menu
void sync_profile(Runtime& s) {
    if (s.profile_applied_in_level || (s.profile_loaded && !s.profile_settings.should_apply())) return;
    const std::string level = s.adapter.get_current_level_code();
    if (level.empty()) return;
    if (!s.profile_loaded) {
        s.profile_loaded = true;
        s.profile_settings = load_user_profile_settings({}, save_file("Profiles"));
    } else if (level == "STMU" || level == "MENU" || level == "INIT" || level == "ST00") {
        return;
    } else {
        s.profile_applied_in_level = true;
    }
    if (s.profile_settings.should_apply()) {
        s.adapter.execute_game_lua(format_apply_profile_settings_lua(s.profile_settings));
        recomp_options::apply_smart_camera(s.profile_settings.smart_camera);
    }
}

#ifdef __APPLE__
constexpr bool kRecompMacOS = true;
#else
constexpr bool kRecompMacOS = false;
#endif

RecompKeys poll_keys() {
    RecompKeys k{};
    g_host->keys(k.down);
    return k;
}

OverlayKeySnapshot read_input(const RecompKeys& k) {
    OverlayKeySnapshot snap = read_recomp_input(k, kRecompMacOS);
    snap.mouse = overlay_mouse().take();
    snap.pad = pad_input().held();
    return snap;
}

void draw() {
    int width = 0, height = 0;
    g_host->picture_size(&width, &height);
    auto& triangles = TriangleRecorder::instance();
    triangles.start(width, height);
    g_hud.render_if_available();
    static_assert(sizeof(TriangleRecorder::Corner) == sizeof(RecompCorner));
    const auto& corners = triangles.corners();
    g_host->draw(reinterpret_cast<const RecompCorner*>(corners.data()), static_cast<std::uint32_t>(corners.size()));
}

void tick(Runtime& s) {
    const auto now = Clock::now();
    const float dt = seconds_between(s.last_frame, now);
    // Shorter than dt if the thread filled in. A round's clock stands still while the host's game draws nothing.
    const float net_dt = seconds_between(s.last_net_tick, now);
    s.last_frame = s.last_net_tick = now;

    s.adapter.begin_frame();
    s.power.tick(s.adapter, dt, [&s] { return s.adapter.is_game_menu_open(); }, [&s] {
        write_log("[multiplayer] Started from single player");
        s.config = config_for_later_start(load_game_config(save_file("brain-tumbler.ini").string()));
        prepare_characters();
        start(s);
    }, [&s] {
        write_log("[multiplayer] Stopping, back to single player");
        stop(s);
    });
    if (!s.power.on()) {
        if (s.power.off()) s.autosaves.let_go();
        return;
    }

    sync_profile(s);
    const bool live = s.net.role() != NetworkRole::Disconnected;
    log_tag().set(s.net.role());
    s.adapter.movies.multiplayer = live || s.brain_menu.enabled();
    s.autosaves.tick(live, [&s] { return s.adapter.get_current_level_code(); });
    if (save_message_due(now)) g_hud.push_message(kSaveOffMessage);
    g_host->choose((live ? RECOMP_MENU_KEEPS_WORLD_RUNNING | RECOMP_NO_AWAY_BOX : 0u) | recomp_options::choices());

    // The brain is a menu of its own, so only a menu opened during play counts
    const bool game_menu = live && s.adapter.is_lua_ready() && s.adapter.is_game_menu_open() &&
                           s.adapter.get_current_level_code() != "STMU";
    if (game_menu && !s.was_game_menu) s.menu_sound_ticks = 3;
    s.was_game_menu = game_menu;
    if (s.menu_sound_ticks > 0) {
        --s.menu_sound_ticks;
        // The world goes on behind the menu, so its sounds do too
        if (game_menu) s.adapter.execute_game_lua("if SoundResumeAll then SoundResumeAll() end; if SoundResumeNonMenu then SoundResumeNonMenu() end");
    }

    s.net.tick(s.adapter, net_dt);
    s.gamemode.tick(s.net, net_dt, &s.adapter);
    s.console.tick(net_dt, s.net, s.gamemode, s.adapter);
    take_discord_join(s, write_log);
    if (s.discord.due(dt)) {
        s.discord.update(s.net, s.gamemode, s.adapter.is_lua_ready() ? s.adapter.get_current_level_code() : std::string());
    }
    s.mods.tick(s.net, s.adapter, dt);

    const bool focused = g_host->focused() != 0;
    if (focused != s.was_focused) {
        if (focused) overlay_mouse().focus_gained();
        else overlay_mouse().focus_lost();
        s.was_focused = focused;
    }
    const float ui_dt = std::min(dt, 0.1f);
    bool show_roster = s.hotkeys.roster_pinned;
    ChatOverlayState chat{};
    QuickMenuOverlayState menu{};
    const bool takes_input = focused && !game_menu;
    const RecompKeys keys = poll_keys();
    OverlayKeySnapshot snap{};
    if (takes_input) {
        snap = read_input(keys);
    } else {
        snap.focused = false;
        snap.game_menu = game_menu;
    }
    s.overlay.tick(snap, ui_dt, s.net, s.gamemode, s.adapter, chat, menu, &s.mods);
    s.brain_menu.tick(snap, ui_dt, s.net, s.adapter, chat, menu);
    if (takes_input && !s.overlay.locks_controls()) {
        // F9 (or Option+9 on Mac) for the player list, since Tab is the game's own stats screen
        show_roster = s.hotkeys.process(keys.f(6, kRecompMacOS), keys.f(7, kRecompMacOS), keys.f(8, kRecompMacOS),
                                        keys.f(9, kRecompMacOS), false, s.net, s.adapter, keys.f(10, kRecompMacOS),
                                        &s.gamemode, keys.f(12, kRecompMacOS), ui_dt, keys.f(4, kRecompMacOS),
                                        keys.f(5, kRecompMacOS), keys.f(11, kRecompMacOS));
    } else {
        s.hotkeys.process(false, false, false, false, false, s.net, s.adapter, false, &s.gamemode, false, ui_dt, false, false, false);
        if (s.overlay.locks_controls() || game_menu) show_roster = false;
    }
    overlay_mouse().set_capturing(s.overlay.hides_game_keys() || s.brain_menu.hides_game_keys());
    tick_gamemode_effects(s.net, s.gamemode, s.adapter, s.gamemode_fx, s.overlay.locks_controls() || game_menu, s.brain_menu.first_person());

    ModeHudPanel panel = build_mode_hud_panel(s.net, s.gamemode);
    const bool leaving = s.hotkeys.leave_confirm_sec > 0.0f;
    if (leaving) {
        panel.visible = true;
        panel.accent = ModeHudAccent::Red;
        panel.center_alert = recomp_leave_confirm_alert(kRecompMacOS);
    }
    // The game's journal and pause menu fill the screen, so the HUD makes way for them
    if (game_menu && !leaving) panel = ModeHudPanel{};
    g_hud.set_status_line(game_menu ? std::string() : build_coop_status_line(s.net, s.gamemode));
    g_hud.set_mode_panel(panel);
    g_hud.set_roster_lines(build_coop_roster_lines(s.net, s.gamemode), show_roster);
    g_hud.set_chat_overlay(chat);
    g_hud.set_quick_menu(menu);
    g_hud.set_ui_scale(s.brain_menu.ui_scale());
    draw();
}

void on_frame(int can_call_game) {
    static thread_local bool in_frame = false;
    auto& s = rt();
    if (in_frame) {   // a movie that our own tick started; this thread already holds the lock
        const auto now = Clock::now();
        if (s.net.playing_movie()) s.net.tick_without_game(seconds_between(s.last_net_tick, now));
        s.last_frame = s.last_net_tick = now;
        return;
    }
    if (!can_call_game) {
        const std::unique_lock<std::mutex> lock(s.mutex, std::try_to_lock);
        const auto now = Clock::now();
        if (!lock.owns_lock() || !s.started || seconds_between(s.last_net_tick, now) < kScriptMovieTickSec) return;
        s.net.tick_without_game(seconds_between(s.last_net_tick, now));
        s.last_frame = s.last_net_tick = now;
        return;
    }
    recomp_options::pace(); // Never wait while holding the multiplayer lock.
    const std::lock_guard<std::mutex> lock(s.mutex);
    in_frame = true;
    if (!s.started) {
        s.started = true;
        first_frame(s);
    }
    recomp_options::frame();
    tick(s);
    in_frame = false;
}

void on_stop() {
    auto& s = rt();
    {
        const std::lock_guard<std::mutex> wake(s.net_wake_mutex);
        s.net_stopping = true;
    }
    s.net_wake.notify_all();
    if (s.net_thread.joinable()) s.net_thread.join();
    // The game can close from inside our own tick, which holds the lock
    const std::unique_lock<std::mutex> lock(s.mutex, std::try_to_lock);
    if (s.started) s.net.stop();
}

int hides_file(const char* name) {
    const auto& m = rt().adapter.movies;
    return should_skip_bink_video(name, m.multiplayer, m.skip_intro, m.keep_cutscenes, m.show_story_intro);
}

// The game doesn't save in a room, or in its level afterwards (save_block.h)
int can_save(int slot) { return !recomp_options::keeps_saves() && (!rt().autosaves.kept() || refuse_save(slot)); }
int keeps_file(const char* name) {
    return (recomp_options::keeps_saves() && recomp_options::is_save(name)) || (rt().autosaves.kept() && is_autosave_path(name));
}

void on_keyboard(std::uint8_t down[256]) {
    static KeyboardStateFilter filter;
    static std::array<bool, 256> option_suppressed{};
    filter_recomp_option_keys(down, option_suppressed, kRecompMacOS);
    filter.apply(overlay_mouse().capturing(), down);
}

std::uint32_t on_mouse(void* events, std::uint32_t size, std::uint32_t count) {
    return filter_dinput_mouse_events(overlay_mouse(), static_cast<std::uint8_t*>(events), size, count);
}

void on_gamepad(std::uint32_t index, int connected, std::uint32_t* packet, RecompGamepad* pad) {
    static XInputFilter filters[PadInput::kPads];
    if (index >= PadInput::kPads) return;
    if (!connected) {
        pad_input().set(index, 0);
        pad_input().set_look(index, 0, 0, false);
        filters[index] = {};   // a controller plugged in again starts fresh
        return;
    }
    XInputFilter::Gamepad g{pad->buttons, pad->left_trigger, pad->right_trigger, pad->lx, pad->ly, pad->rx, pad->ry};
    pad_input().set(index, XInputFilter::read(g));
    XInputFilter::read_look(pad_input(), index, g);
    filters[index].apply(overlay_mouse().capturing(), *packet, g, overlay_mouse().looking());
    *pad = {g.buttons, g.left_trigger, g.right_trigger, g.lx, g.ly, g.rx, g.ry};
}

// Single player
void on_single_player_frame(int can_call_game) {
    if (can_call_game) {
        recomp_options::pace();
        recomp_options::frame();
    }
}
int keeps_single_player_file(const char* name) { return recomp_options::keeps_saves() && recomp_options::is_save(name); }
int can_save_in_single_player(int) { return !recomp_options::keeps_saves(); }

void on_single_player_gamepad(std::uint32_t index, int connected, std::uint32_t*, RecompGamepad* pad) {
    recomp_options::pad(index, connected != 0, connected ? pad->buttons : std::uint16_t{0});
}

const RecompPlugin* start_single_player() {
    static const RecompPlugin plugin = {RECOMP_PLUGIN_VERSION, on_single_player_frame, nullptr, nullptr, keeps_single_player_file,
                                        can_save_in_single_player, nullptr, nullptr, on_single_player_gamepad, recomp_options::before};
    g_host->choose(recomp_options::choices());
    return &plugin;
}

} // namespace
} // namespace psycoop

extern "C" __attribute__((visibility("default"))) const RecompPlugin* recomp_plugin(const RecompHost* host) {
    using namespace psycoop;
    static const RecompPlugin plugin = {RECOMP_PLUGIN_VERSION, on_frame, on_stop, hides_file, keeps_file, can_save, on_keyboard, on_mouse, on_gamepad,
                                        recomp_options::before};
    if (host->version != RECOMP_PLUGIN_VERSION) return nullptr;
    g_host = host;
#ifdef __APPLE__
    disable_macos_press_and_hold_for_process();
    // Recomp currently enlarges every small square render target. On macOS
    // that can corrupt ground textures, so keep the game's original size.
    const char* shadow_res = std::getenv("PSY_GFX_SHADOW_RES");
    if (shadow_res && std::strcmp(shadow_res, "1") != 0) {
        ::setenv("PSY_GFX_SHADOW_RES", "1", 1);
    }
    // Recomp also enlarges render targets by size alone for the blur setting.
    // Keep their original size while the bottom-edge artifact is investigated.
    const char* blur_quality = std::getenv("PSY_GFX_BLUR_QUALITY");
    if (blur_quality && std::strcmp(blur_quality, "1") != 0) {
        ::setenv("PSY_GFX_BLUR_QUALITY", "1", 1);
    }
#endif
    const bool in_multiplayer = multiplayer_variable() == "1", asleep = starts_asleep();
    recomp_options::load(host);
    if (!in_multiplayer && !asleep) return start_single_player();

    g_hud.draw_with(TriangleRecorder::find);

    auto& s = rt();
    s.asleep = asleep;
    if (asleep) {
        g_host->choose(recomp_options::choices());
        return &plugin;
    }
    s.config = load_game_config(save_file("brain-tumbler.ini").string());
    const CoopConfig& cfg = s.config;
    if (cfg.mode == "host" || cfg.mode == "client") g_role = cfg.mode;
    {
        std::ofstream out(save_file("brain-tumbler.log"), std::ios::app);
        if (out.is_open()) out << "\n--- multiplayer session (" << g_role << ") " << log_time(std::time(nullptr), "%Y-%m-%d %H:%M") << LogNames::kMark << " ---\n";
    }
    s.adapter.movies.multiplayer = is_session_mode(cfg) || is_menu_mode(cfg);
    set_movie_rules(s, cfg);
    prepare_characters();
    return &plugin;
}
