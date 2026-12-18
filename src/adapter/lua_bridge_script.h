#pragma once

// Shared Lua 4.0 helper script, HUD status-line formatter, and gamemode hook
// used identically by Linux (LD_PRELOAD), macOS (DYLD_INSERT_LIBRARIES), and
// Windows (dinput8.dll) adapters.

#include "mods/character_registry.h"
#include "mods/gamemode_manager.h"
#include "net/network_manager.h"

#include <algorithm>
#include <string>
#include <vector>

namespace psycoop {

inline std::string escape_lua_single_quoted_str(const std::string& s, std::size_t max_len = 200) {
    std::string out;
    out.reserve(std::min(s.size(), max_len) + 8);
    std::size_t count = 0;
    for (unsigned char uc : s) {
        if (count >= max_len) break;
        if (uc == '\0') continue;
        if (uc == '\n' || uc == '\r' || uc == '\t') {
            out.push_back(' ');
            ++count;
            continue;
        }
        if (uc < 0x20 || uc == 0x7F) continue; // Strip ASCII control characters
        const char c = static_cast<char>(uc);
        if (c == '\\' || c == '\'') out.push_back('\\');
        out.push_back(c);
        ++count;
    }
    return out;
}

inline bool is_valid_level_code(const std::string& code) {
    if (code.empty() || code.size() > 16) return false;
    for (unsigned char c : code) {
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        (c >= '0' && c <= '9') || c == '_';
        if (!ok) return false;
    }
    return true;
}

// GetCurrentAnimName(Global.player) returns bare filenames like "listen.jan" or "run.jan",
// whereas LoadAnim() requires the full packfile path ("anims/dartnew/listen.jan").
// Strictly validates characters and rejects path traversal ("..").
inline std::string normalize_raz_anim_path(const std::string& raw_anim) {
    if (raw_anim.empty() || raw_anim.size() > 128) return {};
    if (raw_anim.find("..") != std::string::npos) return {};
    std::string clean;
    clean.reserve(raw_anim.size());
    for (unsigned char c : raw_anim) {
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '-' ||
                        c == '.' || c == '/' || c == '\\';
        if (!ok) return {};
        clean.push_back(static_cast<char>(c));
    }
    if (clean.find('/') != std::string::npos || clean.find('\\') != std::string::npos) {
        return escape_lua_single_quoted_str(clean, 144);
    }
    return escape_lua_single_quoted_str("anims/dartnew/" + clean, 144);
}

inline GameMode parse_gamemode_name(const std::string& name) {
    if (name == "hide_and_seek") return GameMode::HideAndSeek;
    if (name == "tag") return GameMode::Tag;
    return GameMode::Coop;
}

inline std::string build_coop_status_line(const CoopNetworkManager& net, const GameModeManager& gm) {
    if (net.role() == NetworkRole::Disconnected) {
        return "PSYCOOPDX | STANDBY";
    }
    int count = 0;
    for (const auto& p : net.session().network_players()) {
        if (p.connected) ++count;
    }
    const auto& me = net.session().network_players()[net.local_global_index()];
    const std::string lvl = me.level_code.empty() ? "MENU" : me.level_code;

    std::string mode_suffix;
    if (auto gm_val = net.session().global_sync_table().get("gamemode");
        gm_val && std::holds_alternative<std::string>(*gm_val)) {
        const std::string& mode = std::get<std::string>(*gm_val);
        if (mode == "hide_and_seek") {
            const RoundState rs = gm.round_state(net);
            std::string timer_str;
            if (auto tv = net.session().global_sync_table().get("timer");
                tv && std::holds_alternative<std::int64_t>(*tv)) {
                timer_str = " " + std::to_string(std::get<std::int64_t>(*tv)) + "s";
            }
            if (rs == RoundState::Hiding) mode_suffix = " | H&S:HIDING" + timer_str;
            else if (rs == RoundState::Active) mode_suffix = " | H&S:SEEK" + timer_str;
            else if (rs == RoundState::Ended) mode_suffix = " | H&S:OVER";
            else mode_suffix = " | H&S:WAIT";
        } else if (mode == "tag") {
            std::string it_name = "?";
            const auto& players = net.session().network_players();
            for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
                if (!players[i].connected) continue;
                auto v = net.session().player_sync_table(i).get("isSeeker");
                if (v && std::holds_alternative<bool>(*v) && std::get<bool>(*v)) {
                    it_name = players[i].display_name;
                    break;
                }
            }
            mode_suffix = " | TAG IT:" + it_name;
        }
    }

    if (net.role() == NetworkRole::Host) {
        return "PSYCOOPDX | HOST UDP:" + std::to_string(net.local_port()) +
               " | " + std::to_string(count) + "/16 | " + lvl + mode_suffix;
    }
    if (!net.is_connected()) {
        return "PSYCOOPDX | CONNECTING... | " + lvl;
    }
    return "PSYCOOPDX | ONLINE | " + std::to_string(count) + "/16 | " + lvl + mode_suffix;
}

inline std::vector<std::string> build_coop_roster_lines(const CoopNetworkManager& net, const GameModeManager& gm) {
    std::vector<std::string> lines;
    lines.push_back("--- PLAYERS (HOLD TAB / F9 TO TOGGLE) ---");
    const auto& players = net.session().network_players();
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (!players[i].connected) continue;
        const auto& p = players[i];
        const auto& cdef = CharacterRegistry::find_by_id(p.character);
        std::string row = "#" + std::to_string(i + 1) + " " + p.display_name +
                          " [" + cdef.short_name + "] @ " + (p.level_code.empty() ? "MENU" : p.level_code);
        if (p.is_server_host) row += " [HOST]";
        else if (p.is_area_host) row += " [AREA]";
        auto seeker = net.session().player_sync_table(i).get("isSeeker");
        if (seeker && std::holds_alternative<bool>(*seeker) && std::get<bool>(*seeker)) {
            row += (gm.round_state(net) != RoundState::Waiting) ? " [SEEKER]" : " [IT]";
        }
        lines.push_back(row);
    }
    lines.push_back("HOTKEYS: F6=CHAR  F7=TP TO HOST  F8=SUMMON(HOST)  F9/TAB=ROSTER");
    return lines;
}

struct CoopHotkeyState {
    bool prev_f6 = false;
    bool prev_f7 = false;
    bool prev_f8 = false;
    bool prev_f9 = false;
    bool roster_pinned = false;

    // Returns true if the roster overlay should currently be displayed (TAB held or F9 toggled)
    bool process(bool f6_down, bool f7_down, bool f8_down, bool f9_down, bool tab_down,
                 CoopNetworkManager& net, EngineAdapter& adapter) {
        if (f6_down && !prev_f6) {
            net.cycle_local_character(adapter);
        }
        if (f7_down && !prev_f7) {
            net.teleport_to_teammate(adapter);
        }
        if (f8_down && !prev_f8) {
            net.summon_all_to_local_level(adapter);
        }
        if (f9_down && !prev_f9) {
            roster_pinned = !roster_pinned;
        }
        prev_f6 = f6_down;
        prev_f7 = f7_down;
        prev_f8 = f8_down;
        prev_f9 = f9_down;
        return roster_pinned || tab_down;
    }
};

inline std::vector<std::string> split_pipe_delimited(const std::string& csv) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start < csv.size()) {
        const std::size_t bar = csv.find('|', start);
        const std::string item = (bar == std::string::npos) ? csv.substr(start) : csv.substr(start, bar - start);
        if (!item.empty()) {
            out.push_back(item);
        }
        if (bar == std::string::npos) break;
        start = bar + 1;
    }
    return out;
}

// Parses newline-delimited world event records produced by Lua:
//   "<kind>|<scope>|<key>|<value>|<is_num>"
// where kind is "S" (SavedVar), "GA" (GoalActivate), "GD" (GoalDeactivate), or "SM" (EntityMessage).
inline std::vector<WorldEvent> parse_world_events_wire(const std::string& wire) {
    std::vector<WorldEvent> out;
    std::size_t pos = 0;
    while (pos < wire.size()) {
        const std::size_t nl = wire.find('\n', pos);
        const std::string line = (nl == std::string::npos) ? wire.substr(pos) : wire.substr(pos, nl - pos);
        if (!line.empty()) {
            std::vector<std::string> parts;
            std::size_t s = 0;
            for (int field = 0; field < 4; ++field) {
                const std::size_t bar = line.find('|', s);
                if (bar == std::string::npos) break;
                parts.push_back(line.substr(s, bar - s));
                s = bar + 1;
            }
            if (parts.size() == 4) {
                parts.push_back(line.substr(s));
                WorldEvent ev{};
                if (parts[0] == "S") ev.kind = WorldEventKind::SavedVar;
                else if (parts[0] == "GA") ev.kind = WorldEventKind::GoalActivate;
                else if (parts[0] == "GD") ev.kind = WorldEventKind::GoalDeactivate;
                else if (parts[0] == "SM") ev.kind = WorldEventKind::EntityMessage;
                else {
                    if (nl == std::string::npos) break;
                    pos = nl + 1;
                    continue;
                }
                ev.scope = parts[1];
                ev.key = parts[2];
                ev.value = parts[3];
                ev.is_number = (parts[4] == "1");
                if (!ev.key.empty()) {
                    out.push_back(std::move(ev));
                }
            }
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    return out;
}

inline std::string format_apply_world_event_lua(const WorldEvent& ev) {
    const char* kind_code = "S";
    if (ev.kind == WorldEventKind::GoalActivate) kind_code = "GA";
    else if (ev.kind == WorldEventKind::GoalDeactivate) kind_code = "GD";
    else if (ev.kind == WorldEventKind::EntityMessage) kind_code = "SM";
    return std::string("__psycoop_apply_world_event('") + kind_code + "', '" +
           escape_lua_single_quoted_str(ev.scope, 32) + "', '" +
           escape_lua_single_quoted_str(ev.key, 96) + "', '" +
           escape_lua_single_quoted_str(ev.value, 128) + "', " +
           (ev.is_number ? "1" : "0") + ")";
}

// Applies Hide & Seek seeker freeze (PausePlayerControls) and Seeker/IT red psychic aura
// across Linux, macOS, and Windows.
inline void tick_gamemode_effects(const CoopNetworkManager& net,
                                  const GameModeManager& gm,
                                  EngineAdapter& adapter,
                                  bool& controls_paused_state) {
    if (!net.is_connected()) {
        if (controls_paused_state) {
            controls_paused_state = false;
            adapter.set_local_controls_paused(false);
        }
        return;
    }

    std::string mode = "coop";
    if (auto v = net.session().global_sync_table().get("gamemode");
        v && std::holds_alternative<std::string>(*v)) {
        mode = std::get<std::string>(*v);
    }

    auto is_seeker = [&net](std::uint8_t idx) {
        auto v = net.session().player_sync_table(idx).get("isSeeker");
        return v && std::holds_alternative<bool>(*v) && std::get<bool>(*v);
    };

    const bool should_freeze = (mode == "hide_and_seek") &&
                               (gm.round_state(net) == RoundState::Hiding) &&
                               is_seeker(net.local_global_index());
    if (should_freeze != controls_paused_state) {
        controls_paused_state = should_freeze;
        adapter.set_local_controls_paused(should_freeze);
    }

    if (mode == "hide_and_seek" || mode == "tag") {
        const auto& players = net.session().network_players();
        for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
            if (i == net.local_global_index() || !players[i].connected) continue;
            adapter.set_remote_puppet_seeker(i, is_seeker(i));
        }
    }
}

// Host-side auto-bootstrap for Hide & Seek / Tag rounds once 2+ players join
inline void tick_host_gamemode_automation(CoopNetworkManager& net,
                                          GameModeManager& gm,
                                          EngineAdapter& adapter,
                                          const std::string& configured_mode,
                                          bool& auto_started) {
    if (net.role() != NetworkRole::Host || auto_started) {
        return;
    }
    if (configured_mode != "hide_and_seek" && configured_mode != "tag") {
        return;
    }

    const auto& players = net.session().network_players();
    const std::string& host_lvl = players[0].level_code;
    if (host_lvl.empty()) return;

    int connected_count = 0;
    int same_level_count = 0;
    for (const auto& p : players) {
        if (!p.connected) continue;
        ++connected_count;
        if (p.level_code == host_lvl) ++same_level_count;
    }

    if (configured_mode == "tag" && connected_count >= 2) {
        auto_started = true;
        gm.set_mode(net, GameMode::Tag);
        net.session().player_sync_table(0).set("isSeeker", true);
        net.send_chat("Tag started! " + players[0].display_name + " is IT!");
    } else if (configured_mode == "hide_and_seek" && same_level_count >= 2) {
        auto_started = true;
        gm.start_hide_and_seek(net, &adapter, host_lvl, 15.0f, 180.0f);
    }
}

// Lua 4.0 helper script shared by Linux, macOS, and Windows adapters.
// Uses only Lua 4.0 syntax (no # length operator, while loops, verified Psychonauts C-API).
constexpr const char* kSharedLuaHelperBootstrap = R"lua(
if not __psycoop_helpers_loaded then
    __psycoop_helpers_loaded = 1
    __psycoop_puppets = {}
    __psycoop_puppet_anims = {}
    __psycoop_puppet_names = {}
    __psycoop_puppet_raz_rig = {}
    __psycoop_puppet_idle_anim = {}
    __psycoop_puppet_move_anim = {}
    __psycoop_puppet_last_x = {}
    __psycoop_puppet_last_z = {}
    __psycoop_puppet_seeker = {}
    __psycoop_local_avatar = nil
    __psycoop_local_avatar_raz_rig = 0
    __psycoop_local_avatar_anim = ""
    __psycoop_local_avatar_idle_anim = ""
    __psycoop_local_avatar_move_anim = ""
    __psycoop_prev_px = 0
    __psycoop_prev_pz = 0
    __psycoop_pending_spawn_slot = 0
    __psycoop_spawn_delay = 0
    __psycoop_collected_csv = ""
    __psycoop_remote_collecting = 0
    __psycoop_world_events_csv = ""
    __psycoop_remote_event = 0
    __psycoop_sent_world_events = {}
    __psycoop_level = ""
    __psycoop_anim = ""
    __psycoop_px = 0
    __psycoop_py = 0
    __psycoop_pz = 0
    __psycoop_rx = 0
    __psycoop_ry = 0
    __psycoop_rz = 0
    __psycoop_hp = 100
    __psycoop_rank = 0
    __psycoop_arrowheads = 0
    __psycoop_powers = 0
    if __psycoop_keep_cutscenes == nil then __psycoop_keep_cutscenes = 1 end
    __psycoop_skipped_cs_log = {}
    __psycoop_hud_msgs = {}
    __psycoop_hud_ticks = {}

    -- Returns 1 for essential gameplay transitions (doors, teleporters, respawns, deaths)
    -- that must NEVER be blocked even in Open-World Free-Roam mode.
    function __psycoop_is_gameplay_transition_cs(name)
        if not name or name == "" or not strfind or not strlower then return 0 end
        local n = strlower(name)
        if strfind(n, "respawn", 1, 1) or strfind(n, "death", 1, 1) or strfind(n, "exitscene", 1, 1)
           or strfind(n, "teleport", 1, 1) or strfind(n, "door", 1, 1) or strfind(n, "portal", 1, 1)
           or strfind(n, "warp", 1, 1) or strfind(n, "enterlevel", 1, 1) or strfind(n, "leavelevel", 1, 1)
           or strfind(n, "bacon", 1, 1) or strfind(n, "treestump", 1, 1) then
            return 1
        end
        return 0
    end

    function __psycoop_suppress_story_cs(sName)
        local key = sName or "unnamed"
        if type(sName) == "string" and sName ~= "" then
            local flag = "b" .. sName .. "Played"
            if saved and saved.Global then saved.Global[flag] = 1 end
            if saved and saved.CA then saved.CA[flag] = 1 end
            if Global and Global.save then Global:save(flag, 1) end
        end
        if not __psycoop_skipped_cs_log[key] then
            __psycoop_skipped_cs_log[key] = 1
            if GamePrint then GamePrint('[psycoopdx] Open-world skipped cutscene: ' .. key) end
        end
    end

    -- Hooks PlayVideo and the active level's Global.cutsceneScript methods.
    -- In Story Co-op (__psycoop_keep_cutscenes == 1), every hook passes straight through untouched.
    -- In Open-World mode (__psycoop_keep_cutscenes == 0), story cutscenes & videos are cleanly bypassed.
    function __psycoop_install_cutscene_hooks()
        if PlayVideo and not __psycoop_orig_playvideo then
            __psycoop_orig_playvideo = PlayVideo
            function PlayVideo(a1, a2, a3, a4)
                if __psycoop_keep_cutscenes == 0 then
                    if GamePrint then GamePrint('[psycoopdx] Open-world skipped video: ' .. (a1 or '')) end
                    return
                end
                return __psycoop_orig_playvideo(a1, a2, a3, a4)
            end
        end

        if Global and Global.cutsceneScript and not Global.cutsceneScript.__psycoop_cs_hooked then
            local cs = Global.cutsceneScript
            cs.__psycoop_cs_hooked = 1

            if cs.runCutscene then
                cs.__psycoop_orig_runCutscene = cs.runCutscene
                cs.runCutscene = function(self, sName, a2, a3, a4, a5, a6)
                    if __psycoop_keep_cutscenes == 0 and __psycoop_is_gameplay_transition_cs(sName) == 0 then
                        __psycoop_suppress_story_cs(sName)
                        return
                    end
                    return self.__psycoop_orig_runCutscene(self, sName, a2, a3, a4, a5, a6)
                end
            end
            if cs.runCutsceneWithSettings then
                cs.__psycoop_orig_runCutsceneWithSettings = cs.runCutsceneWithSettings
                cs.runCutsceneWithSettings = function(self, sName, a2, a3, a4, a5, a6)
                    if __psycoop_keep_cutscenes == 0 and __psycoop_is_gameplay_transition_cs(sName) == 0 then
                        __psycoop_suppress_story_cs(sName)
                        return
                    end
                    return self.__psycoop_orig_runCutsceneWithSettings(self, sName, a2, a3, a4, a5, a6)
                end
            end
            if cs.xRunCutsceneWithSettings then
                cs.__psycoop_orig_xRunCutsceneWithSettings = cs.xRunCutsceneWithSettings
                cs.xRunCutsceneWithSettings = function(self, sName, a2, a3, a4, a5, a6)
                    if __psycoop_keep_cutscenes == 0 and __psycoop_is_gameplay_transition_cs(sName) == 0 then
                        __psycoop_suppress_story_cs(sName)
                        return
                    end
                    return self.__psycoop_orig_xRunCutsceneWithSettings(self, sName, a2, a3, a4, a5, a6)
                end
            end
            if cs.playCutscene then
                cs.__psycoop_orig_playCutscene = cs.playCutscene
                cs.playCutscene = function(self, sName, a2, a3, a4, a5, a6)
                    if __psycoop_keep_cutscenes == 0 and __psycoop_is_gameplay_transition_cs(sName) == 0 then
                        __psycoop_suppress_story_cs(sName)
                        return
                    end
                    return self.__psycoop_orig_playCutscene(self, sName, a2, a3, a4, a5, a6)
                end
            end
            if cs.playVideo then
                cs.__psycoop_orig_playVideo = cs.playVideo
                cs.playVideo = function(self, a1, a2, a3, a4)
                    if __psycoop_keep_cutscenes == 0 then
                        if GamePrint then GamePrint('[psycoopdx] Open-world skipped cutscene video: ' .. (a1 or '')) end
                        return
                    end
                    return self.__psycoop_orig_playVideo(self, a1, a2, a3, a4)
                end
            end
        end
    end

    -- Hook native CollectiblePickedUp(entity) to capture Figments, PSI Cards, PSI Markers,
    -- Scavenger Hunt items, Emotional Baggage, Vaults, and Cobwebs for real-time co-op sync.
    if CollectiblePickedUp and not __psycoop_orig_collectible then
        __psycoop_orig_collectible = CollectiblePickedUp
        function CollectiblePickedUp(ent)
            if __psycoop_remote_collecting == 0 and ent and ent.Name and ent.Name ~= "" then
                if __psycoop_collected_csv == "" then
                    __psycoop_collected_csv = ent.Name
                else
                    __psycoop_collected_csv = __psycoop_collected_csv .. "|" .. ent.Name
                end
            end
            return __psycoop_orig_collectible(ent)
        end
    end

    function __psycoop_clean_field(s)
        if not s then return "" end
        local t = tostring(s)
        if gsub then
            t = gsub(t, "|", " ")
            t = gsub(t, "\n", " ")
            t = gsub(t, "\r", " ")
        end
        return t
    end

    function __psycoop_queue_world_event(kind, scope, key, val, isNum)
        if not key or key == "" then return end
        local cs = __psycoop_clean_field(scope)
        local ck = __psycoop_clean_field(key)
        local cv = __psycoop_clean_field(val)
        local numStr = "0"
        if isNum == 1 then numStr = "1" end
        local line = kind .. "|" .. cs .. "|" .. ck .. "|" .. cv .. "|" .. numStr
        if __psycoop_sent_world_events[line] then return end
        __psycoop_sent_world_events[line] = 1
        if __psycoop_world_events_csv == "" then
            __psycoop_world_events_csv = line
        else
            __psycoop_world_events_csv = __psycoop_world_events_csv .. "\n" .. line
        end
    end

    function __psycoop_is_local_only_save_key(k)
        if type(k) ~= "string" or k == "" then return 1 end
        if k == "lastSubLevel" or k == "playerRespawnPointName" or k == "bLoadedFromMainMenu"
           or k == "bLoadedFromSavedGame" or k == "bFord2ScavengerProxPlayed"
           or k == "bPlayedCrazyFordIntro" or k == "bSaveGame" or k == "NextEncouragement"
           or k == "NeedRankIncrement" or k == "PsiBallColor" or k == "bUsedSalts"
           or k == "GoalBlingQueue" or k == "rank" or k == "maxHealth" or k == "psiHealth"
           or k == "maxLives" or k == "dartLives" or k == "arrowheads"
           or k == "numUnredeemedPsitanium" or k == "psiBlastMaxAmmo" or k == "psiBlastAmmo"
           or k == "confusionMaxAmmo" or k == "confusionAmmo" or k == "figmentPoints"
           or k == "cardsInInv" or k == "coresInInv" or k == "websInInv"
           or k == "cardsRedeemed" or k == "cobwebsRedeemed" or k == "totalBrainsHeld"
           or k == "totalBrainsRedeemed" or k == "numUnredeemedScavengerHuntItems"
           or k == "numRedeemedScavengerHuntItems" or k == "totalVaults" or k == "baggageMatched"
           or k == "PSImarkers" or k == "PSIChallengeCards" or k == "PSIChallengeCores"
           or k == "cobwebs" or k == "figmentsFromLevel" or k == "totalFigments"
           or k == "brainsFromLevel" or k == "vaultCountFromLevel" or k == "scavItemsFromLevel"
           or k == "EmotionalBaggageSolved" or k == "figmentPointsFromEntireLevel"
           or k == "vaultsFromEntireLevel" or k == "cobwebsFromEntireLevel" then
            return 1
        end
        if strfind and (strfind(k, "InstaHintFord", 1, 1) or strfind(k, "Respawn", 1, 1)
           or strfind(k, "SplineFigmentTVSize", 1, 1)) then
            return 1
        end
        return 0
    end

    function __psycoop_is_synced_world_msg(msg)
        if type(msg) ~= "string" then return 0 end
        if msg == "Open" or msg == "OpenDoor" or msg == "Close" or msg == "Unlock"
           or msg == "Activate" or msg == "Deactivate" or msg == "Switch" or msg == "Toggle"
           or msg == "LowerBridge" or msg == "RaiseBridge" or msg == "Die" or msg == "Death"
           or msg == "Kill" or msg == "Shatter" or msg == "Explode" or msg == "Break"
           or msg == "Destroyed" or msg == "Collected" or msg == "VaultOpened" then
            return 1
        end
        return 0
    end

    function __psycoop_call_exact(fn, args)
        local n = args.n or 0
        if n == 0 then return fn()
        elseif n == 1 then return fn(args[1])
        elseif n == 2 then return fn(args[1], args[2])
        elseif n == 3 then return fn(args[1], args[2], args[3])
        elseif n == 4 then return fn(args[1], args[2], args[3], args[4])
        elseif n == 5 then return fn(args[1], args[2], args[3], args[4], args[5])
        elseif n == 6 then return fn(args[1], args[2], args[3], args[4], args[5], args[6])
        else return fn(args[1], args[2], args[3], args[4], args[5], args[6], args[7]) end
    end

    function __psycoop_snapshot_level_saved(domain)
        if type(domain) ~= "string" or domain == "" or not next then return end
        local root = saved or (Global and (Global._saved or Global.saved))
        if type(root) ~= "table" then return end
        local dkey = domain
        if strupper then dkey = strupper(domain) end
        local tbl = root[dkey] or root[domain]
        if type(tbl) ~= "table" then return end
        local k, v = next(tbl, nil)
        while k ~= nil do
            if __psycoop_is_local_only_save_key(k) == 0 then
                local vt = type(v)
                if vt == "number" or (vt == "string" and strlen and strlen(v) <= 96) then
                    local isN = 0
                    if vt == "number" then isN = 1 end
                    __psycoop_queue_world_event("S", dkey, k, v, isN)
                end
            end
            k, v = next(tbl, k)
        end
    end

    function __psycoop_install_world_event_hooks()
        if Global then
            if Global.save and not Global.__psycoop_orig_save then
                Global.__psycoop_orig_save = Global.save
                Global.save = function(...)
                    local res = __psycoop_call_exact(Global.__psycoop_orig_save, arg)
                    local varName = arg[2]
                    local val = arg[3]
                    local domain = arg[4]
                    if __psycoop_remote_event == 0 and __psycoop_is_local_only_save_key(varName) == 0 then
                        local vt = type(val)
                        if vt == "number" or (vt == "string" and strlen and strlen(val) <= 96) then
                            local sc = domain
                            if not sc or sc == "" then
                                sc = __psycoop_level or ""
                                if strsub and strlen and strlen(sc) >= 2 then
                                    sc = strsub(sc, 1, 2)
                                end
                            end
                            local isN = 0
                            if vt == "number" then isN = 1 end
                            __psycoop_queue_world_event("S", sc, varName, val, isN)
                        end
                    end
                    return res
                end
            end
            if Global.saveGlobal and not Global.__psycoop_orig_saveGlobal then
                Global.__psycoop_orig_saveGlobal = Global.saveGlobal
                Global.saveGlobal = function(...)
                    local res = __psycoop_call_exact(Global.__psycoop_orig_saveGlobal, arg)
                    local varName = arg[2]
                    local val = arg[3]
                    if __psycoop_remote_event == 0 and __psycoop_is_local_only_save_key(varName) == 0 then
                        local vt = type(val)
                        if vt == "number" or (vt == "string" and strlen and strlen(val) <= 96) then
                            local isN = 0
                            if vt == "number" then isN = 1 end
                            __psycoop_queue_world_event("S", "Global", varName, val, isN)
                        end
                    end
                    return res
                end
            end
            if Global.goalManager then
                local gm = Global.goalManager
                if gm.activate and not gm.__psycoop_orig_activate then
                    gm.__psycoop_orig_activate = gm.activate
                    gm.activate = function(...)
                        local orig = (arg[1] and arg[1].__psycoop_orig_activate) or (Global and Global.goalManager and Global.goalManager.__psycoop_orig_activate)
                        local res = nil
                        if orig then res = __psycoop_call_exact(orig, arg) end
                        local goalName = arg[2]
                        if __psycoop_remote_event == 0 and type(goalName) == "string" and goalName ~= "" then
                            __psycoop_queue_world_event("GA", "", goalName, "", 0)
                        end
                        return res
                    end
                end
                if gm.deactivate and not gm.__psycoop_orig_deactivate then
                    gm.__psycoop_orig_deactivate = gm.deactivate
                    gm.deactivate = function(...)
                        local orig = (arg[1] and arg[1].__psycoop_orig_deactivate) or (Global and Global.goalManager and Global.goalManager.__psycoop_orig_deactivate)
                        local res = nil
                        if orig then res = __psycoop_call_exact(orig, arg) end
                        local goalName = arg[2]
                        if __psycoop_remote_event == 0 and type(goalName) == "string" and goalName ~= "" then
                            __psycoop_queue_world_event("GD", "", goalName, "", 0)
                        end
                        return res
                    end
                end
            end
        end
        if SendMessage and not __psycoop_orig_send_message then
            __psycoop_orig_send_message = SendMessage
            SendMessage = function(...)
                local target = arg[2]
                local msg = arg[3]
                if __psycoop_remote_event == 0 and __psycoop_is_synced_world_msg(msg) == 1 then
                    local tname = nil
                    if target and target ~= (Global and Global.player) then
                        if type(target) == "table" and type(target.Name) == "string" then
                            tname = target.Name
                        elseif type(target) == "string" then
                            tname = target
                        end
                    end
                    if tname and tname ~= "" and tname ~= "Dart" and tname ~= "Global" then
                        if not (strfind and strfind(tname, "PsyCoop", 1, 1)) then
                            local lvl = __psycoop_level or ""
                            if lvl ~= "" then
                                __psycoop_queue_world_event("SM", lvl, tname, msg, 0)
                            end
                        end
                    end
                end
                return __psycoop_call_exact(__psycoop_orig_send_message, arg)
            end
        end
    end

    function __psycoop_apply_world_event(kind, scope, key, val, isNum)
        if not key or key == "" then return end
        __psycoop_remote_event = 1
        if kind == "S" then
            local v = val
            if isNum == 1 and tonumber then
                local nv = tonumber(val)
                if nv ~= nil then v = nv end
            end
            if Global then
                if scope == "Global" then
                    if Global.saveGlobal then Global:saveGlobal(key, v) end
                elseif scope ~= "" then
                    if Global.save then Global:save(key, v, scope) end
                else
                    if Global.save then Global:save(key, v) end
                end
                if GamePrint then
                    GamePrint('[psycoopdx] World sync[' .. (scope or '') .. ']: ' .. key .. ' = ' .. tostring(v))
                end
            end
        elseif kind == "GA" then
            if Global and Global.goalManager and Global.goalManager.activate then
                Global.goalManager:activate(key)
                if GamePrint then GamePrint('[psycoopdx] World sync goal+: ' .. key) end
            end
        elseif kind == "GD" then
            if Global and Global.goalManager and Global.goalManager.deactivate then
                Global.goalManager:deactivate(key)
                if GamePrint then GamePrint('[psycoopdx] World sync goal-: ' .. key) end
            end
        elseif kind == "SM" then
            if FindScriptObject and SendMessage and val ~= "" then
                local tgt = FindScriptObject(key)
                if tgt then
                    local sender = (Global and Global.player) or tgt
                    SendMessage(sender, tgt, val, "")
                    if GamePrint then GamePrint('[psycoopdx] World sync msg: ' .. key .. ' -> ' .. val) end
                end
            end
        end
        __psycoop_remote_event = 0
    end

    function __psycoop_mark_collected(name)
        if not name or name == "" or not FindScriptObject then return end
        local obj = FindScriptObject(name)
        if not obj then return end
        __psycoop_remote_collecting = 1
        if CollectiblePickedUp then
            CollectiblePickedUp(obj)
        end
        if obj.killSelf then
            obj:killSelf()
        elseif KillScript then
            KillScript(obj)
        end
        __psycoop_remote_collecting = 0
    end

    function __psycoop_set_controls_paused(paused)
        if PausePlayerControls then
            PausePlayerControls(paused)
        end
    end

    function __psycoop_set_puppet_seeker(id, isSeeker)
        local puppet = __psycoop_puppets[id]
        if not puppet then return end
        if __psycoop_puppet_seeker[id] == isSeeker then return end
        __psycoop_puppet_seeker[id] = isSeeker
        if isSeeker == 1 then
            if EnableAuras then EnableAuras(1) end
            if SetEntityAuraColor then SetEntityAuraColor(puppet, 1.0, 0.12, 0.12, 1.0) end
        else
            if SetEntityAuraColor then SetEntityAuraColor(puppet, 0.0, 0.0, 0.0, 0.0) end
        end
    end

    function __psycoop_hud_msg(text)
        local i = 4
        while i > 1 do
            __psycoop_hud_msgs[i] = __psycoop_hud_msgs[i - 1]
            __psycoop_hud_ticks[i] = __psycoop_hud_ticks[i - 1]
            i = i - 1
        end
        __psycoop_hud_msgs[1] = text
        __psycoop_hud_ticks[1] = 240
        if GamePrint then
            GamePrint(text)
        end
    end

    function __psycoop_draw_hud()
        if not DrawText or not Global or not Global.player or not GetPosition then return end
        local px, py, pz = GetPosition(Global.player)
        if not px then return end
        local i = 1
        while i <= 4 do
            local t = __psycoop_hud_ticks[i]
            local m = __psycoop_hud_msgs[i]
            if t and t > 0 and m then
                DrawText(px, py + 220 - (i - 1) * 28, pz, m, 1.0)
                __psycoop_hud_ticks[i] = t - 1
            end
            i = i + 1
        end
    end

    function __psycoop_set_ent_visible(ent, vis)
        if not ent then return end
        if SetEntityVisible then SetEntityVisible(ent, vis) end
        if SetEntityFlag and ENTITY_VISIBLE then SetEntityFlag(ent, ENTITY_VISIBLE, vis) end
        if vis == 0 and ent.makeInvisible then
            ent:makeInvisible()
        elseif vis == 1 and ent.makeVisible then
            ent:makeVisible()
        end
    end

    function __psycoop_make_visual_only(ent)
        if not ent then return end
        if SetPhysics then SetPhysics(ent, 0) end
        if SetVelocity then SetVelocity(ent, 0, 0, 0) end
        if SetPhysicsFlag then
            if PHYSICS_COLLIDEE then SetPhysicsFlag(ent, PHYSICS_COLLIDEE, 0) end
            if PHYSICS_COLLIDER then SetPhysicsFlag(ent, PHYSICS_COLLIDER, 0) end
            if PHYSICS_APPLYGRAVITY then SetPhysicsFlag(ent, PHYSICS_APPLYGRAVITY, 0) end
            if PHYSICS_CHECKTRIGGERS then SetPhysicsFlag(ent, PHYSICS_CHECKTRIGGERS, 0) end
        end
        if SetEntityFlag then
            if ENTITY_CANNOTBESTOODON then SetEntityFlag(ent, ENTITY_CANNOTBESTOODON, 1) end
            if ENTITY_CAMERA_ALPHA then SetEntityFlag(ent, ENTITY_CAMERA_ALPHA, 0) end
        end
        if SetEntityCollideSphere then SetEntityCollideSphere(ent, 0) end
        if SetEntityCollideIgnoreEntity and Global and Global.player then
            SetEntityCollideIgnoreEntity(ent, Global.player, 1)
            SetEntityCollideIgnoreEntity(Global.player, ent, 1)
        end
    end

    function __psycoop_warp_to_level(levelCode)
        if not Global or not LoadNewLevel or not levelCode or levelCode == "" then return end
        if Global.prepareNewGame then Global:prepareNewGame() end
        if not saved then saved = {} end
        if not saved.Global then saved.Global = {} end
        saved.Global.bLoadedFromMainMenu = 1
        if __psycoop_keep_cutscenes == 0 then
            if not saved.CA then saved.CA = {} end
            saved.CA.bFord2ScavengerProxPlayed = 1
            saved.CA.bPlayedCrazyFordIntro = 1
            if Global.save then
                Global:save('bFord2ScavengerProxPlayed', 1, 'CA')
                Global:save('bPlayedCrazyFordIntro', 1, 'CA')
            end
        end
        LoadNewLevel(levelCode)
    end

    function __psycoop_apply_spawn_offset(slot)
        if not slot or slot < 1 then return end
        __psycoop_pending_spawn_slot = slot
        __psycoop_spawn_delay = 20
    end

    function __psycoop_teleport_local(x, y, z)
        if Global and Global.player and SetPosition then
            SetPosition(Global.player, x, y, z)
            if SetVelocity then SetVelocity(Global.player, 0, 0, 0) end
        end
    end

    -- Classifies Raz's live animation name into locomotion (1) vs idle (0) for NPC retargeting.
    -- Uses Lua 4.0 strfind() (string library wasn't namespaced under string.* until Lua 5.0).
    function __psycoop_is_moving_anim(animName)
        if not animName or animName == "" or not strfind or not strlower then return 0 end
        local a = strlower(animName)
        if strfind(a, "walk", 1, 1) or strfind(a, "run", 1, 1) or strfind(a, "jump", 1, 1)
           or strfind(a, "fall", 1, 1) or strfind(a, "creep", 1, 1) or strfind(a, "climb", 1, 1)
           or strfind(a, "grind", 1, 1) or strfind(a, "swim", 1, 1) or strfind(a, "balloon", 1, 1)
           or strfind(a, "cartwheel", 1, 1) or strfind(a, "roll", 1, 1) then
            return 1
        end
        return 0
    end

    -- Safe local playable character swap:
    -- Never calls LoadNewPlayerMesh() on NPC meshes (EPlayerEntity::SetupMesh requires
    -- DartNew hatRoot_1 / PackRootJ_1 skeletons and crashes on NPCs). Instead, spawns a
    -- physics-disabled visual avatar carrying the real character .plb (when packed in the
    -- current level) and hides Raz's mesh, or falls back to a signature color tint on Raz.
    function __psycoop_set_local_char(meshPath, fallbackMeshPath, usesRazRig, r, g, b, idleAnim, moveAnim, fallbackIdleAnim)
        __psycoop_local_char_applied = 0
        if not Global or not Global.player then return end
        if __psycoop_local_avatar then
            if KillScript then KillScript(__psycoop_local_avatar) end
            __psycoop_local_avatar = nil
            __psycoop_local_avatar_raz_rig = 0
            __psycoop_local_avatar_anim = ""
            __psycoop_local_avatar_idle_anim = ""
            __psycoop_local_avatar_move_anim = ""
        end

        if usesRazRig == 1 and meshPath == 'characters/dartnew.plb' then
            __psycoop_set_ent_visible(Global.player, 1)
            if SetEntityColor then SetEntityColor(Global.player, r, g, b) end
            __psycoop_local_char_applied = 1
            return
        end

        if SpawnScript and LoadMesh and meshPath and meshPath ~= "" then
            local avatar = SpawnScript('Global.OtherEntities.Mover', 'PsyCoopLocalAvatar')
            if not avatar then
                avatar = SpawnScript('Global.Props.Geometry', 'PsyCoopLocalAvatar')
            end
            if avatar then
                __psycoop_make_visual_only(avatar)
                local loaded_path = nil
                if LoadMesh(avatar, meshPath) then
                    loaded_path = meshPath
                elseif fallbackMeshPath and fallbackMeshPath ~= "" and LoadMesh(avatar, fallbackMeshPath) then
                    loaded_path = fallbackMeshPath
                end
                if loaded_path then
                    __psycoop_make_visual_only(avatar)
                    __psycoop_local_avatar_raz_rig = usesRazRig
                    __psycoop_local_avatar_anim = ""
                    __psycoop_local_avatar_idle_anim = idleAnim or ""
                    __psycoop_local_avatar_move_anim = moveAnim or ""
                    if usesRazRig == 1 then
                        if AttachKnapsackToPlayer then AttachKnapsackToPlayer(avatar) end
                        if LoadAnim then LoadAnim(avatar, 'anims/dartnew/standstill.jan', 0.0, 1) end
                    elseif LoadAnim then
                        if idleAnim and idleAnim ~= "" and LoadAnim(avatar, idleAnim, 0.1, 1) then
                            __psycoop_local_avatar_anim = idleAnim
                        elseif fallbackIdleAnim and fallbackIdleAnim ~= "" and LoadAnim(avatar, fallbackIdleAnim, 0.1, 1) then
                            __psycoop_local_avatar_anim = fallbackIdleAnim
                            __psycoop_local_avatar_idle_anim = fallbackIdleAnim
                        end
                    end
                    __psycoop_set_ent_visible(Global.player, 0)
                    __psycoop_local_avatar = avatar
                    __psycoop_local_char_applied = 1
                    if GamePrint then GamePrint('[psycoopdx] Local avatar loaded: ' .. loaded_path) end
                    return
                else
                    if KillScript then KillScript(avatar) end
                end
            end
        end

        -- Fallback when .plb isn't in this level's .ppf pack: keep full animated Raz with signature tint
        __psycoop_set_ent_visible(Global.player, 1)
        if SetEntityColor then SetEntityColor(Global.player, r, g, b) end
        __psycoop_local_char_applied = 1
        if GamePrint then GamePrint('[psycoopdx] Local character using tinted Raz fallback for ' .. meshPath) end
    end

    function __psycoop_poll_local()
        __psycoop_install_cutscene_hooks()
        __psycoop_install_world_event_hooks()
        __psycoop_draw_hud()
        if GetCurrentLevelName then
            __psycoop_level = GetCurrentLevelName() or ""
        end
        if __psycoop_level == "" and saved and saved.ST and saved.ST.lastSubLevel then
            __psycoop_level = saved.ST.lastSubLevel
        end
        if Global and Global.player then
            local p = Global.player
            if GetPosition then
                local x, y, z = GetPosition(p)
                if x then
                    __psycoop_px, __psycoop_py, __psycoop_pz = x, y, z
                    if __psycoop_local_avatar and SetPosition then
                        SetPosition(__psycoop_local_avatar, x, y, z)
                    end
                end
            end
            if GetOrientation then
                local rx, ry, rz = GetOrientation(p)
                if rx then
                    __psycoop_rx, __psycoop_ry, __psycoop_rz = rx, ry, rz
                    if __psycoop_local_avatar and SetOrientation then
                        SetOrientation(__psycoop_local_avatar, rx, ry, rz)
                    end
                end
            end
            if __psycoop_pending_spawn_slot and __psycoop_pending_spawn_slot > 0 then
                local in_cs = (Global.cutsceneScript and Global.cutsceneScript.cutscenePlaying == 1)
                if not in_cs then
                    if __psycoop_spawn_delay and __psycoop_spawn_delay > 0 then
                        __psycoop_spawn_delay = __psycoop_spawn_delay - 1
                    elseif GetPosition and SetPosition then
                        local x, y, z = GetPosition(p)
                        if x and (x ~= 0 or y ~= 0 or z ~= 0) then
                            local fx, fy, fz = 0, 0, 1
                            if GetEntityForwardVector then
                                local gx, gy, gz = GetEntityForwardVector(p)
                                if gx and (gx ~= 0 or gz ~= 0) then
                                    fx, fz = gx, gz
                                end
                            end
                            local slot = __psycoop_pending_spawn_slot
                            local parity = slot
                            while parity > 2 do parity = parity - 2 end
                            local side_sign = 1
                            if parity == 2 then side_sign = -1 end
                            local row = 1
                            local rem = slot
                            while rem > 2 do
                                rem = rem - 2
                                row = row + 1
                            end
                            local dist_fwd = 160 + (row - 1) * 90
                            local dist_side = side_sign * 110
                            local sx, sz = fz, -fx
                            SetPosition(p, x + fx * dist_fwd + sx * dist_side, y + 15, z + fz * dist_fwd + sz * dist_side)
                            if GetOrientation and SetOrientation then
                                local rx, ry, rz = GetOrientation(p)
                                if ry then
                                    local ny = ry + 180
                                    if ny >= 360 then ny = ny - 360 end
                                    SetOrientation(p, rx, ny, rz)
                                end
                            end
                            if SetVelocity then SetVelocity(p, 0, 0, 0) end
                            __psycoop_pending_spawn_slot = 0
                            if GamePrint then GamePrint('[psycoopdx] Applied co-op formation spawn offset for slot #' .. slot) end
                        end
                    end
                end
            end
            if __psycoop_local_avatar then
                local in_cs = (Global.cutsceneScript and Global.cutsceneScript.cutscenePlaying == 1)
                if in_cs then
                    __psycoop_set_ent_visible(__psycoop_local_avatar, 0)
                    __psycoop_set_ent_visible(p, 1)
                else
                    __psycoop_set_ent_visible(__psycoop_local_avatar, 1)
                    __psycoop_set_ent_visible(p, 0)
                end
                if SetVelocity then
                    SetVelocity(__psycoop_local_avatar, 0, 0, 0)
                end
            end
            if GetCurrentAnimName then
                __psycoop_anim = GetCurrentAnimName(p) or ""
                if __psycoop_local_avatar and LoadAnim then
                    if __psycoop_local_avatar_raz_rig == 1 then
                        if __psycoop_anim ~= "" and __psycoop_anim ~= __psycoop_local_avatar_anim then
                            LoadAnim(__psycoop_local_avatar, 'anims/dartnew/' .. __psycoop_anim, 0.1, 1)
                            __psycoop_local_avatar_anim = __psycoop_anim
                        end
                    else
                        local dx = __psycoop_px - __psycoop_prev_px
                        local dz = __psycoop_pz - __psycoop_prev_pz
                        local moving = (__psycoop_is_moving_anim(__psycoop_anim) == 1) or ((dx * dx + dz * dz) > 4.0)
                        local target_anim = __psycoop_local_avatar_idle_anim
                        if moving and __psycoop_local_avatar_move_anim ~= "" then
                            target_anim = __psycoop_local_avatar_move_anim
                        end
                        if target_anim ~= "" and target_anim ~= __psycoop_local_avatar_anim then
                            if LoadAnim(__psycoop_local_avatar, target_anim, 0.15, 1) then
                                __psycoop_local_avatar_anim = target_anim
                            elseif target_anim == __psycoop_local_avatar_move_anim then
                                -- Move anim not packed in this level's .ppf: disable move retry for this level
                                __psycoop_local_avatar_move_anim = ""
                            end
                        end
                    end
                end
            end
            __psycoop_prev_px = __psycoop_px
            __psycoop_prev_pz = __psycoop_pz
            if p.stats then
                if p.stats.psiHealth then __psycoop_hp = p.stats.psiHealth end
                if p.stats.rank then __psycoop_rank = p.stats.rank end
                if p.stats.arrowheads then __psycoop_arrowheads = p.stats.arrowheads end
            end
            if IsPowerEnabled then
                local mask = 0
                local bitval = 1
                local b = 0
                while b < 8 do
                    if IsPowerEnabled(b) == 1 then
                        mask = mask + bitval
                    end
                    bitval = bitval * 2
                    b = b + 1
                end
                __psycoop_powers = mask
            end
        end
        if __psycoop_keep_cutscenes == 0 and Global and Global.cutsceneScript then
            local cs = Global.cutsceneScript
            if cs.cutscenePlaying == 1 then
                local active_name = cs.sCurrCutsceneName or cs.sCurrEZSceneName or cs.stateName or ""
                if __psycoop_is_gameplay_transition_cs(active_name) == 0 then
                    if GamePrint and active_name ~= "" and not __psycoop_skipped_cs_log[active_name] then
                        __psycoop_skipped_cs_log[active_name] = 1
                        GamePrint('[psycoopdx] Open-world ended active cutscene: ' .. active_name)
                    end
                    if cs.endCutscene then
                        cs:endCutscene()
                    elseif cs.skipCutscene then
                        cs:skipCutscene()
                    end
                end
            end
        end
    end

    function __psycoop_ensure_puppet(id, meshPath, fallbackMeshPath, usesRazRig, r, g, b, idleAnim, moveAnim, fallbackIdleAnim)
        __psycoop_puppet_ready = 0
        if __psycoop_puppets[id] then
            __psycoop_puppet_ready = 1
            return
        end
        if not Global or not Global.player then return end
        if SpawnScript then
            local puppet = SpawnScript('Global.OtherEntities.Mover', 'PsyCoopPuppet_' .. id)
            if not puppet then
                puppet = SpawnScript('Global.Props.Geometry', 'PsyCoopPuppet_' .. id)
            end
            if puppet then
                __psycoop_make_visual_only(puppet)

                local loaded_path = nil
                if LoadMesh and meshPath and meshPath ~= "" then
                    if LoadMesh(puppet, meshPath) then
                        loaded_path = meshPath
                    elseif fallbackMeshPath and fallbackMeshPath ~= "" and LoadMesh(puppet, fallbackMeshPath) then
                        loaded_path = fallbackMeshPath
                    end
                end

                __psycoop_puppet_anims[id] = ""
                if loaded_path then
                    __psycoop_make_visual_only(puppet)
                    __psycoop_puppet_raz_rig[id] = usesRazRig
                    __psycoop_puppet_idle_anim[id] = idleAnim or ""
                    __psycoop_puppet_move_anim[id] = moveAnim or ""
                    if usesRazRig == 1 then
                        if AttachKnapsackToPlayer then AttachKnapsackToPlayer(puppet) end
                        if LoadAnim then LoadAnim(puppet, 'anims/dartnew/standstill.jan', 0.0, 1) end
                    elseif LoadAnim then
                        if idleAnim and idleAnim ~= "" and LoadAnim(puppet, idleAnim, 0.1, 1) then
                            __psycoop_puppet_anims[id] = idleAnim
                        elseif fallbackIdleAnim and fallbackIdleAnim ~= "" and LoadAnim(puppet, fallbackIdleAnim, 0.1, 1) then
                            __psycoop_puppet_anims[id] = fallbackIdleAnim
                            __psycoop_puppet_idle_anim[id] = fallbackIdleAnim
                        end
                    end
                    if GamePrint then GamePrint('[psycoopdx] Spawned puppet #' .. id .. ' with ' .. loaded_path) end
                else
                    -- NPC mesh not packed in this level's .ppf -> fall back to common.ppf Raz + signature color tint
                    if LoadMesh then
                        LoadMesh(puppet, 'characters/dartnew.plb')
                    end
                    __psycoop_make_visual_only(puppet)
                    if AttachKnapsackToPlayer then AttachKnapsackToPlayer(puppet) end
                    if LoadAnim then LoadAnim(puppet, 'anims/dartnew/standstill.jan', 0.0, 1) end
                    if SetEntityColor then
                        SetEntityColor(puppet, r, g, b)
                    end
                    __psycoop_puppet_raz_rig[id] = 1
                    __psycoop_puppet_idle_anim[id] = ""
                    __psycoop_puppet_move_anim[id] = ""
                    if GamePrint then GamePrint('[psycoopdx] Spawned puppet #' .. id .. ' with tinted Raz fallback for ' .. meshPath) end
                end

                __psycoop_puppets[id] = puppet
                __psycoop_puppet_ready = 1
            end
        end
    end

    function __psycoop_set_puppet_name(id, name)
        __psycoop_puppet_names[id] = name
    end

    function __psycoop_update_puppet(id, x, y, z, rx, ry, rz, animName)
        local puppet = __psycoop_puppets[id]
        if not puppet then
            __psycoop_puppet_missing = 1
            return
        end
        __psycoop_puppet_missing = 0
        if SetPosition then SetPosition(puppet, x, y, z) end
        if SetOrientation then SetOrientation(puppet, rx, ry, rz) end
        if SetVelocity then SetVelocity(puppet, 0, 0, 0) end
        if LoadAnim then
            if __psycoop_puppet_raz_rig[id] == 1 then
                if animName and animName ~= "" and animName ~= __psycoop_puppet_anims[id] then
                    LoadAnim(puppet, animName, 0.1, 1)
                    __psycoop_puppet_anims[id] = animName
                end
            else
                local lx = __psycoop_puppet_last_x[id] or x
                local lz = __psycoop_puppet_last_z[id] or z
                local dx = x - lx
                local dz = z - lz
                local moving = (__psycoop_is_moving_anim(animName) == 1) or ((dx * dx + dz * dz) > 4.0)
                local target_anim = __psycoop_puppet_idle_anim[id] or ""
                local move_anim = __psycoop_puppet_move_anim[id] or ""
                if moving and move_anim ~= "" then
                    target_anim = move_anim
                end
                if target_anim ~= "" and target_anim ~= __psycoop_puppet_anims[id] then
                    if LoadAnim(puppet, target_anim, 0.15, 1) then
                        __psycoop_puppet_anims[id] = target_anim
                    elseif target_anim == move_anim then
                        __psycoop_puppet_move_anim[id] = ""
                    end
                end
            end
        end
        __psycoop_puppet_last_x[id] = x
        __psycoop_puppet_last_z[id] = z
        local pname = __psycoop_puppet_names[id]
        if DrawText and pname and pname ~= "" then
            DrawText(x, y + 185, z, pname, 1.0)
        end
    end

    function __psycoop_despawn_puppet(id)
        local puppet = __psycoop_puppets[id]
        if puppet and KillScript then
            KillScript(puppet)
        end
        __psycoop_puppets[id] = nil
        __psycoop_puppet_anims[id] = nil
        __psycoop_puppet_names[id] = nil
        __psycoop_puppet_raz_rig[id] = nil
        __psycoop_puppet_idle_anim[id] = nil
        __psycoop_puppet_move_anim[id] = nil
        __psycoop_puppet_last_x[id] = nil
        __psycoop_puppet_last_z[id] = nil
        __psycoop_puppet_seeker[id] = nil
    end
end
)lua";

} // namespace psycoop
