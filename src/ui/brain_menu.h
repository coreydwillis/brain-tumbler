#pragma once

// The multiplayer main menu, inside the game's own brain menu (level STMU). The Lua side
// (kSharedLuaHelperChunkMenu) relabels the doors and reports the one the player picks. This side
// shows that door's panel, then starts the session. Raz only jumps through the door once hosting or
// connecting has worked, so going back never has to undo anything. See docs/in-game-menu.md.

#include "core/config.h"
#include "core/session_start.h"
#include "mods/character_registry.h"
#include "mods/world_registry.h"
#include "net/lan_discovery.h"
#include "net/network_manager.h"
#include "net/online_lobbies.h"
#include "ui/ingame_overlay_controller.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <functional>
#include <future>
#include <iterator>
#include <optional>
#include <random>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace psycoop {

struct JoinTarget {
    std::string host;
    std::uint16_t port = 27777;
    std::string room_code;    // empty for a direct address
    std::string fingerprint;  // empty when the invite has none
};

inline std::optional<std::uint16_t> parse_menu_port(const std::string& text) {
    if (text.empty() || text.size() > 5 ||
        !std::all_of(text.begin(), text.end(), [](unsigned char c) { return std::isdigit(c) != 0; })) {
        return std::nullopt;
    }
    const int port = std::stoi(text);
    if (port < 1 || port > 65535) return std::nullopt;
    return static_cast<std::uint16_t>(port);
}

// Reads what a player can type to join: a room code (CAMP-482), an invite (CODE@server:port, with an
// optional #FINGERPRINT), a direct invite (PSY-XXXX-XXXX-XXXX) or an address (IP or name, with an
// optional port).
inline std::optional<JoinTarget> parse_join_target(const std::string& typed, const std::string& relay_host,
                                                   std::uint16_t relay_port) {
    std::string text = trim_copy(typed);
    JoinTarget out;
    const auto upper = [](std::string s) {
        for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return s;
    };
    const auto valid_host = [](const std::string& h) {
        return !h.empty() && h.size() <= 253 && std::all_of(h.begin(), h.end(), [](unsigned char c) {
            return std::isalnum(c) != 0 || c == '.' || c == '-';
        });
    };
    const auto digits = [](const std::string& s) {
        return std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
    };
    const auto valid_room = [&](const std::string& r) {
        return r.size() >= 2 && r.size() <= 32 && !digits(r) && std::all_of(r.begin(), r.end(), [](unsigned char c) {
            return std::isalnum(c) != 0 || c == '-' || c == '_';
        });
    };
    const auto split_port = [&](const std::string& s, std::uint16_t fallback) {
        const std::size_t colon = s.rfind(':');
        out.host = trim_copy(s.substr(0, colon));
        out.port = fallback;
        if (colon != std::string::npos) {
            const auto port = parse_menu_port(trim_copy(s.substr(colon + 1)));
            if (!port) return false;
            out.port = *port;
        }
        return valid_host(out.host);
    };

    if (const std::size_t hash = text.rfind('#'); hash != std::string::npos) {
        for (char c : upper(text.substr(hash + 1))) {
            if (std::isalnum(static_cast<unsigned char>(c)) != 0) out.fingerprint.push_back(c);
        }
        // A broken fingerprint can't check the host, so don't join as if it did
        if (out.fingerprint.size() != 16) return std::nullopt;
        text = trim_copy(text.substr(0, hash));
    }
    if (text.empty()) return std::nullopt;

    if (const std::size_t at = text.find('@'); at != std::string::npos) {
        out.room_code = trim_copy(text.substr(0, at));
        if (!valid_room(out.room_code) || !split_port(text.substr(at + 1), 27779)) return std::nullopt;
        return out;
    }
    if (upper(text).rfind("PSY-", 0) == 0) {
        std::string hex;
        for (char c : text.substr(4)) {
            if (c == '-' || c == ' ') continue;
            if (std::isxdigit(static_cast<unsigned char>(c)) == 0) return std::nullopt;
            hex.push_back(c);
        }
        if (hex.size() != 12) return std::nullopt;
        const auto byte = [&](std::size_t i) { return std::stoi(hex.substr(i * 2, 2), nullptr, 16); };
        out.host = std::to_string(byte(0)) + "." + std::to_string(byte(1)) + "." + std::to_string(byte(2)) + "." +
                   std::to_string(byte(3));
        out.port = static_cast<std::uint16_t>(byte(4) * 256 + byte(5));
        if (out.port == 0) return std::nullopt;
        return out;
    }
    if (text.find('.') != std::string::npos || text.find(':') != std::string::npos || upper(text) == "LOCALHOST") {
        if (!split_port(text, 27777)) return std::nullopt;
        return out;
    }
    if (!valid_room(text) || relay_host.empty()) return std::nullopt;
    // Servers match room codes exactly. The ones we make are capitals, so "camp-482" means CAMP-482.
    const std::size_t dash = text.find('-');
    const bool made_by_us = dash != std::string::npos && dash > 0 && text.size() - dash == 4 &&
                            digits(text.substr(dash + 1)) &&
                            std::all_of(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(dash),
                                        [](unsigned char c) { return std::isalpha(c) != 0; });
    out.room_code = made_by_us ? upper(text) : text;
    out.host = relay_host;
    out.port = relay_port;
    return out;
}

inline std::string random_room_code() {
    static constexpr const char* kWords[] = {"CAMP", "BRAIN", "GOGGLE", "RAZ", "MIND", "FORD", "LILI", "SASHA", "MILLA"};
    std::random_device rd;
    return std::string(kWords[rd() % std::size(kWords)]) + "-" + std::to_string(100 + rd() % 900);
}

class BrainMenu {
public:
    using StartFn = std::function<bool(const CoopConfig&)>;

    static constexpr float kPollSec = 0.1f;
    static constexpr float kJumpTimeoutSec = 10.0f;  // the jump takes about 5 seconds
    static constexpr float kLanGameSec = 6.0f;       // forget a LAN game this long after its last beacon
    static constexpr float kOnlineRefreshSec = 5.0f;
    static constexpr std::size_t kMaxTyped = 96;

    void configure(const CoopConfig& cfg, StartFn start) {
        enabled_ = is_menu_mode(cfg);
        cfg_ = cfg;
        start_ = std::move(start);
        online_ = uses_relay(cfg);
        public_ = cfg.public_listing;
    }

    bool enabled() const { return enabled_; }
    bool is_open() const { return panel_ != Panel::None; }
    const std::string& character() const { return cfg_.character; }

    // Call after the overlay's own tick. While a panel is open it replaces what the overlay shows.
    void tick(const OverlayKeySnapshot& keys, float dt, CoopNetworkManager& net, EngineAdapter& adapter,
              ChatOverlayState& out_chat, QuickMenuOverlayState& out_menu) {
        if (!enabled_) return;
        const bool offline = net.role() == NetworkRole::Disconnected;
        const std::string level = adapter.is_lua_ready() ? adapter.get_current_level_code() : std::string();
        if (level != "STMU") {
            close_panel();
            state_ = State::Idle;
            release_keys_ = false;
            // Keep the hold through a load that hasn't named its level yet
            if (offline) net.hold_world_entry(true);
            else if (!level.empty()) net.hold_world_entry(false);
            prev_ = keys;
            return;
        }

        const bool password = offline && net.needs_password_prompt();
        if (offline) {
            net.hold_world_entry(true);
            state_ = State::Idle; // it failed or was left. The network manager says why.
        } else if (state_ == State::Idle) {
            close_panel();
            state_ = State::Connecting; // trying again with a password
        }

        if (state_ == State::Connecting && net.is_connected()) {
            close_panel();
            adapter.execute_game_lua("if __psycoop_brain_menu_jump then __psycoop_brain_menu_jump() end");
            state_ = State::Jumping;
            jump_sec_ = 0.0f;
        }
        if (state_ == State::Jumping) {
            jump_sec_ += dt;
            if (adapter.read_script_number("__psycoop_menu_jump") == 2 || jump_sec_ >= kJumpTimeoutSec) {
                net.hold_world_entry(false); // the network manager now loads the level
                state_ = State::Entering;
            }
        }

        const bool ready = !release_keys_;
        if (release_keys_ && !any_action_key(keys)) release_keys_ = false;
        // The key that closes a panel is still down for a moment. Raz stays put until it's up, or the
        // game would take it as picking the door again.
        const bool hold_raz = is_open() || state_ == State::Connecting || password || !ready;
        poll_sec_ += dt;
        if (poll_sec_ >= kPollSec) {
            poll_sec_ = 0.0f;
            const bool leave_alone = state_ == State::Jumping || state_ == State::Entering;
            adapter.execute_game_lua("if __psycoop_brain_menu_tick then __psycoop_brain_menu_tick(" +
                                     std::string(leave_alone ? "-1" : (hold_raz ? "1" : "0")) + ") end");
            const int door = adapter.read_script_number("__psycoop_menu_door");
            if (door > 0) {
                adapter.execute_game_lua("__psycoop_menu_door = 0");
                if (offline && !password && !is_open()) open_door(door, adapter);
            }
        }

        if (state_ == State::Connecting) {
            if (ready && pressed(keys.escape, prev_.escape)) {
                net.stop();
                state_ = State::Idle;
                release_keys_ = true;
                adapter.play_sound_cue("MenuCancel");
            } else {
                out_menu = QuickMenuOverlayState{};
                out_menu.open = true;
                out_menu.show_row_numbers = false;
                out_menu.title = "JOINING";
                out_menu.subtitle = "Connecting to " + joining_;
                out_menu.footer_hint = "ESC CANCEL";
                out_menu.items = {"Please wait..."};
                out_menu.shortcuts = {""};
            }
        } else if (is_open()) {
            if (ready) handle_keys(keys, dt, adapter);
            if (panel_ == Panel::JoinOnline) update_online(dt);
            if (panel_ == Panel::JoinLocal) update_lan(dt);
            if (is_open()) draw(out_chat, out_menu);
        }
        prev_ = keys;
    }

private:
    enum class State { Idle, Connecting, Jumping, Entering };
    enum class Panel { None, Host, JoinOnline, JoinLocal, JoinCode, Player };
    enum class Action { StartHost, ToggleOnline, TogglePublic, SwitchServerList, TypeCode, JoinOnline, JoinLan, PickCharacter, Back };
    static constexpr int kFirstLobbyRow = 2;
    struct Row {
        std::string label;
        std::string badge;
        Action action = Action::Back;
        std::size_t index = 0;
    };
    struct LanGame {
        DiscoveredLobby lobby;
        float age_sec = 0.0f;
    };

    static bool pressed(bool now, bool before) { return now && !before; }
    static bool any_action_key(const OverlayKeySnapshot& k) {
        return k.enter || k.space || k.escape || k.letters['e' - 'a'];
    }

    void open_door(int door, EngineAdapter& adapter) {
        // Doors count from New Game: 1 Host, 2 Join, 3 Player. Door 4 stays the game's own Options.
        if (door > 3) return;
        panel_ = door == 1 ? Panel::Host : (door == 2 ? Panel::JoinOnline : Panel::Player);
        selected_ = 0;
        error_.clear();
        release_keys_ = true;
        if (panel_ == Panel::JoinOnline) reset_online_list();
        if (panel_ == Panel::Player) {
            const auto& all = CharacterRegistry::builtins();
            for (std::size_t i = 0; i < all.size(); ++i) {
                if (all[i].short_name == cfg_.character) selected_ = static_cast<int>(i);
            }
        }
        adapter.play_sound_cue("MenuPopup");
    }

    void close_panel() {
        lan_.close();
        panel_ = Panel::None;
    }

    std::vector<Row> rows() const {
        std::vector<Row> out;
        if (panel_ == Panel::Host) {
            out.push_back({"Start Hosting", "", Action::StartHost});
            if (!cfg_.relay_host.empty()) {
                out.push_back({"Play Online", online_ ? "ON" : "OFF", Action::ToggleOnline});
                if (online_) out.push_back({"Show in Public List", public_ ? "ON" : "OFF", Action::TogglePublic});
            }
            out.push_back({"Back", "", Action::Back});
        } else if (panel_ == Panel::JoinOnline || panel_ == Panel::JoinLocal) {
            const bool online = panel_ == Panel::JoinOnline;
            out.push_back({online ? "Local Servers" : "Online Servers", "", Action::SwitchServerList});
            out.push_back({"Join by Code", "", Action::TypeCode});
            if (online) {
                for (std::size_t i = 0; i < online_games_.rooms.size(); ++i) {
                    const auto& room = online_games_.rooms[i];
                    out.push_back({room.name + (room.has_password ? "  (password)" : ""),
                                   room.compatible ? std::to_string(room.players) + "/" + std::to_string(room.capacity)
                                                   : "VERSION MISMATCH", Action::JoinOnline, i});
                }
            } else {
                for (std::size_t i = 0; i < lan_games_.size(); ++i) {
                    const auto& lobby = lan_games_[i].lobby;
                    const std::string name = lobby.server_name.empty() ? lobby.host_name + "'s Lobby" : lobby.server_name;
                    out.push_back({name + (lobby.has_password ? "  (password)" : ""),
                                   std::to_string(lobby.player_count) + "/" + std::to_string(lobby.max_players), Action::JoinLan, i});
                }
            }
            out.push_back({"Back", "", Action::Back});
        } else if (panel_ == Panel::Player) {
            const auto& all = CharacterRegistry::builtins();
            for (std::size_t i = 0; i < all.size(); ++i) {
                out.push_back({all[i].display_name, all[i].short_name == cfg_.character ? "PICKED" : "",
                               Action::PickCharacter, i});
            }
        }
        return out;
    }

    void handle_keys(const OverlayKeySnapshot& keys, float dt, EngineAdapter& adapter) {
        const bool confirm = pressed(keys.enter, prev_.enter);
        const bool back = pressed(keys.escape, prev_.escape);
        if (panel_ == Panel::JoinCode) {
            if (back) {
                panel_ = code_back_;
                error_.clear();
                adapter.play_sound_cue("MenuCancel");
            } else if (confirm) {
                if (const auto target = parse_join_target(typed_, cfg_.relay_host, cfg_.relay_port)) {
                    join(*target, target->room_code.empty() ? target->host : target->room_code, adapter);
                } else {
                    error_ = "That isn't a room code, invite or address.";
                    adapter.play_sound_cue("AlertDefault");
                }
            } else {
                type(keys, dt);
            }
            return;
        }

        const std::vector<Row> list = rows();
        const int total = static_cast<int>(list.size());
        selected_ = std::clamp(selected_, 0, total - 1);
        constexpr std::size_t kW = 'w' - 'a';
        constexpr std::size_t kS = 's' - 'a';
        const bool up = repeat(keys.up || keys.letters[kW], prev_.up || prev_.letters[kW], dt, up_sec_);
        const bool down = repeat(keys.down || keys.letters[kS], prev_.down || prev_.letters[kS], dt, down_sec_);
        const bool left = pressed(keys.left, prev_.left);
        const bool right = pressed(keys.right, prev_.right);
        if (back) {
            leave_panel(adapter);
        } else if (up || down) {
            selected_ = (selected_ + (down ? 1 : total - 1)) % total;
            error_.clear();
            adapter.play_sound_cue("MenuLetterToggle");
        } else if (panel_ == Panel::Player && (left || right)) {
            selected_ = std::clamp(selected_ + (right ? 10 : -10), 0, total - 1);
            adapter.play_sound_cue("MenuLetterToggle");
        } else if (confirm || pressed(keys.space, prev_.space)) {
            run(list[static_cast<std::size_t>(selected_)], adapter);
        }
    }

    void run(const Row& row, EngineAdapter& adapter) {
        switch (row.action) {
        case Action::StartHost:
            host(adapter);
            return;
        case Action::JoinOnline: {
            const auto& room = online_games_.rooms[row.index];
            if (!room.compatible) {
                error_ = "This room uses a different version of PsyCoopDX.";
                adapter.play_sound_cue("AlertDefault");
                return;
            }
            join({cfg_.relay_host, cfg_.relay_port, room.room_code, ""}, row.label, adapter);
            return;
        }
        case Action::JoinLan: {
            JoinTarget target;
            target.host = lan_games_[row.index].lobby.host_ip;
            target.port = lan_games_[row.index].lobby.game_port;
            join(target, row.label, adapter);
            return;
        }
        case Action::PickCharacter:
            cfg_.character = CharacterRegistry::builtins()[row.index].short_name;
            leave_panel(adapter);
            return;
        case Action::Back:
            leave_panel(adapter);
            return;
        case Action::ToggleOnline:
            online_ = !online_;
            break;
        case Action::TogglePublic:
            public_ = !public_;
            break;
        case Action::SwitchServerList:
            if (panel_ == Panel::JoinOnline) {
                panel_ = Panel::JoinLocal;
                lan_games_.clear();
                lan_listening_ = lan_.open_listener();
            } else {
                panel_ = Panel::JoinOnline;
                lan_.close();
                reset_online_list();
            }
            error_.clear();
            break;
        case Action::TypeCode:
            code_back_ = panel_;
            panel_ = Panel::JoinCode;
            error_.clear();
            break;
        }
        adapter.play_sound_cue("MenuLetterToggle");
    }

    void leave_panel(EngineAdapter& adapter) {
        close_panel();
        release_keys_ = true;
        adapter.play_sound_cue("MenuCancel");
    }

    void host(EngineAdapter& adapter) {
        CoopConfig cfg = cfg_;
        cfg.mode = "host";
        cfg.skip_intro = true; // the doors replace New Game, so hosting has to load the level itself
        cfg.public_listing = online_ && public_;
        if (!online_) {
            cfg.room_code.clear();
        } else if (cfg.room_code.empty()) {
            cfg.room_code = random_room_code();
        }
        begin(cfg, cfg.server_name,
              "Couldn't host. Is another game already using UDP port " + std::to_string(cfg.port) + "?", adapter);
    }

    void join(const JoinTarget& target, const std::string& shown, EngineAdapter& adapter) {
        // The host's rules apply, so start from the defaults and keep only what belongs to the player
        CoopConfig cfg;
        cfg.mode = "client";
        cfg.player_name = cfg_.player_name;
        cfg.character = cfg_.character;
        cfg.show_radar = cfg_.show_radar;
        cfg.compact_hud = cfg_.compact_hud;
        cfg.discord_presence = cfg_.discord_presence;
        cfg.discord_invites = cfg_.discord_invites;
        cfg.discord_app_id = cfg_.discord_app_id;
        cfg.start_level.clear();
        cfg.host_ip = target.host;
        cfg.port = target.port;
        if (!target.room_code.empty()) {
            cfg.relay_host = target.host;
            cfg.relay_port = target.port;
            cfg.room_code = target.room_code;
            cfg.host_fingerprint = target.fingerprint;
        }
        begin(cfg, shown, "Couldn't find " + target.host + ".", adapter);
    }

    void begin(const CoopConfig& cfg, const std::string& shown, const std::string& failure, EngineAdapter& adapter) {
        joining_ = shown.size() > 40 ? shown.substr(0, 40) + "..." : shown;
        if (start_ && start_(cfg)) {
            close_panel();
            error_.clear();
            state_ = State::Connecting;
            adapter.play_sound_cue("MenuPopup");
        } else {
            error_ = failure;
            adapter.play_sound_cue("AlertDefault");
        }
    }

    void reset_online_list() {
        online_games_ = {};
        online_loaded_ = false;
        online_refresh_sec_ = 0.0f;
    }

    void update_online(float dt) {
        if (cfg_.relay_host.empty()) return;
        online_refresh_sec_ -= dt;
        if (!online_query_.valid() && online_refresh_sec_ <= 0.0f) {
            online_refresh_sec_ = kOnlineRefreshSec;
            try {
                online_query_ = std::async(std::launch::async, query_online_lobbies, cfg_.relay_host, cfg_.relay_port);
            } catch (const std::system_error&) {
                online_loaded_ = true;
            }
        }
        if (!online_query_.valid() || online_query_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;

        OnlineLobbyList updated = online_query_.get();
        const int index = selected_ - kFirstLobbyRow;
        if (index >= 0) {
            if (static_cast<std::size_t>(index) >= online_games_.rooms.size()) {
                selected_ = kFirstLobbyRow + static_cast<int>(updated.rooms.size()); // Back
            } else {
                const auto& code = online_games_.rooms[index].room_code;
                const auto it = std::find_if(updated.rooms.begin(), updated.rooms.end(), [&](const OnlineLobby& room) {
                    return room.room_code == code;
                });
                selected_ = it == updated.rooms.end() ? 0 : kFirstLobbyRow + static_cast<int>(it - updated.rooms.begin());
            }
        }
        online_games_ = std::move(updated);
        online_loaded_ = true;
    }

    void update_lan(float dt) {
        for (auto& g : lan_games_) g.age_sec += dt;
        DiscoveredLobby found;
        while (lan_.poll_lobby(found)) {
            const auto it = std::find_if(lan_games_.begin(), lan_games_.end(), [&](const LanGame& g) {
                return g.lobby.host_ip == found.host_ip && g.lobby.game_port == found.game_port;
            });
            if (it != lan_games_.end()) *it = LanGame{found, 0.0f};
            else if (lan_games_.size() < 12) add_lan_game(found);
        }
        for (std::size_t i = 0; i < lan_games_.size();) {
            if (lan_games_[i].age_sec < kLanGameSec) {
                ++i;
                continue;
            }
            // Keep the cursor on the same lobby or on Back as entries expire.
            const int row = kFirstLobbyRow + static_cast<int>(i);
            if (selected_ == row) selected_ = 0;
            else if (selected_ > row) --selected_;
            lan_games_.erase(lan_games_.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }

    void add_lan_game(const DiscoveredLobby& lobby) {
        const bool on_back = selected_ == kFirstLobbyRow + static_cast<int>(lan_games_.size());
        lan_games_.push_back(LanGame{lobby, 0.0f});
        if (on_back) ++selected_;
    }

    void type(const OverlayKeySnapshot& keys, float dt) {
        if (keys.alt) return;
        if (repeat(keys.backspace, prev_.backspace, dt, backspace_sec_) && !typed_.empty()) typed_.pop_back();
        for (char c : typed_characters(keys, prev_)) {
            if (typed_.size() < kMaxTyped) typed_.push_back(c);
            error_.clear();
        }
    }

    // True on the press, then every 0.08 s once held for 0.4 s
    static bool repeat(bool now, bool before, float dt, float& held) {
        if (!now || !before) {
            held = 0.0f;
            return now;
        }
        held += dt;
        if (held < 0.4f) return false;
        held -= 0.08f;
        return true;
    }

    void draw(ChatOverlayState& out_chat, QuickMenuOverlayState& out_menu) const {
        out_menu = QuickMenuOverlayState{};
        if (panel_ == Panel::JoinCode) {
            out_chat = ChatOverlayState{};
            out_chat.open = true;
            out_chat.prompt_title = "JOIN BY CODE";
            out_chat.input_text = typed_;
            out_chat.recent_lines.push_back(error_.empty() ? "Room code, invite or address, such as CAMP-482" : error_);
            out_chat.hint_line = "TYPE | ENTER JOIN | ESC BACK";
            return;
        }
        out_menu.open = true;
        out_menu.show_row_numbers = false;
        out_menu.footer_hint = "UP/DOWN SELECT | ENTER PICK | ESC BACK";
        const auto def = CharacterRegistry::find_by_short_name(cfg_.character);
        const std::string who = cfg_.player_name + " as " + (def ? def->display_name : std::string("Raz"));
        if (panel_ == Panel::Host) {
            out_menu.title = "HOST A GAME";
            out_menu.subtitle = who + "  |  " + (cfg_.gamemode.empty() ? std::string("coop") : cfg_.gamemode) + "  |  " +
                                WorldRegistry::friendly_name(cfg_.start_level.empty() ? "CAMA" : cfg_.start_level);
        } else if (panel_ == Panel::JoinOnline) {
            out_menu.title = "JOIN A GAME / ONLINE";
            if (cfg_.relay_host.empty()) out_menu.subtitle = "No PsyNet directory is configured.";
            else if (!online_loaded_) out_menu.subtitle = "Looking for public games...";
            else if (!online_games_.reachable) out_menu.subtitle = "Couldn't reach PsyNet. Retrying...";
            else if (online_games_.rooms.empty()) out_menu.subtitle = "No public games right now.";
            else out_menu.subtitle = "Public games on PsyNet";
        } else if (panel_ == Panel::JoinLocal) {
            out_menu.title = "JOIN A GAME / LOCAL";
            if (!lan_listening_) out_menu.subtitle = "Couldn't start local discovery.";
            else out_menu.subtitle = lan_games_.empty() ? "Looking for games on your network..." : "Games on your network";
        } else {
            out_menu.title = "CHOOSE A CHARACTER";
            out_menu.subtitle = "Playing " + who;
            out_menu.footer_hint = "UP/DOWN SELECT | LEFT/RIGHT PAGE | ENTER PICK | ESC BACK";
        }
        if (!error_.empty()) out_menu.subtitle = error_;
        for (const Row& r : rows()) {
            out_menu.items.push_back(r.label);
            out_menu.shortcuts.push_back(r.badge);
        }
        out_menu.selected_index = std::clamp(selected_, 0, static_cast<int>(out_menu.items.size()) - 1);
    }

    bool enabled_ = false;
    CoopConfig cfg_;
    StartFn start_;
    State state_ = State::Idle;
    Panel panel_ = Panel::None;
    Panel code_back_ = Panel::JoinOnline;
    int selected_ = 0;
    bool online_ = false;
    bool public_ = true;
    bool release_keys_ = false;
    float poll_sec_ = kPollSec;
    float jump_sec_ = 0.0f;
    float up_sec_ = 0.0f;
    float down_sec_ = 0.0f;
    float backspace_sec_ = 0.0f;
    std::string typed_;
    std::string error_;
    std::string joining_;
    LanDiscovery lan_;
    bool lan_listening_ = false;
    std::vector<LanGame> lan_games_;
    std::future<OnlineLobbyList> online_query_;
    OnlineLobbyList online_games_;
    bool online_loaded_ = false;
    float online_refresh_sec_ = 0.0f;
    OverlayKeySnapshot prev_{};
};

} // namespace psycoop
