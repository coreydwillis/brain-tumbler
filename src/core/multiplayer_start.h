#pragma once

// What every platform does when multiplayer starts and stops, at launch and in a running game. multiplayer_switch.h
// decides when. `Runtime` is the platform's own state struct, as in session_start.h.

#include "adapter/lua_bridge_script.h"
#include "core/config.h"
#include "core/log_tag.h"
#include "core/menu_settings.h"
#include "core/multiplayer_switch.h"
#include "core/session_start.h"
#include "ui/brain_menu.h"
#include "ui/overlay_mouse.h"
#include "ui/pad_input.h"

#include <filesystem>

namespace psycoop {

// The menu's settings, for multiplayer that starts in a game that's already running. The invite, room or hosting setup
// that the game was started with is used up.
inline CoopConfig config_for_later_start(CoopConfig cfg) {
    cfg.mode = "menu";
    cfg.join_invite.clear();
    cfg.hosting_file.clear();
    return cfg;
}

// Turns multiplayer on, at launch and each time it starts later. `picked` hears what the player picked in the menu
// before the session starts.
template <typename Runtime, typename Log, typename Tell, typename Picked>
void start_multiplayer(Runtime& s, const CoopConfig& cfg, const std::filesystem::path& mods_dir, Log log, Tell tell, Picked picked) {
    pad_input().set_listening(true);
    apply_session_config(s, cfg);
    if (is_session_mode(cfg) || is_menu_mode(cfg)) load_session_mods(s, mods_dir, log);
    s.brain_menu.set_settings_file(menu_settings_path());
    s.brain_menu.set_hosting_file(hosting_path());
    s.brain_menu.set_join_request_file(join_request_path());
    s.brain_menu.set_default_directory(kDefaultPsyNetDirectory);
    s.brain_menu.set_on_leave_session([&s] { s.gamemode.reset_session(); });
    s.brain_menu.configure(cfg, [&s, log, tell, picked](const CoopConfig& choice) {
        picked(choice);
        apply_session_config(s, choice);
        return start_session(s, choice, log, tell);
    });
    if (is_session_mode(cfg)) {
        start_session(s, cfg, log, tell);
    } else if (is_menu_mode(cfg)) {
        // The shared brain opens the panel that was picked, and has one door only
        if (!uses_shared_brain()) tell("[multiplayer] Walk to a door to host or join");
    } else {
        tell("[multiplayer] Standby mode (set mode = host, client or menu in brain-tumbler.ini)");
    }
}

// Turns multiplayer off in a game that goes on: leaves the room, and forgets the menus, mods and rules. The platform
// puts its own changes to the game back. MultiplayerSwitch loads the start menu afterwards.
template <typename Runtime, typename Hud>
void stop_multiplayer(Runtime& s, Hud& hud) {
    stop_first_person(s.adapter, first_person());
    s.net.leave_at_main_menu(s.adapter); // does nothing without a room
    s.net.stop();
    s.gamemode.reset_session();
    s.mods.shutdown();
    s.discord.shutdown();
    renew(s.brain_menu);
    renew(s.overlay);
    s.hotkeys = {};
    s.gamemode_fx = {};
    log_tag().set(NetworkRole::Disconnected);
    overlay_mouse().set_capturing(false);
    pad_input().set_listening(false);
    hud.set_status_line({});
    hud.set_mode_panel({});
    hud.set_roster_lines({}, false);
    hud.set_chat_overlay({});
    hud.set_quick_menu({});
}

} // namespace psycoop
