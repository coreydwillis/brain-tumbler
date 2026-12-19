#pragma once

// Zero-dependency, cross-platform controller for the Interactive In-Game Chat Box,
// Slash-Command Console (F3 / OPT+3 / '/'), and Quick-Action Menu (F2 / OPT+2).
// Works identically across Linux (SDL 1.2), macOS (CoreGraphics), Windows (Win32),
// and headless C++ unit tests.

#include "adapter/engine_adapter.h"
#include "mods/character_registry.h"
#include "mods/gamemode_manager.h"
#include "mods/lua_mod_host.h"
#include "mods/world_registry.h"
#include "net/network_manager.h"
#include "ui/mode_hud_types.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <string>
#include <vector>

namespace psycoop {

struct OverlayKeySnapshot {
    bool f2 = false;
    bool f3 = false;
    bool slash = false;
    bool enter = false;
    bool escape = false;
    bool backspace = false;
    bool tab = false;
    bool up = false;
    bool down = false;
    bool left = false;
    bool right = false;
    bool shift = false;
    bool alt = false;
    bool space = false;
    bool minus = false;
    bool period = false;
    bool comma = false;
    bool quote = false;
    bool semicolon = false;
    std::array<bool, 26> letters{}; // a..z
    std::array<bool, 10> digits{};  // 0..9
};

class InGameOverlayController {
public:
    static constexpr std::size_t kMaxInputLen = 96;
    static constexpr std::size_t kMaxHistory = 16;
    static constexpr std::size_t kMaxRecentChat = 5;

    bool is_chat_open() const { return chat_open_ || password_prompt_open_; }
    bool is_menu_open() const { return menu_open_ || portal_picker_open_ || emote_wheel_open_ || char_picker_open_; }
    bool is_portal_picker_open() const { return portal_picker_open_; }
    bool is_char_picker_open() const { return char_picker_open_; }
    bool is_emote_wheel_open() const { return emote_wheel_open_; }
    bool is_password_prompt_open() const { return password_prompt_open_; }
    bool locks_controls() const { return chat_open_ || menu_open_ || portal_picker_open_ || emote_wheel_open_ || char_picker_open_ || password_prompt_open_; }
    const std::string& current_input() const { return input_; }
    int selected_menu_index() const {
        if (emote_wheel_open_) return emote_wheel_selected_;
        if (char_picker_open_) return char_picker_selected_;
        return portal_picker_open_ ? portal_selected_ : menu_selected_;
    }

    void tick(const OverlayKeySnapshot& keys,
              float dt_seconds,
              CoopNetworkManager& net,
              GameModeManager& gm,
              EngineAdapter& adapter,
              ChatOverlayState& out_chat,
              QuickMenuOverlayState& out_menu,
              LuaModHost* mods = nullptr) {
        const bool enter_pressed = keys.enter && !prev_.enter;
        const bool esc_pressed = keys.escape && !prev_.escape;

        if (net.role() == NetworkRole::Disconnected) {
            chat_open_ = false;
            menu_open_ = false;
            portal_picker_open_ = false;
            emote_wheel_open_ = false;
            char_picker_open_ = false;
            leave_confirm_armed_ = false;
            if (net.needs_password_prompt()) {
                if (!password_prompt_open_) {
                    password_prompt_open_ = true;
                    input_.clear();
                    adapter.play_sound_cue("MenuPopup");
                }
                if (esc_pressed) {
                    password_prompt_open_ = false;
                    input_.clear();
                    net.clear_password_prompt();
                    adapter.play_sound_cue("MenuCancel");
                } else if (enter_pressed) {
                    const std::string pw = trim_spaces(input_);
                    password_prompt_open_ = false;
                    input_.clear();
                    if (!pw.empty()) {
                        net.submit_retry_password(pw, adapter);
                        adapter.play_sound_cue("MenuPopup");
                    } else {
                        net.clear_password_prompt();
                        adapter.play_sound_cue("MenuCancel");
                    }
                } else {
                    handle_chat_typing(keys, dt_seconds, false, false, false, adapter, nullptr, nullptr);
                }
                prev_ = keys;
                out_chat = build_chat_state(net, mods);
                out_menu = QuickMenuOverlayState{};
                return;
            }
            password_prompt_open_ = false;
            input_.clear();
            reset_tab_cycle();
            history_cursor_ = -1;
            backspace_hold_sec_ = 0.0f;
            backspace_repeat_accum_ = 0.0f;
            prev_ = keys;
            out_chat = ChatOverlayState{};
            out_menu = QuickMenuOverlayState{};
            return;
        }
        password_prompt_open_ = false;

        const bool f2_pressed = keys.f2 && !prev_.f2;
        const bool f3_pressed = keys.f3 && !prev_.f3;
        const bool slash_pressed = !keys.alt && keys.slash && !prev_.slash;
        const bool tab_pressed = keys.tab && !prev_.tab;
        const bool up_pressed = keys.up && !prev_.up;
        const bool down_pressed = keys.down && !prev_.down;
        const bool left_pressed = keys.left && !prev_.left;
        const bool right_pressed = keys.right && !prev_.right;
        const bool space_pressed = keys.space && !prev_.space;
        const bool b_pressed = !keys.alt && keys.letters['b' - 'a'] && !prev_.letters['b' - 'a'];
        const bool e_pressed = !keys.alt && keys.letters['e' - 'a'] && !prev_.letters['e' - 'a'];
        const bool w_pressed = !keys.alt && keys.letters['w' - 'a'] && !prev_.letters['w' - 'a'];
        const bool s_pressed = !keys.alt && keys.letters['s' - 'a'] && !prev_.letters['s' - 'a'];
        const bool a_pressed = !keys.alt && keys.letters['a' - 'a'] && !prev_.letters['a' - 'a'];
        const bool d_pressed = !keys.alt && keys.letters['d' - 'a'] && !prev_.letters['d' - 'a'];

        if (chat_open_) {
            if (esc_pressed || f3_pressed) {
                chat_open_ = false;
                input_.clear();
                reset_tab_cycle();
                history_cursor_ = -1;
                adapter.play_sound_cue("MenuCancel");
            } else if (f2_pressed) {
                chat_open_ = false;
                input_.clear();
                reset_tab_cycle();
                history_cursor_ = -1;
                menu_open_ = true;
                portal_picker_open_ = false;
                menu_selected_ = 0;
                leave_confirm_armed_ = false;
                adapter.play_sound_cue("MenuPopup");
            } else if (enter_pressed) {
                submit_chat_input(net, gm, adapter, mods);
                chat_open_ = false;
                input_.clear();
                reset_tab_cycle();
                history_cursor_ = -1;
            } else {
                handle_chat_typing(keys, dt_seconds, tab_pressed, up_pressed, down_pressed, adapter, mods, &net);
            }
        } else if (portal_picker_open_) {
            const auto cat = static_cast<WorldCategory>(portal_category_);
            const auto worlds = WorldRegistry::list_by_category(cat);
            if (!worlds.empty() &&
                (portal_selected_ < 0 || portal_selected_ >= static_cast<int>(worlds.size()))) {
                portal_selected_ = 0;
            }
            int digit_pick = -1;
            if (!keys.alt) {
                for (int d = 1; d <= 9; ++d) {
                    const auto idx = static_cast<std::size_t>(d);
                    if (keys.digits[idx] && !prev_.digits[idx]) {
                        if (d - 1 < static_cast<int>(worlds.size())) {
                            digit_pick = d - 1;
                        }
                        break;
                    }
                }
            }
            if (esc_pressed || f2_pressed) {
                portal_picker_open_ = false;
                menu_open_ = false;
                adapter.play_sound_cue("MenuCancel");
            } else if (left_pressed) {
                portal_category_ = (portal_category_ + 4) % 5;
                portal_selected_ = 0;
                adapter.play_sound_cue("MenuLetterToggle");
            } else if (right_pressed) {
                portal_category_ = (portal_category_ + 1) % 5;
                portal_selected_ = 0;
                adapter.play_sound_cue("MenuLetterToggle");
            } else if (tab_pressed) {
                if (net.role() == NetworkRole::Host) {
                    portal_action_mode_ = (portal_action_mode_ + 1) % 3;
                } else {
                    portal_action_mode_ = (portal_action_mode_ == 0) ? 1 : 0;
                }
                adapter.play_sound_cue("MenuLetterToggle");
            } else if (up_pressed && !worlds.empty()) {
                portal_selected_ = (portal_selected_ + static_cast<int>(worlds.size()) - 1) %
                                   static_cast<int>(worlds.size());
                adapter.play_sound_cue("MenuLetterToggle");
            } else if (down_pressed && !worlds.empty()) {
                portal_selected_ = (portal_selected_ + 1) % static_cast<int>(worlds.size());
                adapter.play_sound_cue("MenuLetterToggle");
            } else if ((enter_pressed || digit_pick >= 0) && !worlds.empty()) {
                const int pick = (digit_pick >= 0) ? digit_pick : portal_selected_;
                const WorldDefinition* chosen = worlds[static_cast<std::size_t>(pick)];
                portal_picker_open_ = false;
                menu_open_ = false;
                if (chosen) {
                    if (portal_action_mode_ == 0) {
                        // Diablo-style: drop a shared 3D Psychic Portal right in front of you!
                        net.drop_world_portal(chosen->code, adapter);
                    } else if (portal_action_mode_ == 2 && net.role() == NetworkRole::Host) {
                        net.broadcast_warp(chosen->code, &adapter);
                        adapter.play_sound_cue("CensorPortalSwoosh");
                        net.send_chat("Host warping everyone to " + chosen->display_name + " (" + chosen->code + ")!");
                    } else if (chosen->code == "CAMA") {
                        net.return_to_main_hub(adapter);
                    } else {
                        net.goto_world(chosen->code, adapter);
                    }
                }
            }
        } else if (char_picker_open_) {
            const auto& chars = CharacterRegistry::builtins();
            const int total_c = static_cast<int>(chars.size());
            if (total_c > 0 && (char_picker_selected_ < 0 || char_picker_selected_ >= total_c)) {
                char_picker_selected_ = 0;
            }
            if (esc_pressed || f2_pressed) {
                char_picker_open_ = false;
                menu_open_ = false;
                adapter.play_sound_cue("MenuCancel");
            } else if (up_pressed && total_c > 0) {
                char_picker_selected_ = (char_picker_selected_ + total_c - 1) % total_c;
                adapter.play_sound_cue("MenuLetterToggle");
            } else if (down_pressed && total_c > 0) {
                char_picker_selected_ = (char_picker_selected_ + 1) % total_c;
                adapter.play_sound_cue("MenuLetterToggle");
            } else if (left_pressed && total_c > 0) {
                char_picker_selected_ = (char_picker_selected_ + total_c - 10) % total_c;
                adapter.play_sound_cue("MenuLetterToggle");
            } else if (right_pressed && total_c > 0) {
                char_picker_selected_ = (char_picker_selected_ + 10) % total_c;
                adapter.play_sound_cue("MenuLetterToggle");
            } else if (tab_pressed && total_c > 1) {
                const std::size_t ridx = (static_cast<std::size_t>(char_picker_selected_) + 13u +
                                          static_cast<std::size_t>(net.local_global_index() * 7u)) %
                                         static_cast<std::size_t>(total_c);
                char_picker_selected_ = static_cast<int>(ridx);
                char_picker_open_ = false;
                menu_open_ = false;
                if (net.try_switch_local_character(chars[ridx].id, adapter)) {
                    net.send_chat("Rolled random character: " + chars[ridx].display_name + "!");
                }
            } else if (enter_pressed && total_c > 0) {
                const auto& picked = chars[static_cast<std::size_t>(char_picker_selected_)];
                char_picker_open_ = false;
                menu_open_ = false;
                if (net.try_switch_local_character(picked.id, adapter)) {
                    net.send_chat("Switched character to " + picked.display_name + "!");
                }
            }
        } else if (emote_wheel_open_) {
            if (esc_pressed || b_pressed) {
                emote_wheel_open_ = false;
                adapter.play_sound_cue("MenuCancel");
            } else if (enter_pressed || space_pressed) {
                emote_wheel_open_ = false;
                net.send_wheel_emote(emote_wheel_selected_, adapter);
                GameModeManager::award_merit(net, net.local_global_index(), MeritId::CampLegend, &adapter);
            } else if (right_pressed || d_pressed) {
                emote_wheel_selected_ = (emote_wheel_selected_ + 1) % CoopNetworkManager::kEmoteWheelCount;
                adapter.play_sound_cue("MenuLetterToggle");
            } else if (left_pressed || a_pressed) {
                emote_wheel_selected_ = (emote_wheel_selected_ + CoopNetworkManager::kEmoteWheelCount - 1) %
                                        CoopNetworkManager::kEmoteWheelCount;
                adapter.play_sound_cue("MenuLetterToggle");
            } else if (up_pressed || w_pressed) {
                emote_wheel_selected_ = (emote_wheel_selected_ + CoopNetworkManager::kEmoteWheelCount - 1) %
                                        CoopNetworkManager::kEmoteWheelCount;
                adapter.play_sound_cue("MenuLetterToggle");
            } else if (down_pressed || s_pressed) {
                emote_wheel_selected_ = (emote_wheel_selected_ + 1) % CoopNetworkManager::kEmoteWheelCount;
                adapter.play_sound_cue("MenuLetterToggle");
            }
        } else if (menu_open_) {
            const auto actions = build_menu_actions(net, gm);
            if (!actions.empty()) {
                if (menu_selected_ < 0 || menu_selected_ >= static_cast<int>(actions.size())) {
                    menu_selected_ = 0;
                }
            }
            // Allow instant 1..9 number-key shortcuts while the Quick Menu is open (suppressed while Alt/Option is held)
            int digit_pick = -1;
            if (!keys.alt) {
                for (int d = 1; d <= 9; ++d) {
                    const auto idx = static_cast<std::size_t>(d);
                    if (keys.digits[idx] && !prev_.digits[idx]) {
                        if (d - 1 < static_cast<int>(actions.size())) {
                            digit_pick = d - 1;
                        }
                        break;
                    }
                }
            }
            if (esc_pressed || f2_pressed) {
                menu_open_ = false;
                leave_confirm_armed_ = false;
                adapter.play_sound_cue("MenuCancel");
            } else if (f3_pressed) {
                menu_open_ = false;
                leave_confirm_armed_ = false;
                chat_open_ = true;
                input_.clear();
                reset_tab_cycle();
                history_cursor_ = -1;
                adapter.play_sound_cue("MenuPopup");
            } else if (digit_pick >= 0) {
                menu_selected_ = digit_pick;
                execute_menu_action(actions[static_cast<std::size_t>(digit_pick)].id, net, gm, adapter);
            } else if (up_pressed && !actions.empty()) {
                menu_selected_ = (menu_selected_ + static_cast<int>(actions.size()) - 1) %
                                 static_cast<int>(actions.size());
                leave_confirm_armed_ = false;
                adapter.play_sound_cue("MenuLetterToggle");
            } else if (down_pressed && !actions.empty()) {
                menu_selected_ = (menu_selected_ + 1) % static_cast<int>(actions.size());
                leave_confirm_armed_ = false;
                adapter.play_sound_cue("MenuLetterToggle");
            } else if ((enter_pressed || right_pressed) && !actions.empty()) {
                execute_menu_action(actions[static_cast<std::size_t>(menu_selected_)].id, net, gm, adapter);
            }
        } else {
            if (f2_pressed || (esc_pressed && net.role() != NetworkRole::Disconnected)) {
                menu_open_ = true;
                menu_selected_ = 0;
                leave_confirm_armed_ = false;
                adapter.play_sound_cue("MenuPopup");
            } else if (f3_pressed) {
                chat_open_ = true;
                input_.clear();
                reset_tab_cycle();
                history_cursor_ = -1;
                adapter.play_sound_cue("MenuPopup");
            } else if (slash_pressed && !keys.shift) {
                chat_open_ = true;
                input_ = "/";
                reset_tab_cycle();
                history_cursor_ = -1;
                adapter.play_sound_cue("MenuPopup");
            } else if (b_pressed) {
                emote_wheel_open_ = true;
                adapter.play_sound_cue("MenuPopup");
            } else if (e_pressed && adapter.nearby_world_portal_slot() >= 0) {
                const int pslot = adapter.nearby_world_portal_slot();
                if (pslot >= 0 && pslot < static_cast<int>(kMaxPlayers)) {
                    net.enter_world_portal(static_cast<std::uint8_t>(pslot), adapter);
                }
            } else if (e_pressed && net.hub_warp_portal() && net.are_all_areas_unlocked() && adapter.is_in_hub_portal()) {
                portal_picker_open_ = true;
                portal_category_ = static_cast<int>(WorldCategory::MentalWorldsI);
                portal_selected_ = 0;
                portal_action_mode_ = 1; // Solo Jump default inside Hub Portal; TAB toggles Drop Portal / Party Warp
                adapter.play_sound_cue("MenuPopup");
            }
        }

        prev_ = keys;
        out_chat = build_chat_state(net, mods);
        out_menu = build_menu_state(net, gm);
    }

private:
    enum class MenuActionId {
        SwitchCharacter,
        BrowseCharacters,
        DropTownPortal,
        DropCuPortal,
        OpenWarpPortal,
        CloseMyPortal,
        DropTeamCheckpoint,
        WarpToTeamCheckpoint,
        VisitCollectiveUnconscious,
        ReturnToHub,
        SaveCoopProgress,
        OpenChat,
        DropPing,
        QuickEmote,
        WarpToTeammate,
        ToggleSpectate,
        NextSpectateTarget,
        TogglePhotoMode,
        ToggleRadar,
        ToggleCompactHud,
        ShowLeaderboard,
        ShowMerits,
        CycleMeritTitle,
        StartReadyCheck,
        VoteYes,
        VoteNo,
        AcceptDuel,
        DeclineDuel,
        Unstuck,
        ToggleReady,
        ShowInvite,
        CycleMode,
        RollRandomMode,
        TogglePartyPlaylist,
        CycleChaosMutator,
        StartRound,
        NextBossStage,
        StopRound,
        SummonAll,
        ToggleCutscenes,
        ToggleFreeRoam,
        ToggleAllPowers,
        ToggleAllItems,
        TogglePlayerCollision,
        ToggleFriendlyFire,
        ToggleCoopRevive,
        ToggleSharedHealing,
        CycleGravity,
        CyclePlayerSpeed,
        CyclePlayerScale,
        ToggleOneHitKo,
        ToggleEnemiesAttack,
        ToggleAttackPassiveAnimals,
        TogglePeacefulAggressiveAnimals,
        StartCountdown,
        CycleDifficultyPreset,
        CycleEnemyDamage,
        CycleEnemyHealth,
        CycleEnemySpeed,
        ToggleHubPortal,
        CycleHideTime,
        ToggleCaughtSeekers,
        ToggleLobbyLock,
        ResetScores,
        OpenJournal,
        LeaveMultiplayer,
    };

    struct MenuAction {
        MenuActionId id;
        std::string label;
        std::string shortcut;
    };

    void reset_tab_cycle() {
        tab_active_ = false;
        tab_candidates_.clear();
        tab_index_ = 0;
    }

    static std::string trim_spaces(const std::string& s) {
        const auto start = s.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) return {};
        const auto end = s.find_last_not_of(" \t\r\n");
        return s.substr(start, end - start + 1);
    }

    static std::string to_lower_copy(const std::string& s) {
        std::string out;
        out.reserve(s.size());
        for (unsigned char c : s) {
            out.push_back(static_cast<char>(std::tolower(c)));
        }
        return out;
    }

    static std::string mode_display_name(GameMode mode) {
        switch (mode) {
            case GameMode::HideAndSeek: return "Hide & Seek";
            case GameMode::Tag: return "Psychic Tag";
            case GameMode::FigmentHunt: return "Figment Hunt";
            case GameMode::KingOfTheMind: return "King of the Mind";
            case GameMode::MentalRace: return "Mental Race";
            case GameMode::Infection: return "Censor Infection";
            case GameMode::BossRush: return "Boss Rush";
            case GameMode::PsychicCrown: return "Psychic Crown";
            case GameMode::FloorIsLava: return "Floor Is Lava";
            case GameMode::FreezeTag: return "Psychic Freeze Tag";
            case GameMode::HotPotato: return "Psychic Hot Potato";
            case GameMode::BountyHunt: return "Psychic Bounty Hunt";
            case GameMode::BattleRoyale: return "Psychic Battle Royale";
            case GameMode::FreeRoam: return "Free-Roam Hangout";
            case GameMode::Coop:
            default: return "Co-op Campaign";
        }
    }

    static bool read_keep_cutscenes(const CoopNetworkManager& net) {
        auto v = net.session().global_sync_table().get("keep_cutscenes");
        if (v && std::holds_alternative<bool>(*v)) {
            return std::get<bool>(*v);
        }
        return false;
    }

    std::vector<MenuAction> build_menu_actions(const CoopNetworkManager& net,
                                               const GameModeManager& gm) const {
        std::vector<MenuAction> items;
        const auto& cdef = CharacterRegistry::find_by_id(net.local_character());
        const GameMode mode = gm.current_mode(net);
        const bool is_host = (net.role() == NetworkRole::Host);
#ifdef __APPLE__
        const char* kChatKey   = "OPT+3";
        const char* kEmoteKey  = "OPT+4";
        const char* kPingKey   = "OPT+5";
        const char* kCharKey   = "OPT+6";
        const char* kWarpKey   = "OPT+7";
        const char* kSummonKey = "OPT+8";
        const char* kRoundKey  = "OPT+0";
        const char* kModeKey   = "OPT+-";
        const char* kLeaveKey  = "OPT+DEL";
#else
        const char* kChatKey   = "F3";
        const char* kEmoteKey  = "F4";
        const char* kPingKey   = "F5";
        const char* kCharKey   = "F6";
        const char* kWarpKey   = "F7";
        const char* kSummonKey = "F8";
        const char* kRoundKey  = "F10";
        const char* kModeKey   = "F11";
        const char* kLeaveKey  = "F12";
#endif

        const auto& me = net.session().network_players()[net.local_global_index()];
        items.push_back({MenuActionId::SwitchCharacter,
                         "Switch Character (" + cdef.display_name + ")", kCharKey});
        items.push_back({MenuActionId::BrowseCharacters,
                         "Browse All " + std::to_string(CharacterRegistry::builtins().size()) + " Characters",
                         "/char"});
        if (!me.level_code.empty() && me.level_code != "CAMA") {
            items.push_back({MenuActionId::DropTownPortal,
                             "Drop Town Portal -> Main Hub (Shared)", "/townportal"});
        }
        if (net.are_all_areas_unlocked() || net.unlock_all_items()) {
            items.push_back({MenuActionId::DropCuPortal,
                             "Drop Door -> Collective Unconscious (10 Doors)", "/cuportal"});
            items.push_back({MenuActionId::VisitCollectiveUnconscious,
                             "Visit Collective Unconscious (Mental Door Room)", "/cu"});
        }
        if (net.are_all_areas_unlocked() && (net.hub_warp_portal() || is_host)) {
            items.push_back({MenuActionId::OpenWarpPortal,
                             "Drop Psychic Portal / Warp (48 Maps)...", "PORTAL"});
        }
        if (net.active_world_portal(net.local_global_index()).has_value()) {
            items.push_back({MenuActionId::CloseMyPortal,
                             "Close My Active Psychic Portal", "/closeportal"});
        }
        if (!me.level_code.empty() && !net.is_teleport_blocked_by_mode()) {
            items.push_back({MenuActionId::DropTeamCheckpoint,
                             "Drop Team Checkpoint Here (Shared)", "/checkpoint"});
            if (auto cp = net.active_team_checkpoint(); cp && cp->level_code == me.level_code) {
                items.push_back({MenuActionId::WarpToTeamCheckpoint,
                                 "Warp to Team Checkpoint (" + cp->owner_name + ")", "/returncp"});
            }
        }
        if (!me.level_code.empty() && me.level_code != "CAMA") {
            items.push_back({MenuActionId::ReturnToHub,
                             "Exit Map -> Return to Main Hub (Instant)", "/hub"});
        }
        if (is_host && mode == GameMode::Coop) {
            const std::string slot_tag = net.coop_save_slot().empty() ? "slot1" : net.coop_save_slot();
            items.push_back({MenuActionId::SaveCoopProgress,
                             "Save Co-op Progress (" + slot_tag + ")", "/save"});
        }
        items.push_back({MenuActionId::OpenChat, "Open In-Game Chat & Commands", kChatKey});
        items.push_back({MenuActionId::DropPing, "Drop Psychic Waypoint Ping", kPingKey});
        items.push_back({MenuActionId::QuickEmote,
                         "Open Emote Wheel (Anim & Voice)",
                         "B"});
        items.push_back({MenuActionId::WarpToTeammate, "Warp to Teammate", kWarpKey});
        items.push_back({MenuActionId::ToggleSpectate,
                         net.is_spectating()
                             ? "Stop Spectating (" + net.spectate_target_name() + ")"
                             : "Spectate Teammate (Ghost Cam)",
                         "/spectate"});
        if (net.is_spectating()) {
            int same_lvl_peers = 0;
            const auto& nps = net.session().network_players();
            for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
                if (i != net.local_global_index() && nps[i].connected && nps[i].level_code == me.level_code) {
                    ++same_lvl_peers;
                }
            }
            if (same_lvl_peers >= 2) {
                items.push_back({MenuActionId::NextSpectateTarget,
                                 "Next Spectate Target (" + std::to_string(same_lvl_peers) + " in Map)",
                                 "/spectate next"});
            }
        }
        items.push_back({MenuActionId::TogglePhotoMode,
                         net.photo_mode()
                             ? "Photo Mode: ON (Restore HUD)"
                             : "Photo Mode (Hide HUD for Screenshots)",
                         "/photo"});
        items.push_back({MenuActionId::ToggleRadar,
                         net.show_radar()
                             ? "Psychic Compass Radar: ON"
                             : "Psychic Compass Radar: OFF",
                         "/radar"});
        items.push_back({MenuActionId::ToggleCompactHud,
                         net.compact_hud()
                             ? "HUD Layout: COMPACT (Switch to Standard)"
                             : "HUD Layout: STANDARD (Switch to Compact)",
                         "/compacthud"});
        items.push_back({MenuActionId::ShowLeaderboard,
                         "Session Leaderboard & MVP",
                         "/mvp"});
        {
            const std::int64_t mcnt = GameModeManager::count_player_merits(net, net.local_global_index());
            items.push_back({MenuActionId::ShowMerits,
                             "Psychic Merits (" + std::to_string(mcnt) + "/" +
                                 std::to_string(GameModeManager::kMeritCount) + ")",
                             "/merits"});
            if (mcnt > 0) {
                auto tv = net.session().player_sync_table(net.local_global_index()).get("meritTitle");
                const std::string cur_t = (tv && std::holds_alternative<std::string>(*tv)) ? std::get<std::string>(*tv) : "";
                items.push_back({MenuActionId::CycleMeritTitle,
                                 "Cycle Merit Title" + (cur_t.empty() ? std::string(" (None)") : (" [" + cur_t + "]")),
                                 "/title"});
            }
        }
        bool ready_check_shown = false;
        {
            auto rca = net.session().global_sync_table().get("readyCheckActive");
            if (rca && std::holds_alternative<bool>(*rca) && std::get<bool>(*rca)) {
                ready_check_shown = true;
                items.push_back({MenuActionId::ToggleReady,
                                 net.local_ready() ? "Ready-Check Active: YOU ARE READY"
                                                   : "Confirm Ready-Check [READY UP]",
                                 "/ready"});
            }
        }
        {
            auto va = net.session().global_sync_table().get("voteActive");
            if (va && std::holds_alternative<bool>(*va) && std::get<bool>(*va)) {
                auto vl = net.session().global_sync_table().get("voteLabel");
                const std::string lbl = (vl && std::holds_alternative<std::string>(*vl)) ? std::get<std::string>(*vl) : "Vote";
                items.push_back({MenuActionId::VoteYes, "Vote YES: " + lbl, "/yes"});
                items.push_back({MenuActionId::VoteNo,  "Vote NO: " + lbl,  "/no"});
            }
        }
        {
            auto ds = net.session().global_sync_table().get("duelState");
            auto dp2 = net.session().global_sync_table().get("duelP2");
            if (ds && std::holds_alternative<std::int64_t>(*ds) && std::get<std::int64_t>(*ds) == 1 &&
                dp2 && std::holds_alternative<std::int64_t>(*dp2) &&
                std::get<std::int64_t>(*dp2) == static_cast<std::int64_t>(net.local_global_index())) {
                auto p1n = net.session().global_sync_table().get("duelP1Name");
                const std::string chal = (p1n && std::holds_alternative<std::string>(*p1n)) ? std::get<std::string>(*p1n) : "Challenger";
                items.push_back({MenuActionId::AcceptDuel, "Accept 1v1 Psychic Duel vs " + chal, "/accept"});
                items.push_back({MenuActionId::DeclineDuel, "Decline Psychic Duel", "/decline"});
            }
        }
        items.push_back({MenuActionId::Unstuck, "Unstuck / Safe Reposition", "/unstuck"});
        if (!ready_check_shown) {
            items.push_back({MenuActionId::ToggleReady,
                             net.local_ready() ? "Ready Check: READY (Click to Cancel)"
                                               : "Ready Check: Mark Ready",
                             "/ready"});
        }
        if (net.relay_enabled() && !net.room_code().empty()) {
            items.push_back({MenuActionId::ShowInvite,
                             "Show Room Code (" + net.room_code() + ")", "/invite"});
        } else {
            items.push_back({MenuActionId::ShowInvite,
                             "Show Session Info (UDP:" + std::to_string(net.local_port()) + ")",
                             "/invite"});
        }

        if (is_host) {
            items.push_back({MenuActionId::CycleMode,
                             "Cycle Gamemode (" + mode_display_name(mode) + ")", kModeKey});
            items.push_back({MenuActionId::RollRandomMode,
                             "Roll Random Party Mode (Shuffle)", "/randommode"});
            {
                auto pl = net.session().global_sync_table().get("playlistMode");
                const std::string pstr = (pl && std::holds_alternative<std::string>(*pl)) ? std::get<std::string>(*pl) : "";
                items.push_back({MenuActionId::TogglePartyPlaylist,
                                 pstr.empty() ? "Party Playlist Auto-Rotate: OFF"
                                              : ("Party Playlist Auto-Rotate: " + pstr + " (Next)"),
                                 "/playlist"});
            }
            {
                auto cm = net.session().global_sync_table().get("chaosMutator");
                const std::string cstr = (cm && std::holds_alternative<std::string>(*cm)) ? std::get<std::string>(*cm) : "";
                items.push_back({MenuActionId::CycleChaosMutator,
                                 cstr.empty() ? "Chaos Mutator: OFF (Roll Fun Preset)"
                                              : ("Chaos Mutator: " + cstr.substr(0, 18) + " (Next)"),
                                 "/chaos"});
            }
            if (mode != GameMode::Coop && mode != GameMode::FreeRoam) {
                items.push_back({MenuActionId::StartRound,
                                 mode == GameMode::BossRush ? "Start / Restart Boss Rush (Stage 1)"
                                                            : "Start / Restart Round",
                                 kRoundKey});
                const RoundState rs = gm.round_state(net);
                if (mode == GameMode::BossRush && rs == RoundState::Active) {
                    items.push_back({MenuActionId::NextBossStage, "Boss Rush: Next Boss Stage", "/nextboss"});
                }
                if (rs == RoundState::Hiding || rs == RoundState::Active) {
                    items.push_back({MenuActionId::StopRound, "Stop Current Round", "/stopround"});
                }
            }
            items.push_back({MenuActionId::SummonAll, "Summon All Players Here", kSummonKey});
            {
                auto rca = net.session().global_sync_table().get("readyCheckActive");
                const bool rc_on = rca && std::holds_alternative<bool>(*rca) && std::get<bool>(*rca);
                items.push_back({MenuActionId::StartReadyCheck,
                                 rc_on ? "Cancel Lobby Ready-Check [ACTIVE]"
                                       : "Start Lobby Ready-Check (20s)",
                                 "/readycheck"});
            }
            const bool keep_cs = read_keep_cutscenes(net);
            if (mode == GameMode::Coop) {
                items.push_back({MenuActionId::ToggleFreeRoam,
                                 net.free_roam_override()
                                     ? "Co-op Areas: Free-Roam ON (Restore Gates)"
                                     : "Co-op Areas: Gated (Unlock All & Portal)",
                                 "/freeroam"});
                items.push_back({MenuActionId::ToggleCutscenes,
                                 keep_cs ? "Cutscenes: Story Co-op (Toggle Skip)"
                                         : "Cutscenes: Skipped (Toggle Story Co-op)",
                                 "/cutscenes"});
                items.push_back({MenuActionId::ToggleAllPowers,
                                 net.unlock_all_powers()
                                     ? "PSI Powers: All 8 Unlocked (Toggle)"
                                     : "PSI Powers: Progression (Unlock All)",
                                 "/allpowers"});
                items.push_back({MenuActionId::ToggleAllItems,
                                 net.unlock_all_items()
                                     ? "Key Items & CU Doors: All Unlocked (Toggle)"
                                     : "Key Items & CU Doors: Progression (Unlock All)",
                                 "/allitems"});
            } else {
                items.push_back({MenuActionId::ToggleHubPortal,
                                 net.hub_warp_portal()
                                     ? "Hub Warp Portal: ON (Disable)"
                                     : "Hub Warp Portal: OFF (Enable)",
                                 "/portal"});
                if (mode == GameMode::HideAndSeek) {
                    items.push_back({MenuActionId::CycleHideTime,
                                     "Hide Countdown: " + std::to_string(static_cast<int>(gm.rules().hide_time_sec)) + "s (Cycle)",
                                     "/hidetime"});
                    items.push_back({MenuActionId::ToggleCaughtSeekers,
                                     gm.rules().caught_join_seekers
                                         ? "Caught Hiders Join Seekers: ON"
                                         : "Caught Hiders Join Seekers: OFF",
                                     "/caughtjoin"});
                }
            }
            items.push_back({MenuActionId::TogglePlayerCollision,
                             net.player_collision()
                                 ? "Player Collision: ON (Solid Blocking)"
                                 : "Player Collision: OFF (Pass-Through)",
                             "/collision"});
            items.push_back({MenuActionId::ToggleFriendlyFire,
                             net.friendly_fire()
                                 ? "Friendly Fire (PvP): ON (Danger!)"
                                 : "Friendly Fire (PvP): OFF (Safe)",
                             "/ff"});
            if (mode == GameMode::Coop || mode == GameMode::BossRush) {
                items.push_back({MenuActionId::ToggleCoopRevive,
                                 net.coop_revive()
                                     ? "Co-op Psychic Revive: ON (Rescue Teammates)"
                                     : "Co-op Psychic Revive: OFF (Standard KO)",
                                 "/revive"});
                items.push_back({MenuActionId::ToggleSharedHealing,
                                 net.shared_healing()
                                     ? "Shared Co-op Healing: ON (Team Health Orbs)"
                                     : "Shared Co-op Healing: OFF (Solo Pickups)",
                                 "/sharedheal"});
            }
            const int gpct = net.gravity_pct();
            const int spct = net.player_speed_pct();
            std::string grav_lbl = std::to_string(gpct) + "%";
            if (gpct == 50) grav_lbl = "50% Moon";
            else if (gpct == 100) grav_lbl = "100% Normal";
            else if (gpct == 150) grav_lbl = "150% Heavy";
            std::string spd_lbl = std::to_string(spct) + "%";
            if (spct == 100) spd_lbl = "100% Normal";
            else if (spct == 150) spd_lbl = "150% Turbo";
            else if (spct == 200) spd_lbl = "200% Hyper";
            items.push_back({MenuActionId::CycleGravity,
                             "Server Gravity: " + grav_lbl + " (Cycle)",
                             "/gravity"});
            items.push_back({MenuActionId::CyclePlayerSpeed,
                             "Player Speed: " + spd_lbl + " (Cycle)",
                             "/speed"});
            const int scpct = net.player_scale_pct();
            std::string scl_lbl = std::to_string(scpct) + "%";
            if (scpct <= 60) scl_lbl = std::to_string(scpct) + "% Tiny";
            else if (scpct == 100) scl_lbl = "100% Normal";
            else if (scpct >= 150) scl_lbl = std::to_string(scpct) + "% Giant";
            items.push_back({MenuActionId::CyclePlayerScale,
                             "Character Scale: " + scl_lbl + " (Cycle)",
                             "/scale"});
            items.push_back({MenuActionId::ToggleOneHitKo,
                             net.one_hit_ko()
                                 ? "One-Hit KO Challenge: ON (Hardcore!)"
                                 : "One-Hit KO Challenge: OFF (Normal HP)",
                             "/onehit"});
            items.push_back({MenuActionId::ToggleEnemiesAttack,
                             net.enemies_attack()
                                 ? "Enemies Attack: ON (Normal Hostility)"
                                 : "Enemies Attack: OFF (Peaceful Mode)",
                             "/peaceful"});
            items.push_back({MenuActionId::ToggleAttackPassiveAnimals,
                             net.attack_passive_animals()
                                 ? "Passive Animals: Attackable (Protect)"
                                 : "Passive Animals: PROTECTED (Cannot Harm)",
                             "/passiveanimals"});
            items.push_back({MenuActionId::TogglePeacefulAggressiveAnimals,
                             net.peaceful_aggressive_animals()
                                 ? "Aggressive Animals: PEACEFUL & SAFE"
                                 : "Aggressive Animals: Normal (Make Peaceful)",
                             "/peacefulanimals"});
            items.push_back({MenuActionId::StartCountdown,
                             "Start 3-2-1-GO! Psychic Countdown",
                             "/countdown"});
            const int edmg = net.enemy_damage_pct();
            const int ehp = net.enemy_health_pct();
            const int espd = net.enemy_speed_pct();
            std::string diff_name = "Custom";
            if (edmg == 50 && ehp == 75 && espd == 85) diff_name = "Easy";
            else if (edmg == 100 && ehp == 100 && espd == 100) diff_name = "Normal";
            else if (edmg == 150 && ehp == 150 && espd == 125) diff_name = "Hard";
            else if (edmg == 200 && ehp == 250 && espd == 150) diff_name = "Nightmare";
            else if (edmg == 250 && ehp == 400 && espd == 150) diff_name = "Raid";
            items.push_back({MenuActionId::CycleDifficultyPreset,
                             "Enemy Difficulty Preset: " + diff_name + " (Cycle)",
                             "/difficulty"});
            items.push_back({MenuActionId::CycleEnemyDamage,
                             "Enemy Damage: " + std::to_string(edmg) + "% (Cycle)",
                             "/enemydmg"});
            items.push_back({MenuActionId::CycleEnemyHealth,
                             "Enemy Health: " + std::to_string(ehp) + "% (Cycle)",
                             "/enemyhp"});
            items.push_back({MenuActionId::CycleEnemySpeed,
                             "Enemy Speed: " + std::to_string(espd) + "% (Cycle)",
                             "/enemyspeed"});
            items.push_back({MenuActionId::ToggleLobbyLock,
                             net.lobby_locked()
                                 ? "Lobby Access: LOCKED (Unlock)"
                                 : "Lobby Access: Open (Lock Lobby)",
                             "/lock"});
            if (mode != GameMode::Coop && mode != GameMode::FreeRoam) {
                items.push_back({MenuActionId::ResetScores, "Reset Competitive Scores", "/resetscores"});
            }
        }

        items.push_back({MenuActionId::OpenJournal,
                         "Open Native Journal / Pause Menu",
                         "J"});
        items.push_back({MenuActionId::LeaveMultiplayer,
                         leave_confirm_armed_
                             ? "CONFIRM: Leave Multiplayer -> Main Menu"
                             : "Leave Multiplayer -> Main Menu",
                         kLeaveKey});
        return items;
    }

    void execute_menu_action(MenuActionId id,
                             CoopNetworkManager& net,
                             GameModeManager& gm,
                             EngineAdapter& adapter) {
        switch (id) {
            case MenuActionId::SwitchCharacter:
                net.cycle_local_character(adapter);
                break;
            case MenuActionId::BrowseCharacters: {
                menu_open_ = false;
                leave_confirm_armed_ = false;
                char_picker_open_ = true;
                char_picker_selected_ = 0;
                const auto& chars = CharacterRegistry::builtins();
                for (std::size_t i = 0; i < chars.size(); ++i) {
                    if (chars[i].id == net.local_character()) {
                        char_picker_selected_ = static_cast<int>(i);
                        break;
                    }
                }
                adapter.play_sound_cue("MenuPopup");
                break;
            }
            case MenuActionId::DropTownPortal:
                menu_open_ = false;
                leave_confirm_armed_ = false;
                net.drop_world_portal("CAMA", adapter);
                break;
            case MenuActionId::DropCuPortal:
                menu_open_ = false;
                leave_confirm_armed_ = false;
                net.drop_world_portal("CU", adapter);
                break;
            case MenuActionId::VisitCollectiveUnconscious:
                menu_open_ = false;
                leave_confirm_armed_ = false;
                net.enter_collective_unconscious(adapter);
                break;
            case MenuActionId::OpenWarpPortal:
                menu_open_ = false;
                leave_confirm_armed_ = false;
                portal_picker_open_ = true;
                portal_category_ = static_cast<int>(WorldCategory::MentalWorldsI);
                portal_selected_ = 0;
                portal_action_mode_ = 0; // Default to Diablo-style Drop Shared Portal Here!
                adapter.play_sound_cue("MenuPopup");
                break;
            case MenuActionId::CloseMyPortal:
                menu_open_ = false;
                leave_confirm_armed_ = false;
                net.close_local_world_portal(&adapter);
                break;
            case MenuActionId::DropTeamCheckpoint:
                menu_open_ = false;
                leave_confirm_armed_ = false;
                net.drop_team_checkpoint(adapter);
                break;
            case MenuActionId::WarpToTeamCheckpoint:
                menu_open_ = false;
                leave_confirm_armed_ = false;
                net.warp_to_team_checkpoint(adapter);
                break;
            case MenuActionId::ReturnToHub:
                menu_open_ = false;
                leave_confirm_armed_ = false;
                net.return_to_main_hub(adapter);
                break;
            case MenuActionId::SaveCoopProgress:
                net.save_coop_progress(&adapter, false);
                menu_open_ = false;
                break;
            case MenuActionId::OpenChat:
                menu_open_ = false;
                leave_confirm_armed_ = false;
                chat_open_ = true;
                input_.clear();
                reset_tab_cycle();
                history_cursor_ = -1;
                adapter.play_sound_cue("MenuPopup");
                break;
            case MenuActionId::DropPing:
                net.send_ping(adapter);
                menu_open_ = false;
                break;
            case MenuActionId::QuickEmote:
                menu_open_ = false;
                leave_confirm_armed_ = false;
                emote_wheel_open_ = true;
                adapter.play_sound_cue("MenuPopup");
                break;
            case MenuActionId::WarpToTeammate:
                net.teleport_to_teammate(adapter);
                menu_open_ = false;
                break;
            case MenuActionId::ToggleSpectate:
                net.toggle_spectate(adapter, net.is_spectating() ? "off" : "");
                menu_open_ = false;
                break;
            case MenuActionId::NextSpectateTarget:
                net.toggle_spectate(adapter, "next");
                break;
            case MenuActionId::TogglePhotoMode:
                net.set_photo_mode(!net.photo_mode(), &adapter);
                menu_open_ = false;
                break;
            case MenuActionId::ToggleRadar:
                net.set_show_radar(!net.show_radar(), &adapter);
                break;
            case MenuActionId::ToggleCompactHud:
                net.set_compact_hud(!net.compact_hud(), &adapter);
                break;
            case MenuActionId::ShowLeaderboard:
                gm.handle_chat_command(net, &adapter, "/mvp");
                menu_open_ = false;
                break;
            case MenuActionId::ShowMerits:
                gm.handle_chat_command(net, &adapter, "/merits");
                menu_open_ = false;
                break;
            case MenuActionId::CycleMeritTitle:
                gm.handle_chat_command(net, &adapter, "/title next");
                break;
            case MenuActionId::StartReadyCheck: {
                auto rca = net.session().global_sync_table().get("readyCheckActive");
                const bool rc_on = rca && std::holds_alternative<bool>(*rca) && std::get<bool>(*rca);
                gm.handle_chat_command(net, &adapter, rc_on ? "/readycheck cancel" : "/readycheck");
                menu_open_ = false;
                break;
            }
            case MenuActionId::VoteYes:
                gm.handle_chat_command(net, &adapter, "/yes");
                menu_open_ = false;
                break;
            case MenuActionId::VoteNo:
                gm.handle_chat_command(net, &adapter, "/no");
                menu_open_ = false;
                break;
            case MenuActionId::AcceptDuel:
                gm.handle_chat_command(net, &adapter, "/accept");
                menu_open_ = false;
                break;
            case MenuActionId::DeclineDuel:
                gm.handle_chat_command(net, &adapter, "/decline");
                menu_open_ = false;
                break;
            case MenuActionId::Unstuck:
                net.unstuck_local_player(adapter);
                menu_open_ = false;
                break;
            case MenuActionId::ToggleReady:
                net.toggle_local_ready(adapter);
                break;
            case MenuActionId::ShowInvite:
                gm.handle_chat_command(net, &adapter, "/invite");
                adapter.play_sound_cue("MenuPopup");
                menu_open_ = false;
                break;
            case MenuActionId::CycleMode:
                gm.cycle_mode(net, &adapter);
                break;
            case MenuActionId::RollRandomMode:
                gm.pick_random_party_mode(net, &adapter);
                break;
            case MenuActionId::TogglePartyPlaylist:
                gm.handle_chat_command(net, &adapter, "/playlist");
                break;
            case MenuActionId::CycleChaosMutator: {
                const int cur = gm.last_chaos_mutator();
                const int next = (cur >= 5) ? 0 : (cur + 1);
                gm.apply_chaos_mutator(net, &adapter, next);
                break;
            }
            case MenuActionId::StartRound:
                gm.start_active_mode_round(net, &adapter);
                menu_open_ = false;
                break;
            case MenuActionId::NextBossStage:
                gm.advance_boss_rush_stage(net, &adapter, true);
                menu_open_ = false;
                break;
            case MenuActionId::StopRound:
                gm.stop_round(net, &adapter);
                menu_open_ = false;
                break;
            case MenuActionId::SummonAll:
                net.summon_all_to_local_level(adapter);
                menu_open_ = false;
                break;
            case MenuActionId::ToggleCutscenes: {
                const bool keep_cs = read_keep_cutscenes(net);
                gm.handle_chat_command(net, &adapter, keep_cs ? "/cutscenes off" : "/cutscenes on");
                adapter.play_sound_cue("MenuPopup");
                break;
            }
            case MenuActionId::ToggleFreeRoam: {
                net.set_free_roam_override(!net.free_roam_override(), &adapter);
                break;
            }
            case MenuActionId::ToggleAllPowers: {
                net.set_unlock_all_powers(!net.unlock_all_powers(), &adapter);
                break;
            }
            case MenuActionId::ToggleAllItems: {
                net.set_unlock_all_items(!net.unlock_all_items(), &adapter);
                break;
            }
            case MenuActionId::TogglePlayerCollision: {
                net.set_player_collision(!net.player_collision(), &adapter);
                break;
            }
            case MenuActionId::ToggleFriendlyFire: {
                net.set_friendly_fire(!net.friendly_fire(), &adapter);
                break;
            }
            case MenuActionId::ToggleCoopRevive: {
                net.set_coop_revive(!net.coop_revive(), &adapter);
                break;
            }
            case MenuActionId::ToggleSharedHealing: {
                net.set_shared_healing(!net.shared_healing(), &adapter);
                break;
            }
            case MenuActionId::CycleGravity: {
                static constexpr int kSteps[] = {50, 75, 100, 150};
                const int cur = net.gravity_pct();
                int nxt = kSteps[0];
                for (int st : kSteps) { if (st > cur) { nxt = st; break; } }
                net.set_physics_modifiers(nxt, net.player_speed_pct(), &adapter);
                break;
            }
            case MenuActionId::CyclePlayerSpeed: {
                static constexpr int kSteps[] = {75, 100, 125, 150, 200};
                const int cur = net.player_speed_pct();
                int nxt = kSteps[0];
                for (int st : kSteps) { if (st > cur) { nxt = st; break; } }
                net.set_physics_modifiers(net.gravity_pct(), nxt, &adapter);
                break;
            }
            case MenuActionId::CyclePlayerScale: {
                static constexpr int kSteps[] = {55, 75, 100, 135, 165};
                const int cur = net.player_scale_pct();
                int nxt = kSteps[0];
                for (int st : kSteps) { if (st > cur) { nxt = st; break; } }
                net.set_player_scale_pct(nxt, &adapter);
                break;
            }
            case MenuActionId::ToggleOneHitKo:
                net.set_one_hit_ko(!net.one_hit_ko(), &adapter);
                break;
            case MenuActionId::ToggleEnemiesAttack:
                net.set_enemies_attack(!net.enemies_attack(), &adapter);
                break;
            case MenuActionId::ToggleAttackPassiveAnimals:
                net.set_attack_passive_animals(!net.attack_passive_animals(), &adapter);
                break;
            case MenuActionId::TogglePeacefulAggressiveAnimals:
                net.set_peaceful_aggressive_animals(!net.peaceful_aggressive_animals(), &adapter);
                break;
            case MenuActionId::StartCountdown:
                net.start_countdown(3, &adapter);
                menu_open_ = false;
                break;
            case MenuActionId::CycleDifficultyPreset: {
                const int d = net.enemy_damage_pct();
                const int h = net.enemy_health_pct();
                const int s = net.enemy_speed_pct();
                if (d == 50 && h == 75 && s == 85) net.set_enemy_difficulty(100, 100, 100, &adapter);
                else if (d == 100 && h == 100 && s == 100) net.set_enemy_difficulty(150, 150, 125, &adapter);
                else if (d == 150 && h == 150 && s == 125) net.set_enemy_difficulty(200, 250, 150, &adapter);
                else if (d == 200 && h == 250 && s == 150) net.set_enemy_difficulty(250, 400, 150, &adapter);
                else net.set_enemy_difficulty(50, 75, 85, &adapter);
                break;
            }
            case MenuActionId::CycleEnemyDamage: {
                static constexpr int kSteps[] = {50, 100, 150, 200, 300, 400};
                const int cur = net.enemy_damage_pct();
                int nxt = kSteps[0];
                for (int st : kSteps) { if (st > cur) { nxt = st; break; } }
                net.set_enemy_difficulty(nxt, net.enemy_health_pct(), net.enemy_speed_pct(), &adapter);
                break;
            }
            case MenuActionId::CycleEnemyHealth: {
                static constexpr int kSteps[] = {50, 100, 150, 200, 300, 500};
                const int cur = net.enemy_health_pct();
                int nxt = kSteps[0];
                for (int st : kSteps) { if (st > cur) { nxt = st; break; } }
                net.set_enemy_difficulty(net.enemy_damage_pct(), nxt, net.enemy_speed_pct(), &adapter);
                break;
            }
            case MenuActionId::CycleEnemySpeed: {
                static constexpr int kSteps[] = {75, 100, 125, 150, 200};
                const int cur = net.enemy_speed_pct();
                int nxt = kSteps[0];
                for (int st : kSteps) { if (st > cur) { nxt = st; break; } }
                net.set_enemy_difficulty(net.enemy_damage_pct(), net.enemy_health_pct(), nxt, &adapter);
                break;
            }
            case MenuActionId::ToggleHubPortal: {
                net.set_hub_warp_portal(!net.hub_warp_portal(), &adapter);
                break;
            }
            case MenuActionId::CycleHideTime: {
                static constexpr int kHideSteps[] = {10, 15, 20, 30, 45, 60};
                const int cur = static_cast<int>(gm.rules().hide_time_sec);
                int next_sec = kHideSteps[0];
                for (int step : kHideSteps) {
                    if (step > cur) {
                        next_sec = step;
                        break;
                    }
                }
                gm.handle_chat_command(net, &adapter, "/hidetime " + std::to_string(next_sec));
                adapter.play_sound_cue("MenuPopup");
                break;
            }
            case MenuActionId::ToggleCaughtSeekers: {
                gm.handle_chat_command(net, &adapter,
                                       gm.rules().caught_join_seekers ? "/caughtjoin off" : "/caughtjoin on");
                adapter.play_sound_cue("MenuPopup");
                break;
            }
            case MenuActionId::ToggleLobbyLock: {
                net.set_lobby_locked(!net.lobby_locked(), &adapter);
                break;
            }
            case MenuActionId::ResetScores:
                gm.reset_scores(net);
                adapter.play_sound_cue("MenuPopup");
                menu_open_ = false;
                break;
            case MenuActionId::OpenJournal:
                menu_open_ = false;
                adapter.execute_game_lua(
                    "if Global and Global.levelScript and Global.levelScript.openJournal then "
                    "Global.levelScript:openJournal() "
                    "elseif Global and Global.player and Global.player.openJournal then "
                    "Global.player:openJournal() end");
                break;
            case MenuActionId::LeaveMultiplayer:
                if (leave_confirm_armed_) {
                    leave_confirm_armed_ = false;
                    menu_open_ = false;
                    gm.reset_session();
                    net.leave_multiplayer(adapter);
                } else {
                    leave_confirm_armed_ = true;
                    adapter.play_sound_cue("MenuPopup");
                }
                break;
        }
    }

    void submit_chat_input(CoopNetworkManager& net,
                           GameModeManager& gm,
                           EngineAdapter& adapter,
                           LuaModHost* mods) {
        const std::string text = trim_spaces(input_);
        if (text.empty()) {
            return;
        }
        if (history_.empty() || history_.back() != text) {
            history_.push_back(text);
            if (history_.size() > kMaxHistory) {
                history_.erase(history_.begin());
            }
        }
        if (text[0] == '/') {
            const std::string low_cmd = to_lower_copy(text);
            if (low_cmd == "/mods") {
                if (!mods || mods->loaded_mods().empty()) {
                    const std::string dir_note = (mods && !mods->mods_directory().empty())
                                                     ? (" (folder: " + mods->mods_directory().string() + ")")
                                                     : "";
                    adapter.show_hud_message("[psycoopdx] No Lua 5.4 mods loaded" + dir_note);
                } else {
                    std::string list = "[psycoopdx] Lua Mods:";
                    for (const auto& m : mods->loaded_mods()) {
                        list += " " + m.name + (m.loaded ? "" : "[ERR]");
                    }
                    adapter.show_hud_message(list);
                    if (!mods->registered_commands().empty()) {
                        std::string clist = "[psycoopdx] Mod Commands:";
                        for (const auto& c : mods->registered_commands()) {
                            clist += " /" + c.command;
                        }
                        adapter.show_hud_message(clist);
                    }
                }
                adapter.play_sound_cue("MenuPopup");
            } else if (low_cmd == "/reloadmods") {
                if (mods) {
                    const std::size_t n = mods->reload_mods(&net, &adapter);
                    adapter.show_hud_message("[psycoopdx] Reloaded " + std::to_string(n) + " Lua 5.4 mod(s).");
                    adapter.play_sound_cue("MenuPopup");
                } else {
                    adapter.show_hud_message("[psycoopdx] Lua mod host unavailable.");
                    adapter.play_sound_cue("Negative_no_beep");
                }
            } else if (gm.handle_chat_command(net, &adapter, text) ||
                       (mods && mods->dispatch_chat_command(net, adapter, text))) {
                adapter.play_sound_cue("MenuPopup");
            } else {
                adapter.show_hud_message("[psycoopdx] Unknown command. Type /help or /mods for commands.");
                adapter.play_sound_cue("Negative_no_beep");
            }
        } else {
            net.send_chat(text);
            adapter.play_sound_cue("MenuLetterToggle");
        }
    }

    static std::vector<std::string> gather_completions(const std::string& raw_input,
                                                       const LuaModHost* mods = nullptr,
                                                       const CoopNetworkManager* net = nullptr) {
        std::vector<std::string> matches;
        if (raw_input.empty() || raw_input[0] != '/') {
            return matches;
        }
        const std::string low = to_lower_copy(raw_input);

        if (net) {
            static const std::array<const char*, 7> kPlayerCmds = {
                "/tp ", "/bring ", "/kick ", "/ban ", "/w ", "/spectate ", "/duel "
            };
            for (const char* pcmd : kPlayerCmds) {
                const std::string cs(pcmd);
                if (low.rfind(cs, 0) == 0) {
                    const std::string prefix = low.substr(cs.size());
                    if (prefix.find(' ') == std::string::npos) {
                        if (cs == "/spectate ") {
                            for (const char* opt : {"next", "off"}) {
                                const std::string os(opt);
                                if (os.rfind(prefix, 0) == 0) {
                                    matches.push_back(cs + os);
                                }
                            }
                        }
                        const auto& players = net->session().network_players();
                        for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
                            if (!players[i].connected || i == net->local_global_index()) continue;
                            if (to_lower_copy(players[i].display_name).rfind(prefix, 0) == 0) {
                                std::string cand = cs + players[i].display_name;
                                if (cs == "/w ") cand += " ";
                                matches.push_back(cand);
                            }
                        }
                        return matches;
                    }
                }
            }
        }

        if (low.rfind("/char ", 0) == 0) {
            const std::string prefix = low.substr(6);
            if (std::string("random").rfind(prefix, 0) == 0) {
                matches.push_back("/char random");
            }
            for (const auto& c : CharacterRegistry::builtins()) {
                if (c.short_name.rfind(prefix, 0) == 0) {
                    matches.push_back("/char " + c.short_name);
                }
            }
            return matches;
        }

        if (low.rfind("/mode ", 0) == 0 || low.rfind("/vote ", 0) == 0) {
            const bool is_vote = (low.rfind("/vote ", 0) == 0);
            const std::string base = is_vote ? "/vote " : "/mode ";
            static const std::array<const char*, 15> kModes = {
                "coop", "hide_and_seek", "tag", "figment_hunt",
                "king_of_the_mind", "mental_race", "infection", "boss_rush",
                "keep_away", "floor_is_lava", "freeze_tag", "hot_potato",
                "bounty_hunt", "battle_royale", "freeroam"
            };
            const std::string prefix = low.substr(base.size());
            for (const char* m : kModes) {
                const std::string ms(m);
                if (ms.rfind(prefix, 0) == 0) {
                    matches.push_back(base + ms);
                }
            }
            if (is_vote) {
                for (const auto& w : WorldRegistry::builtins()) {
                    if (w.short_alias.rfind(prefix, 0) == 0) {
                        matches.push_back(base + w.short_alias);
                    }
                }
            }
            return matches;
        }

        if (low.rfind("/warp ", 0) == 0 || low.rfind("/goto ", 0) == 0 ||
            low.rfind("/dropportal ", 0) == 0 || low.rfind("/seekermap ", 0) == 0) {
            std::string base = "/warp ";
            if (low.rfind("/goto ", 0) == 0) base = "/goto ";
            else if (low.rfind("/dropportal ", 0) == 0) base = "/dropportal ";
            else if (low.rfind("/seekermap ", 0) == 0) base = "/seekermap ";
            const std::string prefix = low.substr(base.size());
            for (const auto& w : WorldRegistry::builtins()) {
                if (w.short_alias.rfind(prefix, 0) == 0) {
                    matches.push_back(base + w.short_alias);
                } else if (to_lower_copy(w.code).rfind(prefix, 0) == 0) {
                    matches.push_back(base + w.code);
                }
            }
            return matches;
        }

        if (low.rfind("/cutscenes ", 0) == 0) {
            const std::string prefix = low.substr(11);
            for (const char* opt : {"on", "off"}) {
                const std::string os(opt);
                if (os.rfind(prefix, 0) == 0) {
                    matches.push_back("/cutscenes " + os);
                }
            }
            return matches;
        }

        if (low.rfind("/allpowers ", 0) == 0) {
            const std::string prefix = low.substr(11);
            for (const char* opt : {"on", "off"}) {
                const std::string os(opt);
                if (os.rfind(prefix, 0) == 0) {
                    matches.push_back("/allpowers " + os);
                }
            }
            return matches;
        }

        if (low.rfind("/lock ", 0) == 0) {
            const std::string prefix = low.substr(6);
            for (const char* opt : {"on", "off"}) {
                const std::string os(opt);
                if (os.rfind(prefix, 0) == 0) {
                    matches.push_back("/lock " + os);
                }
            }
            return matches;
        }

        if (low.rfind("/portal ", 0) == 0 || low.rfind("/freeroam ", 0) == 0 ||
            low.rfind("/caughtjoin ", 0) == 0 || low.rfind("/allitems ", 0) == 0 ||
            low.rfind("/collision ", 0) == 0 || low.rfind("/friendlyfire ", 0) == 0 ||
            low.rfind("/ff ", 0) == 0 || low.rfind("/revive ", 0) == 0 ||
            low.rfind("/sharedheal ", 0) == 0 || low.rfind("/photo ", 0) == 0 ||
            low.rfind("/radar ", 0) == 0 || low.rfind("/compacthud ", 0) == 0 ||
            low.rfind("/onehit ", 0) == 0 || low.rfind("/peaceful ", 0) == 0 ||
            low.rfind("/enemiesattack ", 0) == 0 || low.rfind("/passiveanimals ", 0) == 0 ||
            low.rfind("/peacefulanimals ", 0) == 0) {
            std::string base = "/portal ";
            if (low.rfind("/freeroam ", 0) == 0) base = "/freeroam ";
            else if (low.rfind("/caughtjoin ", 0) == 0) base = "/caughtjoin ";
            else if (low.rfind("/allitems ", 0) == 0) base = "/allitems ";
            else if (low.rfind("/collision ", 0) == 0) base = "/collision ";
            else if (low.rfind("/friendlyfire ", 0) == 0) base = "/friendlyfire ";
            else if (low.rfind("/ff ", 0) == 0) base = "/ff ";
            else if (low.rfind("/revive ", 0) == 0) base = "/revive ";
            else if (low.rfind("/sharedheal ", 0) == 0) base = "/sharedheal ";
            else if (low.rfind("/photo ", 0) == 0) base = "/photo ";
            else if (low.rfind("/radar ", 0) == 0) base = "/radar ";
            else if (low.rfind("/compacthud ", 0) == 0) base = "/compacthud ";
            else if (low.rfind("/onehit ", 0) == 0) base = "/onehit ";
            else if (low.rfind("/peaceful ", 0) == 0) base = "/peaceful ";
            else if (low.rfind("/enemiesattack ", 0) == 0) base = "/enemiesattack ";
            else if (low.rfind("/passiveanimals ", 0) == 0) base = "/passiveanimals ";
            else if (low.rfind("/peacefulanimals ", 0) == 0) base = "/peacefulanimals ";
            const std::string prefix = low.substr(base.size());
            for (const char* opt : {"on", "off"}) {
                const std::string os(opt);
                if (os.rfind(prefix, 0) == 0) {
                    matches.push_back(base + os);
                }
            }
            return matches;
        }

        if (low.rfind("/emote ", 0) == 0) {
            const std::string prefix = low.substr(7);
            for (const char* opt : {"wave", "cheer", "dance", "laugh", "taunt", "help", "follow", "boss", "gg"}) {
                const std::string os(opt);
                if (os.rfind(prefix, 0) == 0) {
                    matches.push_back("/emote " + os);
                }
            }
            return matches;
        }

        if (low.rfind("/difficulty ", 0) == 0) {
            const std::string prefix = low.substr(12);
            for (const char* opt : {"easy", "normal", "hard", "nightmare", "raid"}) {
                const std::string os(opt);
                if (os.rfind(prefix, 0) == 0) {
                    matches.push_back("/difficulty " + os);
                }
            }
            return matches;
        }

        if (low.rfind("/gravity ", 0) == 0) {
            const std::string prefix = low.substr(9);
            for (const char* opt : {"moon", "low", "normal", "heavy"}) {
                const std::string os(opt);
                if (os.rfind(prefix, 0) == 0) {
                    matches.push_back("/gravity " + os);
                }
            }
            return matches;
        }

        if (low.rfind("/speed ", 0) == 0) {
            const std::string prefix = low.substr(7);
            for (const char* opt : {"slow", "normal", "fast", "turbo", "hyper"}) {
                const std::string os(opt);
                if (os.rfind(prefix, 0) == 0) {
                    matches.push_back("/speed " + os);
                }
            }
            return matches;
        }

        if (low.rfind("/scale ", 0) == 0) {
            const std::string prefix = low.substr(7);
            for (const char* opt : {"tiny", "small", "normal", "big", "giant"}) {
                const std::string os(opt);
                if (os.rfind(prefix, 0) == 0) {
                    matches.push_back("/scale " + os);
                }
            }
            return matches;
        }

        if (low.rfind("/chaos ", 0) == 0) {
            const std::string prefix = low.substr(7);
            for (const char* opt : {"roll", "off", "1", "2", "3", "4", "5"}) {
                const std::string os(opt);
                if (os.rfind(prefix, 0) == 0) {
                    matches.push_back("/chaos " + os);
                }
            }
            return matches;
        }

        if (low.rfind("/playlist ", 0) == 0) {
            const std::string prefix = low.substr(10);
            for (const char* opt : {"on", "chaos", "off"}) {
                const std::string os(opt);
                if (os.rfind(prefix, 0) == 0) {
                    matches.push_back("/playlist " + os);
                }
            }
            return matches;
        }

        if (low.rfind("/title ", 0) == 0) {
            const std::string prefix = low.substr(7);
            for (const char* opt : {"next", "clear"}) {
                const std::string os(opt);
                if (os.rfind(prefix, 0) == 0) matches.push_back("/title " + os);
            }
            for (const auto& m : GameModeManager::merit_catalog()) {
                const std::string os(m.slug);
                if (os.rfind(prefix, 0) == 0) matches.push_back("/title " + os);
            }
            return matches;
        }

        if (low.rfind("/readycheck ", 0) == 0) {
            const std::string prefix = low.substr(12);
            for (const char* opt : {"cancel", "15", "20", "30"}) {
                const std::string os(opt);
                if (os.rfind(prefix, 0) == 0) matches.push_back("/readycheck " + os);
            }
            return matches;
        }

        static constexpr const char* kCommands[] = {
            "/char ", "/goto ", "/hub", "/cu", "/cuportal", "/save", "/freeroam ", "/portal ", "/worlds", "/warp ", "/tp ", "/bring ", "/spectate", "/photo", "/radar ", "/compacthud ", "/unstuck",
            "/vote ", "/yes", "/no", "/duel ", "/accept", "/decline", "/checkpoint", "/cp", "/returncp", "/clearcp",
            "/w ", "/ready", "/readycheck", "/merits", "/title ", "/players", "/emote ", "/helpme", "/followme", "/gg",
            "/mode ", "/randommode", "/playlist ", "/nextmode", "/chaos ", "/stopround", "/hidestart", "/tagstart",
            "/huntstart", "/kothstart", "/racestart", "/infectstart", "/bossstart", "/nextboss", "/crownstart", "/lavastart", "/freezestart", "/potatostart", "/bountystart", "/bounty", "/brstart", "/battleroyale", "/br", "/hangout", "/loadout",
            "/hidetime ", "/roundtime ", "/seekers ", "/caughtjoin ", "/seekermap ",
            "/townportal", "/dropportal ", "/closeportal", "/stats", "/mvp",
            "/scores", "/resetscores", "/cutscenes ", "/allpowers ", "/allitems ",
            "/collision ", "/friendlyfire ", "/ff ", "/revive ", "/sharedheal ", "/onehit ", "/peaceful ", "/enemiesattack ", "/passiveanimals ", "/peacefulanimals ",
            "/gravity ", "/moon", "/speed ", "/turbo", "/scale ", "/tiny", "/giant", "/countdown",
            "/difficulty ", "/enemydmg ", "/enemyhp ", "/enemyspeed ",
            "/lock ", "/kick ", "/ban ", "/unban",
            "/rules", "/invite", "/leave", "/mods", "/reloadmods", "/help"
        };
        for (const char* cmd : kCommands) {
            const std::string cs(cmd);
            if (cs.rfind(low, 0) == 0) {
                matches.push_back(cs);
            }
        }
        if (mods) {
            for (const auto& mc : mods->registered_commands()) {
                const std::string cs = "/" + mc.command;
                if (cs.rfind(low, 0) == 0 &&
                    std::find(matches.begin(), matches.end(), cs) == matches.end()) {
                    matches.push_back(cs);
                }
            }
        }
        return matches;
    }

    bool try_autocomplete(const LuaModHost* mods, const CoopNetworkManager* net = nullptr) {
        if (input_.empty() || input_[0] != '/') {
            return false;
        }
        if (tab_active_ && !tab_candidates_.empty()) {
            tab_index_ = (tab_index_ + 1) % tab_candidates_.size();
            input_ = tab_candidates_[tab_index_];
            return true;
        }
        auto matches = gather_completions(input_, mods, net);
        if (matches.empty()) {
            return false;
        }
        if (matches.size() == 1) {
            input_ = matches[0];
            reset_tab_cycle();
            return true;
        }
        tab_candidates_ = std::move(matches);
        tab_active_ = true;
        tab_index_ = 0;
        if (tab_candidates_[0] == input_ && tab_candidates_.size() > 1) {
            tab_index_ = 1;
        }
        input_ = tab_candidates_[tab_index_];
        return true;
    }

    void handle_chat_typing(const OverlayKeySnapshot& keys,
                            float dt_seconds,
                            bool tab_pressed,
                            bool up_pressed,
                            bool down_pressed,
                            EngineAdapter& adapter,
                            const LuaModHost* mods,
                            const CoopNetworkManager* net = nullptr) {
        if (tab_pressed) {
            if (try_autocomplete(mods, net)) {
                history_cursor_ = -1;
                adapter.play_sound_cue("MenuLetterToggle");
            }
            return;
        }

        if (up_pressed && !history_.empty()) {
            if (history_cursor_ < 0) {
                history_cursor_ = static_cast<int>(history_.size()) - 1;
            } else if (history_cursor_ > 0) {
                --history_cursor_;
            }
            input_ = history_[static_cast<std::size_t>(history_cursor_)];
            reset_tab_cycle();
            return;
        }
        if (down_pressed && history_cursor_ >= 0) {
            if (history_cursor_ + 1 < static_cast<int>(history_.size())) {
                ++history_cursor_;
                input_ = history_[static_cast<std::size_t>(history_cursor_)];
            } else {
                history_cursor_ = -1;
                input_.clear();
            }
            reset_tab_cycle();
            return;
        }

        // Ignore text insertion while Alt/Option hotkey modifier is held (prevents macOS Opt+3 stray '3')
        if (keys.alt) {
            return;
        }

        // Backspace with initial press + smooth key-repeat when held
        if (keys.backspace) {
            if (!prev_.backspace) {
                if (!input_.empty()) {
                    input_.pop_back();
                    reset_tab_cycle();
                }
                backspace_hold_sec_ = 0.0f;
                backspace_repeat_accum_ = 0.0f;
            } else {
                backspace_hold_sec_ += std::max(0.0f, dt_seconds);
                if (backspace_hold_sec_ >= 0.38f) {
                    backspace_repeat_accum_ += std::max(0.0f, dt_seconds);
                    while (backspace_repeat_accum_ >= 0.05f) {
                        backspace_repeat_accum_ -= 0.05f;
                        if (!input_.empty()) {
                            input_.pop_back();
                            reset_tab_cycle();
                        }
                    }
                }
            }
        } else {
            backspace_hold_sec_ = 0.0f;
            backspace_repeat_accum_ = 0.0f;
        }

        auto append_char = [&](char c) {
            if (input_.size() < kMaxInputLen) {
                input_.push_back(c);
                history_cursor_ = -1;
                reset_tab_cycle();
            }
        };

        for (std::size_t i = 0; i < 26; ++i) {
            if (keys.letters[i] && !prev_.letters[i]) {
                append_char(static_cast<char>((keys.shift ? 'A' : 'a') + static_cast<int>(i)));
            }
        }
        static constexpr const char* kShiftDigits = ")!@#$%^&*(";
        for (std::size_t i = 0; i < 10; ++i) {
            if (keys.digits[i] && !prev_.digits[i]) {
                append_char(keys.shift ? kShiftDigits[i]
                                       : static_cast<char>('0' + static_cast<int>(i)));
            }
        }
        if (keys.space && !prev_.space) append_char(' ');
        if (keys.slash && !prev_.slash) append_char(keys.shift ? '?' : '/');
        if (keys.minus && !prev_.minus) append_char(keys.shift ? '_' : '-');
        if (keys.period && !prev_.period) append_char(keys.shift ? '>' : '.');
        if (keys.comma && !prev_.comma) append_char(keys.shift ? '<' : ',');
        if (keys.quote && !prev_.quote) append_char(keys.shift ? '"' : '\'');
        if (keys.semicolon && !prev_.semicolon) append_char(keys.shift ? ':' : ';');
    }

    ChatOverlayState build_chat_state(const CoopNetworkManager& net, const LuaModHost* mods) const {
        ChatOverlayState st{};
        if (password_prompt_open_) {
            st.open = true;
            st.mask_input = true;
            st.prompt_title = "SERVER PASSWORD REQUIRED";
            st.input_text = input_;
            const std::string reason = net.password_prompt_reason().empty()
                                           ? "This server is password protected."
                                           : net.password_prompt_reason();
            st.recent_lines.push_back(reason);
            st.hint_line = "TYPE PASSWORD | ENTER RECONNECT | ESC CANCEL";
            return st;
        }
        st.open = chat_open_;
        if (!chat_open_) {
            return st;
        }
        st.input_text = input_;
        if (!input_.empty() && input_[0] == '/') {
            if (tab_active_ && !tab_candidates_.empty()) {
                st.hint_line = "TAB CYCLE (" + std::to_string(tab_index_ + 1) + "/" +
                               std::to_string(tab_candidates_.size()) + ") | ENTER RUN | ESC CLOSE";
                const std::size_t total_c = tab_candidates_.size();
                const std::size_t chip_max = std::min<std::size_t>(5, total_c);
                std::size_t win_s = 0;
                if (total_c > chip_max && tab_index_ >= 2) {
                    win_s = std::min(tab_index_ - 2, total_c - chip_max);
                }
                for (std::size_t ci = win_s; ci < win_s + chip_max; ++ci) {
                    st.autocomplete_matches.push_back(tab_candidates_[ci]);
                    if (ci == tab_index_) {
                        st.autocomplete_index = static_cast<int>(ci - win_s);
                    }
                }
            } else {
                const auto matches = gather_completions(input_, mods, &net);
                if (!matches.empty()) {
                    st.hint_line = "TAB -> " + matches[0];
                    if (matches.size() > 1) {
                        st.hint_line += " (+" + std::to_string(matches.size() - 1) + " MORE)";
                    }
                    st.hint_line += " | ENTER RUN | ESC CLOSE";
                    if (matches[0].size() > input_.size()) {
                        bool pfx_ok = true;
                        for (std::size_t k = 0; k < input_.size(); ++k) {
                            if (std::tolower(static_cast<unsigned char>(matches[0][k])) !=
                                std::tolower(static_cast<unsigned char>(input_[k]))) {
                                pfx_ok = false;
                                break;
                            }
                        }
                        if (pfx_ok) {
                            st.ghost_suffix = matches[0].substr(input_.size());
                        }
                    }
                    const std::size_t chip_max = std::min<std::size_t>(5, matches.size());
                    for (std::size_t ci = 0; ci < chip_max; ++ci) {
                        st.autocomplete_matches.push_back(matches[ci]);
                    }
                    st.autocomplete_index = 0;
                } else {
                    st.hint_line = "ENTER RUN COMMAND | /help FOR LIST | ESC CLOSE";
                }
            }
        } else {
#ifdef __APPLE__
            st.hint_line = "ENTER SEND | TYPE / FOR COMMANDS | UP/DN HISTORY | ESC OR OPT+3 CLOSE";
#else
            st.hint_line = "ENTER SEND | TYPE / FOR COMMANDS | UP/DN HISTORY | ESC OR F3 CLOSE";
#endif
        }
        const auto& log = net.chat_log();
        const std::size_t start = log.size() > kMaxRecentChat ? (log.size() - kMaxRecentChat) : 0;
        for (std::size_t i = start; i < log.size(); ++i) {
            st.recent_lines.push_back(log[i].sender_name + ": " + log[i].text);
        }
        return st;
    }

    QuickMenuOverlayState build_menu_state(const CoopNetworkManager& net,
                                           const GameModeManager& gm) const {
        QuickMenuOverlayState st{};
        if (char_picker_open_) {
            st.open = true;
            st.show_row_numbers = false;
            const auto& chars = CharacterRegistry::builtins();
            const auto& cur = CharacterRegistry::find_by_id(net.local_character());
            int cur_pos = 1;
            for (std::size_t i = 0; i < chars.size(); ++i) {
                if (chars[i].id == net.local_character()) {
                    cur_pos = static_cast<int>(i) + 1;
                    break;
                }
            }
            st.title = "PLAYABLE CHARACTERS (" + std::to_string(chars.size()) + " VERIFIED)";
            st.subtitle = "Active: " + cur.display_name + " (" + std::to_string(cur_pos) + "/" +
                          std::to_string(chars.size()) + ")  |  /char <id> or /char random";
            st.footer_hint = "UP/DOWN SELECT | LEFT/RIGHT PAGE | TAB RANDOM | ENTER MORPH | ESC CLOSE";
            st.selected_index = chars.empty()
                                    ? 0
                                    : std::clamp(char_picker_selected_, 0, static_cast<int>(chars.size()) - 1);
            st.items.reserve(chars.size());
            st.shortcuts.reserve(chars.size());
            for (const auto& c : chars) {
                st.items.push_back(c.display_name + (c.id == net.local_character() ? "  (ACTIVE)" : ""));
                st.shortcuts.push_back(c.short_name);
            }
            return st;
        }
        if (emote_wheel_open_) {
            st.open = false;
            st.emote_wheel.open = true;
            st.emote_wheel.selected_index = std::clamp(emote_wheel_selected_, 0, CoopNetworkManager::kEmoteWheelCount - 1);
            const auto& cdef = CharacterRegistry::find_by_id(net.local_character());
            st.emote_wheel.character_name = cdef.display_name;
            st.emote_wheel.footer_hint = "ARROWS/WASD SPIN | ENTER/SPACE PERFORM | ESC/B CLOSE";
            st.emote_wheel.labels.reserve(CoopNetworkManager::kEmoteWheelCount);
            st.emote_wheel.subtitles.reserve(CoopNetworkManager::kEmoteWheelCount);
            for (int i = 0; i < CoopNetworkManager::kEmoteWheelCount; ++i) {
                const auto& slot = CoopNetworkManager::emote_wheel_slot(i);
                st.emote_wheel.labels.push_back(slot.label);
                std::string sub = (i == 3 && (cdef.id == CharacterId::BobbyZilch || cdef.uses_raz_rig))
                                      ? std::string("Eh, eh-eh! Eh, eh, eheh!")
                                      : std::string(slot.chat_msg);
                if (slot.coop_rally) sub += "  [+2 HP Rally]";
                if (slot.drop_ping) sub += "  [Ping Beacon]";
                st.emote_wheel.subtitles.push_back(sub);
            }
            return st;
        }
        if (portal_picker_open_) {
            st.open = true;
            const auto cat = static_cast<WorldCategory>(portal_category_);
            const auto worlds = WorldRegistry::list_by_category(cat);
            const bool is_host = (net.role() == NetworkRole::Host);
            const std::string scope_tag =
                (portal_action_mode_ == 0)
                    ? "DROP SHARED PORTAL"
                    : ((is_host && portal_action_mode_ == 2) ? "PARTY WARP" : "SOLO JUMP");
            st.title = "PSYCHIC PORTAL (" + scope_tag + ")";
            st.subtitle = "< " + std::to_string(portal_category_ + 1) + "/5: " +
                          WorldRegistry::category_label(cat) + " >";
            st.footer_hint = is_host
                                 ? "LEFT/RIGHT CATEGORY | 1-9/ENTER PICK | TAB DROP/SOLO/PARTY | ESC CLOSE"
                                 : "LEFT/RIGHT CATEGORY | 1-9/ENTER PICK | TAB DROP PORTAL/SOLO | ESC CLOSE";
            st.selected_index = worlds.empty()
                                    ? 0
                                    : std::clamp(portal_selected_, 0, static_cast<int>(worlds.size()) - 1);
            st.items.reserve(worlds.size());
            st.shortcuts.reserve(worlds.size());
            for (const auto* w : worlds) {
                st.items.push_back(w->display_name);
                st.shortcuts.push_back(w->code);
            }
            return st;
        }
        st.open = menu_open_;
        if (!menu_open_) {
            return st;
        }
        st.title = "PSYCOOPDX QUICK MENU";

        int player_count = 0;
        for (const auto& p : net.session().network_players()) {
            if (p.connected) ++player_count;
        }
        const auto& me = net.session().network_players()[net.local_global_index()];
        const auto& cdef = CharacterRegistry::find_by_id(net.local_character());
        const std::string role_tag = (net.role() == NetworkRole::Host) ? "HOST" : "CLIENT";
        const std::string lvl_tag = me.level_code.empty() ? "MENU" : me.level_code;
        st.subtitle = role_tag + " | " + cdef.display_name + " | " + lvl_tag + " | " +
                      std::to_string(player_count) + "/16 | " + mode_display_name(gm.current_mode(net));

#ifdef __APPLE__
        st.footer_hint = "UP/DOWN OR 1-9 SELECT | ENTER RUN | ESC OR OPT+2 CLOSE";
#else
        st.footer_hint = "UP/DOWN OR 1-9 SELECT | ENTER RUN | ESC OR F2 CLOSE";
#endif
        const auto actions = build_menu_actions(net, gm);
        st.selected_index = actions.empty()
                                ? 0
                                : std::clamp(menu_selected_, 0, static_cast<int>(actions.size()) - 1);
        st.items.reserve(actions.size());
        st.shortcuts.reserve(actions.size());
        st.section_breaks.reserve(actions.size());
        auto group_for_action = [](MenuActionId id) -> int {
            switch (id) {
                case MenuActionId::SwitchCharacter:
                case MenuActionId::BrowseCharacters:
                case MenuActionId::DropTownPortal:
                case MenuActionId::DropCuPortal:
                case MenuActionId::VisitCollectiveUnconscious:
                case MenuActionId::OpenWarpPortal:
                case MenuActionId::CloseMyPortal:
                case MenuActionId::DropTeamCheckpoint:
                case MenuActionId::WarpToTeamCheckpoint:
                case MenuActionId::ReturnToHub:
                case MenuActionId::SaveCoopProgress:
                    return 0; // PLAYER & TRAVEL
                case MenuActionId::OpenChat:
                case MenuActionId::DropPing:
                case MenuActionId::QuickEmote:
                case MenuActionId::WarpToTeammate:
                case MenuActionId::ToggleSpectate:
                case MenuActionId::NextSpectateTarget:
                case MenuActionId::TogglePhotoMode:
                case MenuActionId::ToggleRadar:
                case MenuActionId::ToggleCompactHud:
                case MenuActionId::ShowLeaderboard:
                case MenuActionId::ShowMerits:
                case MenuActionId::CycleMeritTitle:
                case MenuActionId::Unstuck:
                case MenuActionId::ToggleReady:
                case MenuActionId::ShowInvite:
                case MenuActionId::VoteYes:
                case MenuActionId::VoteNo:
                case MenuActionId::AcceptDuel:
                case MenuActionId::DeclineDuel:
                    return 1; // SOCIAL & HUD
                case MenuActionId::CycleMode:
                case MenuActionId::RollRandomMode:
                case MenuActionId::TogglePartyPlaylist:
                case MenuActionId::CycleChaosMutator:
                case MenuActionId::StartRound:
                case MenuActionId::NextBossStage:
                case MenuActionId::StopRound:
                case MenuActionId::SummonAll:
                case MenuActionId::StartReadyCheck:
                case MenuActionId::StartCountdown:
                    return 2; // HOST CONTROLS
                case MenuActionId::OpenJournal:
                case MenuActionId::LeaveMultiplayer:
                    return 4; // SESSION
                default:
                    return 3; // RULES & PHYSICS
            }
        };
        static constexpr const char* kGroupTitles[5] = {
            "PLAYER & TRAVEL",
            "SOCIAL & HUD",
            "HOST CONTROLS",
            "RULES & PHYSICS",
            "SESSION",
        };
        int last_group = -1;
        for (const auto& a : actions) {
            st.items.push_back(a.label);
            st.shortcuts.push_back(a.shortcut);
            const int grp = group_for_action(a.id);
            if (grp != last_group && last_group != -1) {
                st.section_breaks.push_back(kGroupTitles[grp]);
            } else {
                st.section_breaks.push_back({});
            }
            last_group = grp;
        }
        return st;
    }

    bool chat_open_ = false;
    bool password_prompt_open_ = false;
    bool menu_open_ = false;
    bool portal_picker_open_ = false;
    bool char_picker_open_ = false;
    int char_picker_selected_ = 0;
    bool emote_wheel_open_ = false;
    int emote_wheel_selected_ = 0;
    int portal_category_ = 2; // Default to Mental Worlds I
    int portal_selected_ = 0;
    int portal_action_mode_ = 0; // 0 = Drop Shared Portal, 1 = Solo Jump, 2 = Host Party Warp
    int menu_selected_ = 0;
    bool leave_confirm_armed_ = false;
    std::string input_;
    bool tab_active_ = false;
    std::vector<std::string> tab_candidates_;
    std::size_t tab_index_ = 0;
    std::vector<std::string> history_;
    int history_cursor_ = -1;
    OverlayKeySnapshot prev_{};
    float backspace_hold_sec_ = 0.0f;
    float backspace_repeat_accum_ = 0.0f;
};

} // namespace psycoop
