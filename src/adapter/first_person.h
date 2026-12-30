#pragma once

// First person on this player's own screen: when it's on, what the mouse and controller do to it, and
// what the crosshair is on. first_person_script.h does the game's part. Web Busters is the only mode that
// asks for it so far. Another mode needs only its own line in wants_first_person().

#include "adapter/engine_adapter.h"
#include "adapter/web_punch_binding.h"
#include "mods/gamemode_manager.h"
#include "net/network_manager.h"
#include "ui/first_person_view.h"
#include "ui/overlay_mouse.h"
#include "ui/pad_input.h"

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace psycoop {

struct FirstPersonState {
    using Clock = std::chrono::steady_clock;

    bool wanted = false;   // the mode wants it
    bool on = false;       // and the game is showing it, which it isn't in a cutscene
    FirstPersonView view;
    WebPunchBinding punch;
    bool punch_attempted = false;
    Clock::time_point last{};

    // Web Busters
    std::vector<WebSpot> spots;
    std::string placed_level;      // where the game's webs were last placed, and for which round
    std::int64_t placed_round = -1;
    std::uint32_t shown = 0;       // the webs the game has been told about
    Clock::time_point placed_at{};
    int target = -1;               // the web in the crosshair
    float held_sec = 0.0f;         // how long it's been dusted
    int taken = -1;                // the web this player just dusted, hidden here until the host answers
    Clock::time_point taken_at{};
    std::string offer_level;
    std::int64_t offered_round = -1;
    std::size_t offered_count = 0;
    Clock::time_point offered_at{};
};

inline constexpr float kDustSec = 0.35f;       // how long a web is dusted
inline constexpr float kWebSize = 100.0f;      // how far from its middle the crosshair still counts
inline constexpr float kWallWebSize = 170.0f;  // for the level's own, which are bigger

// For the HUD, which draws the crosshair and turns the radar with the view
inline FirstPersonState& first_person() {
    static FirstPersonState state;
    return state;
}

inline bool wants_first_person(GameMode mode, RoundState rs) {
    return mode == GameMode::WebBusters && rs == RoundState::Active;
}

// The web the crosshair is on, or -1. The one closest to the middle of the view wins.
inline int web_in_sight(const std::vector<WebSpot>& spots, std::uint32_t up, const Vec3& eye, const Vec3& forward) {
    int best = -1;
    float least = 1.0f;
    for (std::size_t i = 0; i < spots.size() && i < 32; ++i) {
        if ((up >> i & 1u) == 0) continue;
        const Vec3 to{spots[i].pos.x - eye.x, spots[i].pos.y - eye.y, spots[i].pos.z - eye.z};
        const float ahead = to.x * forward.x + to.y * forward.y + to.z * forward.z;
        const float far2 = to.x * to.x + to.y * to.y + to.z * to.z;
        if (ahead <= 0.0f || far2 > GameModeManager::kWebReach * GameModeManager::kWebReach) continue;
        const float off = std::sqrt(std::max(0.0f, far2 - ahead * ahead));
        if (off > (spots[i].on_wall ? kWallWebSize : kWebSize)) continue;
        const float angle = off / std::max(1.0f, ahead);
        if (best >= 0 && angle >= least) continue;
        best = static_cast<int>(i);
        least = angle;
    }
    return best;
}

inline void stop_first_person(EngineAdapter& adapter, FirstPersonState& fp) {
    overlay_mouse().set_looking(false);
    if (!fp.wanted && !fp.on && fp.spots.empty()) return;
    fp.punch.restore(adapter);
    if (fp.punch.slot >= 0) return; // Retry restoration on the next frame.
    fp = FirstPersonState{};
    adapter.execute_game_lua("if __psycoop_fp_off then __psycoop_fp_off() __psycoop_webs_clear() end");
}

// Tells the host where webs can go on this map, once the map's objects are there
inline void offer_webs(CoopNetworkManager& net, EngineAdapter& adapter, FirstPersonState& fp, const std::string& level,
                       std::int64_t round, FirstPersonState::Clock::time_point now) {
    const bool trial = GameModeManager::is_web_trial_map(level);
    if (!GameModeManager::is_web_map(level) && !trial) return;
    const bool same_offer = fp.offered_round == round && fp.offer_level == level;
    if (same_offer && fp.offered_count >= GameModeManager::kMaxWebSpots) return;
    // A sparse scan can improve as the player moves or the level finishes
    // loading. Keep looking until the host selects a set.
    if (now - fp.offered_at < (same_offer ? std::chrono::milliseconds(2000) : std::chrono::milliseconds(700))) return;
    if (same_offer && !GameModeManager::web_spots(net).empty()) return;
    fp.offered_at = now;
    adapter.execute_game_lua(trial ? "if __psycoop_web_scan then __psycoop_web_scan(1) end"
                                    : "if __psycoop_web_scan then __psycoop_web_scan() end");
    const int count = std::min(adapter.read_script_number("__psycoop_web_count"), static_cast<int>(GameModeManager::kMaxWebSpots));
    if (count < 1 || (same_offer && static_cast<std::size_t>(count) <= fp.offered_count)) return;
    std::vector<WebSpot> spots;
    for (int i = 0; i < count; ++i) {
        std::array<float, 6> v{};
        for (std::size_t k = 0; k < v.size(); ++k) {
            const std::string name = "__psycoop_web_v" + std::to_string(i) + "_" + std::to_string(k);
            v[k] = static_cast<float>(adapter.read_script_number(name.c_str()));
        }
        const bool wall = v[3] > -900.0f;
        spots.push_back({Vec3{v[0], v[1], v[2]}, wall ? Vec3{v[3], v[4], v[5]} : Vec3{}, wall});
    }
    const std::size_t sent_count = GameModeManager::read_web_spots(GameModeManager::web_spots_text(spots)).size();
    if (trial && !GameModeManager::valid_web_trial_spots(spots)) return;
    if (sent_count == 0 || (same_offer && sent_count <= fp.offered_count)) return;
    GameModeManager::offer_web_spots(net, spots);
    fp.offered_round = round;
    fp.offer_level = level;
    fp.offered_count = sent_count;
}

// Puts the webs into the game, and takes them out as they go
inline void show_webs(EngineAdapter& adapter, FirstPersonState& fp, const std::string& level, std::int64_t round,
                      std::uint32_t up, FirstPersonState::Clock::time_point now) {
    // Again every few seconds, in case the script wasn't ready or the level started over
    const bool lost = !fp.spots.empty() && adapter.read_script_number("__psycoop_webs_n") == 0 &&
                      now - fp.placed_at > std::chrono::seconds(1);
    if (fp.placed_level != level || fp.placed_round != round || lost) {
        fp.placed_level = level;
        fp.placed_round = round;
        fp.placed_at = now;
        fp.shown = 0;
        adapter.execute_game_lua("if __psycoop_webs_clear then __psycoop_webs_clear() end");
        for (std::size_t i = 0; i < fp.spots.size(); ++i) {
            const WebSpot& s = fp.spots[i];
            char lua[200];
            std::snprintf(lua, sizeof(lua), "if __psycoop_webs_spot then __psycoop_webs_spot(%d, %.1f, %.1f, %.1f, %.1f, %.1f, %.1f) end",
                          static_cast<int>(i), s.pos.x, s.pos.y, s.pos.z, s.on_wall ? s.turn.x : -999.0f, s.turn.y, s.turn.z);
            adapter.execute_game_lua(lua);
        }
    }
    if (up == fp.shown) return;
    fp.shown = up;
    std::string list = ",";
    for (int i = 0; i < 32; ++i) {
        if (up >> i & 1u) list += std::to_string(i) + ",";
    }
    adapter.execute_game_lua("if __psycoop_webs_set then __psycoop_webs_set('" + list + "') end");
}

// Every frame. in_panel is while a menu or the chat has the mouse.
inline void tick_first_person(CoopNetworkManager& net, EngineAdapter& adapter, GameMode mode, RoundState rs, bool in_panel,
                              const FirstPersonOptions& options) {
    FirstPersonState& fp = first_person();
    const auto now = FirstPersonState::Clock::now();
    const std::uint8_t me = net.local_global_index();
    const std::string& level = net.session().network_players()[me].level_code;
    const auto& g = net.session().global_sync_table();
    const auto arena = g.get("arenaLevel");
    const bool here = arena && std::holds_alternative<std::string>(*arena) && std::get<std::string>(*arena) == level;
    if (!wants_first_person(mode, rs) || !here || net.is_spectating() || !net.has_player_state(me)) {
        stop_first_person(adapter, fp);
        if (mode == GameMode::WebBusters) adapter.execute_game_lua("if __psycoop_fp_unfade then __psycoop_fp_unfade() end");
        return;
    }
    const auto number = g.get("roundNumber");
    const std::int64_t round = number && std::holds_alternative<std::int64_t>(*number) ? std::get<std::int64_t>(*number) : 0;

    const auto way = [&](const char* name) {
        const std::string n = name;
        return Vec3{static_cast<float>(adapter.read_script_number((n + "x").c_str())) / 1000.0f,
                    static_cast<float>(adapter.read_script_number((n + "y").c_str())) / 1000.0f,
                    static_cast<float>(adapter.read_script_number((n + "z").c_str())) / 1000.0f};
    };
    adapter.execute_game_lua("if __psycoop_fp_ground then __psycoop_fp_ground() end");
    if (!fp.wanted) {
        fp.wanted = true;
        fp.view.set_up(way("__psycoop_fp_up_"), 1.0f);
        fp.view.face(net.latest_player_state(me).rotation_deg.y);
        fp.view.face_along(way("__psycoop_fp_body_"));
        fp.last = now;
    }
    // The game's controls menu must see the original bindings.
    if (in_panel) {
        fp.punch.restore(adapter);
        fp.punch_attempted = false;
    } else if (!fp.punch_attempted && fp.punch.slot < 0) {
        fp.punch_attempted = true;
        if (fp.punch.enable(adapter)) {
            adapter.show_hud_message(std::string("Web Busters: press ") + fp.punch.key + " to punch.");
        } else {
            adapter.show_hud_message("Web Busters: unable to assign a free punch key.");
        }
    }
    const float dt = std::clamp(std::chrono::duration<float>(now - fp.last).count(), 0.0f, 0.25f);
    fp.last = now;
    fp.view.set_up(way("__psycoop_fp_up_"), dt);

    // Movement that came in while a panel was open or the game was in a cutscene isn't for the view
    const bool look = fp.on && !in_panel;
    const LookInput mouse = overlay_mouse().take_look();
    const PadInput::Look pad = pad_input().look();
    bool dusting = false;
    if (look) {
        fp.view.mouse(mouse.dx, mouse.dy, options);
        fp.view.stick(static_cast<float>(pad.x) / 32767.0f, static_cast<float>(pad.y) / 32767.0f, dt, options);
        dusting = mouse.held || pad.trigger;
    }

    // Webs
    const auto hold = g.get("raceHold");
    const bool waiting = hold && std::holds_alternative<bool>(*hold) && std::get<bool>(*hold);
    dusting = dusting && !waiting;
    std::vector<WebSpot> spots = GameModeManager::web_spots(net);
    std::uint32_t up = 0;
    if (spots.empty()) {
        offer_webs(net, adapter, fp, level, round, now);
    } else {
        if (fp.placed_round != round) fp.taken = -1;
        fp.spots = std::move(spots);
        up = GameModeManager::webs_up(net);
        if (fp.taken >= 0 && ((up >> fp.taken & 1u) == 0 || now - fp.taken_at > std::chrono::milliseconds(1500))) fp.taken = -1;
        if (fp.taken >= 0) up &= ~(1u << fp.taken);
        show_webs(adapter, fp, level, round, up, now);
    }
    const Vec3 eye{static_cast<float>(adapter.read_script_number("__psycoop_fp_x")), static_cast<float>(adapter.read_script_number("__psycoop_fp_y")),
                   static_cast<float>(adapter.read_script_number("__psycoop_fp_z"))};
    const Vec3 f = fp.view.forward();
    const int target = fp.on && !waiting ? web_in_sight(fp.spots, up, eye, f) : -1;
    if (target != fp.target || !dusting) fp.held_sec = 0.0f;
    fp.target = target;
    float reach = 0.0f;
    if (target >= 0) {
        const Vec3& at = fp.spots[static_cast<std::size_t>(target)].pos;
        reach = std::sqrt((at.x - eye.x) * (at.x - eye.x) + (at.y - eye.y) * (at.y - eye.y) + (at.z - eye.z) * (at.z - eye.z));
        if (dusting) fp.held_sec += dt;
        if (fp.held_sec >= kDustSec) {
            GameModeManager::claim_web(net, target);
            adapter.play_sound_cue("Cobweb");
            fp.taken = target;
            fp.taken_at = now;
            fp.held_sec = 0.0f;
            fp.target = -1;
        }
    }

    // The camera
    const Vec3 r = fp.view.right(), a = fp.view.above(), o = fp.view.ahead(), u = fp.view.up(), cam = fp.view.camera_angles();
    char lua[512];
    std::snprintf(lua, sizeof(lua),
                  "if __psycoop_fp_frame then __psycoop_fp_frame(%.3f,%.3f,%.3f,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,"
                  "%.4f,%.4f,%.4f,%d,%.1f,%.2f) __psycoop_webs_tick() end",
                  cam.x, cam.y, cam.z, valid_look_fov(options.fov), f.x, f.y, f.z, r.x, r.y, r.z, a.x, a.y, a.z, o.x, o.y, o.z,
                  u.x, u.y, u.z, dusting ? 1 : 0, reach, std::min(1.0f, fp.held_sec / kDustSec));
    adapter.execute_game_lua(lua);
    fp.on = adapter.read_script_number("__psycoop_fp_on") == 1;
    overlay_mouse().set_looking(fp.on && !in_panel);
}

} // namespace psycoop
