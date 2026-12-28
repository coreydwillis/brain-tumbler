#pragma once

// The rules players can read during a game (the F2 menu's Read the Rules, or /rules), and the short
// pop-up the host can show. Works the same for the host and guests.
//
// Values come from the rules in use, so a new rule in menu_rules() or mode_settings() shows up by
// itself. Only how_to_play() is written by hand. Change it when a mode plays differently.

#include "core/config.h"
#include "mods/gamemode_manager.h"
#include "net/network_manager.h"
#include "ui/hosting_file.h"
#include "ui/menu_rules.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace psycoop {

struct RuleRow {
    std::string text;
    std::string badge; // the value at the right
    std::string about; // shown above the list while the row is picked
    std::string group; // the title above a row that starts a group
};

struct RuleTab {
    std::string tab;   // the name on the tab
    std::string about; // shown when the picked row has nothing to say
    std::vector<RuleRow> rows;
};

inline std::string rules_text(const CoopNetworkManager& net, const char* key) {
    const auto v = net.session().global_sync_table().get(key);
    return v && std::holds_alternative<std::string>(*v) ? std::get<std::string>(*v) : std::string();
}

// The rules everyone is playing with now, including what a chaos rule changed
inline CoopConfig rules_in_use(const CoopNetworkManager& net, const GameModeManager& gm) {
    CoopConfig cfg;
    cfg.gamemode = rules_text(net, "gamemode");
    cfg.unlock_all_powers = net.unlock_all_powers();
    cfg.unlock_all_items = net.unlock_all_items();
    cfg.free_roam_override = net.free_roam_override();
    cfg.coop_revive = net.coop_revive();
    cfg.revive_sec = net.revive_sec();
    cfg.shared_healing = net.shared_healing();
    cfg.friendly_fire = net.friendly_fire();
    cfg.player_collision = net.player_collision();
    cfg.one_hit_ko = net.one_hit_ko();
    cfg.enemies_attack = net.enemies_attack();
    cfg.attack_passive_animals = net.attack_passive_animals();
    cfg.peaceful_aggressive_animals = net.peaceful_aggressive_animals();
    cfg.enemy_damage_pct = net.enemy_damage_pct();
    cfg.enemy_health_pct = net.enemy_health_pct();
    cfg.enemy_speed_pct = net.enemy_speed_pct();
    cfg.gravity_pct = net.gravity_pct();
    cfg.player_speed_pct = net.player_speed_pct();
    cfg.player_scale_pct = net.player_scale_pct();
    for (std::size_t i = 0; i < kSharedOptionCount; ++i) cfg.*shared_options()[i].flag = net.shared_option(i);

    const GameModeManager::HostRules host = gm.host_rules(net);
    cfg.hide_time_sec = static_cast<int>(host.rules.hide_time_sec);
    cfg.round_time_sec = static_cast<int>(host.rules.round_time_sec);
    cfg.caught_join_seekers = host.rules.caught_join_seekers;
    cfg.initial_seekers = host.rules.initial_seekers;
    cfg.seeker_start_map = host.rules.seeker_start_map;
    cfg.score_goal = static_cast<int>(host.rules.score_goal);
    cfg.auto_start_players = host.rules.auto_start_players;
    cfg.round_break_sec = host.rules.round_break_sec;
    for (std::size_t i = 0; i < host.settings.size(); ++i) {
        cfg.mode_settings[GameModeManager::mode_settings()[i].key] = host.settings[i];
    }
    return cfg;
}

// Rules that say how the group plays. How the room is run, how a story starts, and where the host saves, aren't.
inline bool is_player_rule(const MenuRule& r) {
    const std::string key = r.key;
    return std::string(rule_group(r)) != "HOST" && key != "coop_save_slot" && key != "show_story_intro" && key != "wait_for_players";
}

// "Shared Lives (0 Is Unlimited)" as "Shared Lives"
inline std::string rule_label(const MenuRule& r) {
    const std::string label = r.label;
    return label.substr(0, label.find(" (0 "));
}

// A rule's value in words, with its unit
inline std::string rule_badge(const MenuRule& r, const CoopConfig& cfg) {
    const std::string value = rule_value(r, cfg);
    const std::string label = r.label;
    if (r.setting) {
        // What the label says 0 means: "(0 Is Never)" is NEVER
        if (const std::size_t at = label.find(" (0 "); at != std::string::npos && value == "0") {
            std::string zero = label.substr(at + 4, label.size() - at - 5);
            if (zero.rfind("Is ", 0) == 0) zero.erase(0, 3);
            for (char& c : zero) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            return zero;
        }
        for (const auto& def : GameModeManager::mode_settings()) {
            if (std::string(def.key) != r.setting || std::string(def.unit) != " units") continue;
            return mode_setting_text(std::strtof(value.c_str(), nullptr) / 100.0f) + " m"; // 100 units are a metre
        }
    }
    const std::string shown = rule_shown(r, cfg);
    if (shown != value) return shown;
    const std::string key = r.key; // a value that isn't one of the menu's choices
    if (key.size() > 4 && key.compare(key.size() - 4, 4, "_pct") == 0) return value + "%";
    if (key.size() > 4 && key.compare(key.size() - 4, 4, "_sec") == 0) return value + " s";
    return shown;
}

// The normal rules for this mode, to tell what the host changed
inline CoopConfig normal_rules(const CoopConfig& in_use) {
    CoopConfig normal;
    normal.gamemode = in_use.gamemode;
    reset_rules(normal, in_use.gamemode);
    // These modes turn friendly fire on for each round and put it back after
    for (const char* id : {"floor_is_lava", "battle_royale", "capture_brain", "king_of_the_mind", "keep_away"}) {
        if (in_use.gamemode == id) normal.friendly_fire = in_use.friendly_fire;
    }
    return normal;
}

inline std::string play_time(int sec) {
    if (sec < 60) return std::to_string(sec) + " seconds";
    return std::to_string(sec / 60) + (sec % 60 < 10 ? ":0" : ":") + std::to_string(sec % 60);
}

// How the mode works with the rules in use, a sentence a line. Empty for a mode without any, whose
// one-line description is shown instead.
inline std::vector<std::string> how_to_play(const CoopConfig& cfg) {
    const std::string& mode = cfg.gamemode;
    const auto set = [&](const char* key) {
        const auto it = cfg.mode_settings.find(key);
        return it == cfg.mode_settings.end() ? 0.0f : it->second;
    };
    const auto num = [&](const char* key) { return mode_setting_text(set(key)); };
    const std::string time = play_time(cfg.round_time_sec);
    const std::string goal = "First to " + std::to_string(cfg.score_goal) + " points wins, or the most after " + time + ".";
    const char* teams = "Red plays against blue. A team's points count together.";
    const std::string revive = cfg.revive_sec <= 0 ? std::string("If you go down, a teammate who walks up to you revives you.")
        : "If you go down, a teammate has to stay close for " + std::to_string(cfg.revive_sec) +
          (cfg.revive_sec == 1 ? " second." : " seconds.");
    std::vector<std::string> out;

    if (mode == "coop") {
        out = {"Play the story together. Progress and items are shared.",
               "You can split up, or go to a teammate from the F2 menu."};
        if (cfg.coop_revive) out.push_back(revive);
    } else if (mode == "freeroam") {
        out = {"There's nothing to win. Explore any map with every power.",
               "Anyone can vote for a mode, and the host can start one."};
        if (!cfg.enemies_attack) out.push_back("Enemies leave you alone.");
    } else if (mode == "boss_rush") {
        int picked = 0;
        for (const auto& def : GameModeManager::mode_settings()) {
            const bool a_boss = def.mode == GameMode::BossRush && def.min == 0.0f && def.max == 1.0f;
            picked += a_boss && set(def.key) > 0.5f ? 1 : 0;
        }
        if (picked == 0) picked = GameModeManager::kBossRushStageCount; // none picked plays them all
        const int count = static_cast<int>(set("boss_count"));
        const int lives = static_cast<int>(set("boss_lives"));
        out = {"Beat the bosses as a team, one after another."};
        out.push_back(count < picked ? "Each run picks " + std::to_string(count) + " of " + std::to_string(picked) + " bosses at random."
                      : picked == 1  ? std::string("A run is one boss.")
                                     : "A run is " + std::to_string(picked) + " bosses.");
        out.push_back(lives == 0   ? std::string("There's no limit on how often you can be knocked out.")
                      : lives == 1 ? std::string("The team has one life. A knockout ends the run.")
                                   : "The team shares " + std::to_string(lives) + " lives. Each knockout takes one.");
        if (cfg.coop_revive) out.push_back(revive);
    } else if (mode == "hide_and_seek") {
        out = {"Hiders get " + play_time(cfg.hide_time_sec) + " to hide while Seekers wait.",
               "Seekers catch hiders by touching them.",
               cfg.caught_join_seekers ? "Caught hiders become Seekers." : "Caught hiders are out until the next round.",
               "Seekers win by catching everyone within " + time + "."};
        if (set("hide_censors") > 0.5f) out.push_back("Seekers look like Censors.");
        if (set("hide_sight") > 0.0f) {
            out.push_back("Every " + num("hide_sight") + " seconds, Seekers see where a random hider is.");
        }
    } else if (mode == "figment_hunt") {
        out = {"Everyone starts together after the countdown.",
               "Pick up figments and other collectibles for points.",
               "Rarer things, like baggage and vaults, are worth more.", goal};
        if (set("hunt_maps") > 0.5f) out.push_back("Each new round moves to a random map.");
    } else if (mode == "king_of_the_mind") {
        out = {"Stand in the golden beacon to score.",
               "If a rival stands in it too, nobody scores.",
               "Hits push other players but don't hurt, so shove them out.",
               "It moves every " + num("koth_move") + " seconds. Follow the radar.", goal};
        if (set("koth_teams") > 0.5f) out.push_back(teams);
    } else if (mode == "mental_race") {
        const int laps = std::max(1, static_cast<int>(set("race_laps")));
        out = {"Everyone starts together after the countdown.",
               "Go through the checkpoints in order. Follow the radar.",
               laps == 1 ? std::string("First through the last checkpoint wins.") : "First to finish " + std::to_string(laps) + " laps wins.",
               "Then the others have 20 seconds to finish for a place.",
               "After " + play_time(cfg.round_time_sec * laps) + ", the best score wins."};
        if (set("race_air") >= 1.0f) out.push_back("The checkpoints float. Levitation helps you reach them.");
    } else if (mode == "keep_away") {
        out = {"Touch the crown to take it. You score while you hold it.",
               "Touch whoever has it to steal it, or knock them out.",
               "Right after a steal, it's safe for a moment."};
        if (set("crown_step") > 0.0f) out.push_back("Stealing it pays more the longer they've had it.");
        out.push_back(goal);
        if (set("crown_teams") > 0.5f) out.push_back(teams);
    } else if (mode == "floor_is_lava") {
        out = {"Lava rises in waves. Get up high before each one.",
               "If you're below the lava when it's bright, you're out.",
               "Hits push other players, so you can knock them in.",
               "The last one standing wins."};
    } else if (mode == "freeze_tag") {
        out = {cfg.initial_seekers == 1 ? std::string("One Tagger freezes the others by touching them.")
                                        : std::to_string(cfg.initial_seekers) + " Taggers freeze the others by touching them.",
               "With more than " + std::to_string(5 * std::max(1, cfg.initial_seekers)) + " players, there are more Taggers.",
               "Taggers wait 8 seconds while the others run.",
               "Touch a frozen teammate to thaw them.",
               "Taggers win when everyone is frozen at once.",
               "The others win if someone is still free after " + time + "."};
    } else if (mode == "hot_potato") {
        out = {"One player has a bomb. Run into someone to pass it on.",
               "Whoever has it when it goes off is out.",
               "The first fuse is " + num("potato_fuse") + " seconds" + (set("potato_shrink") > 0.0f ? ", and they get shorter." : "."),
               "The last one standing wins."};
    } else if (mode == "battle_royale") {
        const int hits = static_cast<int>(set("br_hits"));
        out = {"You drop in from the sky. Steer to where you want to land.",
               hits == 0   ? std::string("Fight the others. If you're knocked out, you're out.")
               : hits == 1 ? std::string("One hit puts you out. Hits don't hurt.")
                           : std::to_string(hits) + " hits put you out. Hits don't hurt.",
               "Stay in the golden zone. It shrinks, and outside it hurts."};
        if (set("br_teams") > 0.5f) {
            out.push_back("Red plays against blue. The last team standing wins.");
        } else {
            out.push_back("The last one standing wins.");
        }
    } else if (mode == "capture_brain") {
        const int brains = static_cast<int>(set("brain_goal"));
        out = {"Red plays against blue. Each team has a brain in a jar.",
               "Take the other team's brain and carry it to your jar.",
               "Touch a thief to send your brain home.",
               (brains == 1 ? std::string("One brain wins") : "First to " + std::to_string(brains) + " brains wins") +
                   (brains == 1 ? "." : ", or the most after " + time + "."),
               "If it's a tie, the next brain wins."};
    } else if (mode == "scavenger_hunt") {
        out = {num("scav_items") + " items are spread over the maps around camp.",
               "Everyone starts at the Campgrounds after the countdown.",
               "Everyone finds their own, so nobody can take yours.",
               "The panel shows which maps you haven't finished.",
               "First to find them all wins."};
    } else if (mode == "web_busters") {
        out = {"It's in first person, and everyone has the Cobweb Duster.",
               "Aim at a cobweb and hold the left mouse button.",
               "With a controller, look with the right stick and dust with RT.",
               "Each web counts once. New ones turn up somewhere else.",
               "The most webs after " + time + " wins.",
               "On a tie, it's whoever got to that number first."};
    }
    return out;
}

// how_to_play(), or the mode's one-line description when it has none, such as a mod's mode
inline std::vector<std::string> how_to_play(const CoopNetworkManager& net, const GameModeManager& gm, const CoopConfig& cfg) {
    std::vector<std::string> out = how_to_play(cfg);
    // The host can still start a full run by hand
    const auto full = net.session().global_sync_table().get("bossFullRun");
    const bool full_run = gm.round_state(net) != RoundState::Waiting && full && std::holds_alternative<bool>(*full) && std::get<bool>(*full);
    if (cfg.gamemode == "boss_rush" && !rules_text(net, "playlistMode").empty() && !full_run) {
        out[0] = "Beat the boss as a team.";
        out[1] = "In the Party Playlist it's one random boss, with 10 minutes to beat it.";
    }
    if (!out.empty()) return out;
    if (cfg.gamemode.rfind("mod_", 0) == 0) { // "Name: what to do", from the host
        const std::string brief = rules_text(net, "modeBrief");
        const std::string name = gm.mode_label(net) + ": ";
        const std::string text = brief.rfind(name, 0) == 0 ? brief.substr(name.size()) : brief;
        if (text.find_first_not_of(" \t") != std::string::npos) return {text};
        return {"This mod doesn't say how to play."};
    }
    for (const auto& m : gm.list_modes(net)) {
        if (m.id == cfg.gamemode) return {m.blurb};
    }
    return {"The host hasn't said how this mode works."};
}

// Silly and random rules that aren't in menu_rules()
inline std::vector<RuleRow> random_rules(const CoopNetworkManager& net, const GameModeManager& gm, bool only_changed) {
    std::vector<RuleRow> out;
    const std::string chaos = rules_text(net, "chaosMutator"); // "NAME (what it does)"
    if (!chaos.empty() || !only_changed) {
        const std::size_t at = chaos.find(" (");
        std::string about = "Silly rules for everyone. The host picks them, or the group votes.";
        if (at != std::string::npos) about = chaos.substr(at + 2, chaos.size() - at - 3);
        out.push_back({"Chaos Rules", chaos.empty() ? "OFF" : chaos.substr(0, at), about, ""});
    }
    const auto vote = net.session().global_sync_table().get("chaosVote");
    const bool voting = vote && std::holds_alternative<bool>(*vote) && std::get<bool>(*vote);
    if (voting || !only_changed) {
        out.push_back({"Vote for Chaos Rules", voting ? "ON" : "OFF", "After each round, everyone picks the next one's silly rules.", ""});
    }
    const std::string playlist = rules_text(net, "playlistMode");
    if (!playlist.empty() || !only_changed) {
        out.push_back({"Party Playlist", playlist.empty() ? "OFF" : playlist,
                       playlist == "CHAOS" ? "A random mode and random chaos rules every round." : "Plays one random party mode after another.", ""});
    }
    const int wins = gm.host_rules(net).rules.match_wins;
    if (wins > 0 || !only_changed) {
        out.push_back({"Win the Match", wins > 0 ? "FIRST TO " + std::to_string(wins) : "OFF", "How many rounds win the match.", ""});
    }
    return out;
}

// Everything the host changed from the normal rules
inline std::vector<RuleRow> changed_rules(const CoopNetworkManager& net, const GameModeManager& gm, const CoopConfig& cfg) {
    std::vector<RuleRow> out = random_rules(net, gm, true);
    const CoopConfig normal = normal_rules(cfg);
    for (const auto& r : menu_rules()) {
        if (!is_player_rule(r) || !rule_applies(r, cfg.gamemode) || rule_value(r, cfg) == rule_value(r, normal)) continue;
        out.push_back({rule_label(r), rule_badge(r, cfg), "Normally " + rule_badge(r, normal) + ". " + rule_help(r), ""});
    }
    return out;
}

// The whole rules screen
inline std::vector<RuleTab> game_rules(const CoopNetworkManager& net, const GameModeManager& gm) {
    const CoopConfig cfg = rules_in_use(net, gm);
    RuleTab how{"HOW TO PLAY", "How " + gm.mode_label(net) + " works.", {}};
    for (const auto& line : how_to_play(net, gm, cfg)) how.rows.push_back({line, "", "", ""});
    how.rows.front().group = "HOW IT WORKS";
    std::vector<RuleRow> random = random_rules(net, gm, false);
    random.front().group = "RANDOM RULES AND MATCH";
    how.rows.insert(how.rows.end(), random.begin(), random.end());

    RuleTab changed{"CHANGED", "What the host changed from the normal rules.", changed_rules(net, gm, cfg)};
    if (changed.rows.empty()) changed.rows.push_back({"Nothing. These are the normal rules.", "", "", ""});

    RuleTab mode{"THIS MODE", "Settings for " + gm.mode_label(net) + " only.", {}};
    RuleTab everyone{"EVERYONE", "Rules for every mode.", {}};
    std::string last_group;
    for (const auto& r : menu_rules()) {
        if (!is_player_rule(r) || !rule_applies(r, cfg.gamemode)) continue;
        const std::string group = rule_group(r);
        const bool own = group == "THIS MODE";
        (own ? mode : everyone).rows.push_back({rule_label(r), rule_badge(r, cfg), rule_help(r), own || group == last_group ? "" : group});
        if (!own) last_group = group;
    }
    if (mode.rows.empty()) mode.rows.push_back({"This mode has no settings of its own.", "", "", ""});
    return {how, changed, mode, everyone};
}

// Splits text into lines of at most `width` characters, at spaces
inline std::vector<std::string> wrap_rules_text(const std::string& text, std::size_t width) {
    std::vector<std::string> out;
    std::string line;
    std::size_t at = 0;
    while (at < text.size()) {
        const std::size_t end = std::min(text.find(' ', at), text.size());
        const std::string word = text.substr(at, end - at);
        at = end + 1;
        if (word.empty()) continue;
        if (!line.empty() && line.size() + 1 + word.size() > width) {
            out.push_back(line);
            line.clear();
        }
        line += (line.empty() ? "" : " ") + word;
    }
    if (!line.empty()) out.push_back(line);
    return out;
}

inline constexpr std::size_t kPopupWidth = 40;       // characters
inline constexpr std::size_t kPopupHowRows = 9;
inline constexpr std::size_t kPopupChangedRows = 4;

// The pop-up's rows: how the mode works, then what the host changed. Kept short.
inline std::vector<RuleRow> popup_rows(const CoopNetworkManager& net, const GameModeManager& gm) {
    const CoopConfig cfg = rules_in_use(net, gm);
    std::vector<RuleRow> out;
    for (const auto& line : how_to_play(net, gm, cfg)) {
        const auto lines = wrap_rules_text(line, kPopupWidth);
        if (!out.empty() && out.size() + lines.size() > kPopupHowRows) break; // whole sentences only
        for (std::size_t i = 0; i < lines.size() && out.size() < kPopupHowRows; ++i) out.push_back({(i ? "  " : "") + lines[i], "", "", ""});
    }
    std::vector<RuleRow> changed = changed_rules(net, gm, cfg);
    if (changed.empty()) return out;
    const std::size_t more = changed.size() > kPopupChangedRows ? changed.size() - (kPopupChangedRows - 1) : 0;
    if (more) changed.resize(kPopupChangedRows - 1);
    if (more) changed.push_back({"And " + std::to_string(more) + " more", "", "", ""});
    changed.front().group = "CHANGED BY THE HOST";
    out.insert(out.end(), changed.begin(), changed.end());
    return out;
}

// Decides when the rules pop-up is on screen: when a player joins, when the mode changes, when a round
// starts with other rules than the ones shown last, and when the host shows it to everyone.
class RulesPopup {
public:
    static constexpr float kShowSec = 15.0f;
    static constexpr float kSettleSec = 1.5f; // the host's settings arrive up to a second after the mode

    bool visible() const { return left_sec_ > 0.0f && !held_; }
    void dismiss() { left_sec_ = 0.0f; }

    // `ready` is false while the player couldn't read it: loading, in a cutscene or in another menu.
    void tick(const CoopNetworkManager& net, const GameModeManager& gm, bool ready, float dt) {
        const std::string mode = rules_text(net, "gamemode");
        if (net.role() == NetworkRole::Disconnected || !net.is_connected() || mode.empty()) {
            *this = RulesPopup{};
            return;
        }
        held_ = !ready;
        const std::int64_t shown = net.rules_shown();
        const RoundState round = gm.round_state(net);
        const bool playing = round == RoundState::Hiding || round == RoundState::Active;
        if (mode != mode_) {
            // The host showing it before this player joined isn't for them
            joining_ = mode_.empty();
            mode_ = mode;
            wait_sec_ = kSettleSec;
            left_sec_ = 0.0f;
        }
        const bool asked = shown != host_shown_ && !joining_;
        host_shown_ = shown;
        const bool started = playing && !playing_;
        playing_ = playing;
        if (asked) {
            wait_sec_ = 0.0f;
            show(net, gm);
        } else if (started && wait_sec_ <= 0.0f && net.rules_popup() && signature(net, gm) != signature_) {
            show(net, gm);
        }
        if (!ready) return;
        if (wait_sec_ > 0.0f) {
            wait_sec_ -= dt;
            if (wait_sec_ > 0.0f) return;
            joining_ = false;
            signature_ = signature(net, gm);
            // The story and the Hangout have nothing to learn unless the host changed something
            const bool relaxed = mode == "coop" || mode == "freeroam";
            if (net.rules_popup() && (!relaxed || !signature_.empty())) left_sec_ = kShowSec;
            return;
        }
        left_sec_ = std::max(0.0f, left_sec_ - dt);
    }

private:
    static std::string signature(const CoopNetworkManager& net, const GameModeManager& gm) {
        std::string out;
        for (const auto& r : changed_rules(net, gm, rules_in_use(net, gm))) out += r.text + "=" + r.badge + ";";
        return out;
    }
    void show(const CoopNetworkManager& net, const GameModeManager& gm) {
        signature_ = signature(net, gm);
        left_sec_ = kShowSec;
    }

    std::string mode_;
    std::string signature_; // the changed rules when it was last shown
    std::int64_t host_shown_ = 0;
    float wait_sec_ = 0.0f;
    float left_sec_ = 0.0f;
    bool playing_ = false;
    bool joining_ = false;
    bool held_ = false;
};

} // namespace psycoop
