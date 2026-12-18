#pragma once

// Zero-dependency, cross-platform controller for the Interactive In-Game Chat Box,
// Slash-Command Console (F3 / OPT+3 / '/'), and Quick-Action Menu (F2 / OPT+2).
// Works identically across Linux (SDL 1.2), macOS (CoreGraphics), Windows (Win32),
// and headless C++ unit tests.

#include "adapter/engine_adapter.h"
#include "mods/character_registry.h"
#include "mods/gamemode_manager.h"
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

    bool is_chat_open() const { return chat_open_; }
    bool is_menu_open() const { return menu_open_; }
    bool locks_controls() const { return chat_open_ || menu_open_; }
    const std::string& current_input() const { return input_; }
    int selected_menu_index() const { return menu_selected_; }

    void tick(const OverlayKeySnapshot& keys,
              float dt_seconds,
              CoopNetworkManager& net,
              GameModeManager& gm,
              EngineAdapter& adapter,
              ChatOverlayState& out_chat,
              QuickMenuOverlayState& out_menu) {
        if (net.role() == NetworkRole::Disconnected) {
            chat_open_ = false;
            menu_open_ = false;
            leave_confirm_armed_ = false;
            input_.clear();
            history_cursor_ = -1;
            backspace_hold_sec_ = 0.0f;
            backspace_repeat_accum_ = 0.0f;
            prev_ = keys;
            out_chat = ChatOverlayState{};
            out_menu = QuickMenuOverlayState{};
            return;
        }

        const bool f2_pressed = keys.f2 && !prev_.f2;
        const bool f3_pressed = keys.f3 && !prev_.f3;
        const bool slash_pressed = keys.slash && !prev_.slash;
        const bool enter_pressed = keys.enter && !prev_.enter;
        const bool esc_pressed = keys.escape && !prev_.escape;
        const bool tab_pressed = keys.tab && !prev_.tab;
        const bool up_pressed = keys.up && !prev_.up;
        const bool down_pressed = keys.down && !prev_.down;
        const bool right_pressed = keys.right && !prev_.right;

        if (chat_open_) {
            if (esc_pressed || f3_pressed) {
                chat_open_ = false;
                input_.clear();
                history_cursor_ = -1;
                adapter.play_sound_cue("MenuCancel");
            } else if (f2_pressed) {
                chat_open_ = false;
                input_.clear();
                history_cursor_ = -1;
                menu_open_ = true;
                menu_selected_ = 0;
                leave_confirm_armed_ = false;
                adapter.play_sound_cue("MenuPopup");
            } else if (enter_pressed) {
                submit_chat_input(net, gm, adapter);
                chat_open_ = false;
                input_.clear();
                history_cursor_ = -1;
            } else {
                handle_chat_typing(keys, dt_seconds, tab_pressed, up_pressed, down_pressed, adapter);
            }
        } else if (menu_open_) {
            const auto actions = build_menu_actions(net, gm);
            if (!actions.empty()) {
                if (menu_selected_ < 0 || menu_selected_ >= static_cast<int>(actions.size())) {
                    menu_selected_ = 0;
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
                history_cursor_ = -1;
                adapter.play_sound_cue("MenuPopup");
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
            if (f2_pressed) {
                menu_open_ = true;
                menu_selected_ = 0;
                leave_confirm_armed_ = false;
                adapter.play_sound_cue("MenuPopup");
            } else if (f3_pressed) {
                chat_open_ = true;
                input_.clear();
                history_cursor_ = -1;
                adapter.play_sound_cue("MenuPopup");
            } else if (slash_pressed && !keys.shift) {
                chat_open_ = true;
                input_ = "/";
                history_cursor_ = -1;
                adapter.play_sound_cue("MenuPopup");
            }
        }

        prev_ = keys;
        out_chat = build_chat_state(net);
        out_menu = build_menu_state(net, gm);
    }

private:
    enum class MenuActionId {
        SwitchCharacter,
        OpenChat,
        DropPing,
        QuickEmote,
        WarpToTeammate,
        ShowInvite,
        CycleMode,
        StartRound,
        SummonAll,
        ToggleCutscenes,
        ResetScores,
        LeaveMultiplayer,
    };

    struct MenuAction {
        MenuActionId id;
        std::string label;
    };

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
            case GameMode::Coop:
            default: return "Co-op Campaign";
        }
    }

    static bool read_keep_cutscenes(const CoopNetworkManager& net) {
        auto v = net.session().global_sync_table().get("keep_cutscenes");
        if (v && std::holds_alternative<bool>(*v)) {
            return std::get<bool>(*v);
        }
        return true;
    }

    std::vector<MenuAction> build_menu_actions(const CoopNetworkManager& net,
                                               const GameModeManager& gm) const {
        std::vector<MenuAction> items;
        const auto& cdef = CharacterRegistry::find_by_id(net.local_character());
        const GameMode mode = gm.current_mode(net);
        const bool is_host = (net.role() == NetworkRole::Host);

        items.push_back({MenuActionId::SwitchCharacter,
                         "Switch Character (" + cdef.display_name + ")"});
        items.push_back({MenuActionId::OpenChat, "Open In-Game Chat & Commands"});
        items.push_back({MenuActionId::DropPing, "Drop Psychic Waypoint Ping"});
        items.push_back({MenuActionId::QuickEmote,
                         mode == GameMode::Coop ? "Psychic Rally (+2 HP & Emote)"
                                                : "Quick Emote & Taunt"});
        items.push_back({MenuActionId::WarpToTeammate, "Warp to Teammate"});
        if (net.relay_enabled() && !net.room_code().empty()) {
            items.push_back({MenuActionId::ShowInvite,
                             "Show Room Code (" + net.room_code() + ")"});
        } else {
            items.push_back({MenuActionId::ShowInvite,
                             "Show Session Info (UDP:" + std::to_string(net.local_port()) + ")"});
        }

        if (is_host) {
            items.push_back({MenuActionId::CycleMode,
                             "Cycle Gamemode (" + mode_display_name(mode) + ")"});
            if (mode != GameMode::Coop) {
                items.push_back({MenuActionId::StartRound, "Start / Restart Round"});
            }
            items.push_back({MenuActionId::SummonAll, "Summon All Players Here"});
            const bool keep_cs = read_keep_cutscenes(net);
            items.push_back({MenuActionId::ToggleCutscenes,
                             keep_cs ? "Cutscenes: Story Co-op (Toggle Open-World)"
                                     : "Cutscenes: Open-World (Toggle Story Co-op)"});
            if (mode != GameMode::Coop) {
                items.push_back({MenuActionId::ResetScores, "Reset Competitive Scores"});
            }
        }

        items.push_back({MenuActionId::LeaveMultiplayer,
                         leave_confirm_armed_
                             ? "CONFIRM: Leave Multiplayer -> Main Menu"
                             : "Leave Multiplayer -> Main Menu"});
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
            case MenuActionId::OpenChat:
                menu_open_ = false;
                leave_confirm_armed_ = false;
                chat_open_ = true;
                input_.clear();
                history_cursor_ = -1;
                adapter.play_sound_cue("MenuPopup");
                break;
            case MenuActionId::DropPing:
                net.send_ping(adapter);
                menu_open_ = false;
                break;
            case MenuActionId::QuickEmote:
                net.send_quick_emote(adapter);
                menu_open_ = false;
                break;
            case MenuActionId::WarpToTeammate:
                net.teleport_to_teammate(adapter);
                menu_open_ = false;
                break;
            case MenuActionId::ShowInvite:
                gm.handle_chat_command(net, &adapter, "/invite");
                adapter.play_sound_cue("MenuPopup");
                menu_open_ = false;
                break;
            case MenuActionId::CycleMode:
                gm.cycle_mode(net, &adapter);
                break;
            case MenuActionId::StartRound:
                gm.start_active_mode_round(net, &adapter);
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
            case MenuActionId::ResetScores:
                gm.reset_scores(net);
                adapter.play_sound_cue("MenuPopup");
                menu_open_ = false;
                break;
            case MenuActionId::LeaveMultiplayer:
                if (leave_confirm_armed_) {
                    leave_confirm_armed_ = false;
                    menu_open_ = false;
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
                           EngineAdapter& adapter) {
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
            if (gm.handle_chat_command(net, &adapter, text)) {
                adapter.play_sound_cue("MenuPopup");
            } else {
                adapter.show_hud_message("[psycoopdx] Unknown command. Type /help for commands.");
                adapter.play_sound_cue("Negative_no_beep");
            }
        } else {
            net.send_chat(text);
            adapter.play_sound_cue("MenuLetterToggle");
        }
    }

    bool try_autocomplete() {
        if (input_.empty() || input_[0] != '/') {
            return false;
        }
        const std::string low = to_lower_copy(input_);

        // Sub-argument completion for /char <name>
        if (low.rfind("/char ", 0) == 0) {
            const std::string prefix = low.substr(6);
            for (const auto& c : CharacterRegistry::builtins()) {
                if (c.short_name.rfind(prefix, 0) == 0 && c.short_name != prefix) {
                    input_ = "/char " + c.short_name;
                    return true;
                }
            }
            return false;
        }

        // Sub-argument completion for /mode <name>
        if (low.rfind("/mode ", 0) == 0) {
            static const std::array<const char*, 7> kModes = {
                "coop", "hide_and_seek", "tag", "figment_hunt",
                "king_of_the_mind", "mental_race", "infection"
            };
            const std::string prefix = low.substr(6);
            for (const char* m : kModes) {
                const std::string ms(m);
                if (ms.rfind(prefix, 0) == 0 && ms != prefix) {
                    input_ = "/mode " + ms;
                    return true;
                }
            }
            return false;
        }

        // Sub-argument completion for /cutscenes <on|off>
        if (low.rfind("/cutscenes ", 0) == 0) {
            const std::string prefix = low.substr(11);
            if (std::string("on").rfind(prefix, 0) == 0 && prefix != "on") {
                input_ = "/cutscenes on";
                return true;
            }
            if (std::string("off").rfind(prefix, 0) == 0 && prefix != "off") {
                input_ = "/cutscenes off";
                return true;
            }
            return false;
        }

        // Top-level slash command completion
        static const std::array<const char*, 15> kCommands = {
            "/char ", "/warp ", "/mode ", "/hidestart", "/tagstart",
            "/huntstart", "/kothstart", "/racestart", "/infectstart",
            "/scores", "/resetscores", "/cutscenes ", "/invite", "/leave", "/help"
        };
        for (const char* cmd : kCommands) {
            const std::string cs(cmd);
            if (cs.rfind(low, 0) == 0 && cs != input_) {
                input_ = cs;
                return true;
            }
        }
        return false;
    }

    void handle_chat_typing(const OverlayKeySnapshot& keys,
                            float dt_seconds,
                            bool tab_pressed,
                            bool up_pressed,
                            bool down_pressed,
                            EngineAdapter& adapter) {
        if (tab_pressed) {
            if (try_autocomplete()) {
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
            return;
        }

        // Backspace with initial press + smooth key-repeat when held
        if (keys.backspace) {
            if (!prev_.backspace) {
                if (!input_.empty()) input_.pop_back();
                backspace_hold_sec_ = 0.0f;
                backspace_repeat_accum_ = 0.0f;
            } else {
                backspace_hold_sec_ += std::max(0.0f, dt_seconds);
                if (backspace_hold_sec_ >= 0.38f) {
                    backspace_repeat_accum_ += std::max(0.0f, dt_seconds);
                    while (backspace_repeat_accum_ >= 0.05f) {
                        backspace_repeat_accum_ -= 0.05f;
                        if (!input_.empty()) input_.pop_back();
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

    ChatOverlayState build_chat_state(const CoopNetworkManager& net) const {
        ChatOverlayState st{};
        st.open = chat_open_;
        if (!chat_open_) {
            return st;
        }
        st.input_text = input_;
        if (!input_.empty() && input_[0] == '/') {
            st.hint_line = "TAB AUTOCOMPLETE | ENTER RUN COMMAND | /help FOR LIST | ESC CLOSE";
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
        st.open = menu_open_;
        if (!menu_open_) {
            return st;
        }
        st.title = "PSYCOOPDX QUICK MENU";
#ifdef __APPLE__
        st.footer_hint = "UP/DOWN SELECT | ENTER RUN | ESC OR OPT+2 CLOSE";
#else
        st.footer_hint = "UP/DOWN SELECT | ENTER RUN | ESC OR F2 CLOSE";
#endif
        const auto actions = build_menu_actions(net, gm);
        st.selected_index = actions.empty()
                                ? 0
                                : std::clamp(menu_selected_, 0, static_cast<int>(actions.size()) - 1);
        st.items.reserve(actions.size());
        for (const auto& a : actions) {
            st.items.push_back(a.label);
        }
        return st;
    }

    bool chat_open_ = false;
    bool menu_open_ = false;
    int menu_selected_ = 0;
    bool leave_confirm_armed_ = false;
    std::string input_;
    std::vector<std::string> history_;
    int history_cursor_ = -1;
    OverlayKeySnapshot prev_{};
    float backspace_hold_sec_ = 0.0f;
    float backspace_repeat_accum_ = 0.0f;
};

} // namespace psycoop
