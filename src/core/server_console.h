#pragma once

// Console for a dedicated server. psycoopdx-server drops each line an admin types into a spool
// folder; the game picks the files up twice a second and runs them as if the host had typed them
// in chat (so /kick, /mode, /playlist and the rest work with no one at the keyboard). Plain text
// goes out as a chat message from the server. Every few seconds the game writes status.json there,
// which the server tool prints.
//
// The folder lives in the server user's own data directory, so only that user can add commands,
// the same person who could type them into the game window.

#include "adapter/engine_adapter.h"
#include "mods/gamemode_manager.h"
#include "net/network_manager.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <variant>
#include <vector>

namespace psycoop {

class ServerConsole {
public:
    static constexpr std::size_t kMaxFileBytes = 8 * 1024;
    static constexpr std::size_t kMaxLineBytes = 256;
    static constexpr std::size_t kMaxFilesPerTick = 32;

    // invite: the room's online invite, shown in status.json (empty for LAN)
    void configure(const std::string& dir, const std::string& invite = {}) {
        dir_ = dir.empty() ? std::filesystem::path{} : std::filesystem::path(dir);
        invite_ = invite;
    }
    bool enabled() const { return !dir_.empty(); }
    const std::filesystem::path& dir() const { return dir_; }

    // Splits a spool file into commands: one per line, control characters dropped, blank lines
    // skipped, each cut to kMaxLineBytes.
    static std::vector<std::string> parse_commands(const std::string& text) {
        std::vector<std::string> out;
        std::string line;
        auto flush = [&] {
            const auto b = line.find_first_not_of(' ');
            if (b != std::string::npos) {
                const auto e = line.find_last_not_of(' ');
                std::string t = line.substr(b, e - b + 1);
                if (t.size() > kMaxLineBytes) t.resize(kMaxLineBytes);
                out.push_back(std::move(t));
            }
            line.clear();
        };
        for (char ch : text) {
            const unsigned char c = static_cast<unsigned char>(ch);
            if (c == '\n' || c == '\r') {
                flush();
            } else if (c == '\t') {
                line.push_back(' ');
            } else if (c >= 0x20 && c != 0x7F) {
                line.push_back(ch);
            }
        }
        flush();
        return out;
    }

    static std::string json_escape(const std::string& in) {
        std::string out;
        for (unsigned char c : in) {
            if (c == '"') out += "\\\"";
            else if (c == '\\') out += "\\\\";
            else if (c >= 0x20 && c != 0x7F) out.push_back(static_cast<char>(c));
        }
        return out;
    }

    static std::string status_json(const CoopNetworkManager& net, const std::string& mode_name,
                                   const std::string& invite, std::int64_t unix_now) {
        const auto& players = net.session().network_players();
        std::ostringstream names;
        int count = 0;
        for (std::size_t i = 0; i < players.size(); ++i) {
            if (!players[i].connected) continue;
            if (!net.is_mode_player(i)) continue;
            if (count++) names << ",";
            names << "\"" << json_escape(players[i].display_name) << "\"";
        }
        const int max_players = static_cast<int>(kMaxPlayers) - (net.dedicated_server() ? 1 : 0);
        std::ostringstream o;
        o << "{\"online\":" << (net.role() == NetworkRole::Host ? "true" : "false")
          << ",\"room\":\"" << json_escape(net.room_code()) << "\""
          << ",\"invite\":\"" << json_escape(invite) << "\""
          << ",\"mode\":\"" << json_escape(mode_name) << "\""
          << ",\"players\":" << count << ",\"max_players\":" << max_players
          << ",\"names\":[" << names.str() << "]"
          << ",\"updated\":" << unix_now << "}\n";
        return o.str();
    }

    // Takes up to kMaxFilesPerTick spool files, oldest name first, and deletes them.
    std::vector<std::string> take_pending() {
        std::vector<std::string> cmds;
        if (dir_.empty()) return cmds;
        std::error_code ec;
        std::vector<std::filesystem::path> files;
        for (std::filesystem::directory_iterator it(dir_, ec), end; !ec && it != end; it.increment(ec)) {
            const auto& p = it->path();
            if (p.extension() != ".cmd") continue;
            // Regular files only; a link could point the game at some other file
            if (it->symlink_status(ec).type() != std::filesystem::file_type::regular) continue;
            files.push_back(p);
        }
        std::sort(files.begin(), files.end());
        if (files.size() > kMaxFilesPerTick) files.resize(kMaxFilesPerTick);
        for (const auto& p : files) {
            std::error_code fec;
            const auto size = std::filesystem::file_size(p, fec);
            std::string text;
            if (!fec && size <= kMaxFileBytes) {
                std::ifstream in(p, std::ios::binary);
                text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
            }
            std::filesystem::remove(p, fec);
            for (auto& c : parse_commands(text)) cmds.push_back(std::move(c));
        }
        return cmds;
    }

    void write_status(const std::string& body) {
        if (dir_.empty()) return;
        std::error_code ec;
        const auto tmp = dir_ / "status.json.tmp";
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) return;
            out << body;
        }
        // rename won't replace an existing file on Windows, so remove it and try again
        const auto dst = dir_ / "status.json";
        std::filesystem::rename(tmp, dst, ec);
        if (ec) {
            std::filesystem::remove(dst, ec);
            ec.clear();
            std::filesystem::rename(tmp, dst, ec);
            if (ec) std::filesystem::remove(tmp, ec);
        }
    }

    void tick(float dt, CoopNetworkManager& net, GameModeManager& gm, EngineAdapter& adapter) {
        if (dir_.empty()) return;
        poll_accum_ += dt;
        status_accum_ += dt;
        if (poll_accum_ >= 0.5f) {
            poll_accum_ = 0.0f;
            for (const auto& cmd : take_pending()) {
                adapter.show_hud_message("[server] > " + cmd);
                if (cmd[0] == '/') {
                    if (!gm.handle_chat_command(net, &adapter, cmd)) {
                        adapter.show_hud_message("[server] Unknown command: " + cmd);
                    }
                } else if (net.role() != NetworkRole::Disconnected) {
                    net.send_chat(cmd);
                }
            }
        }
        if (status_accum_ >= 5.0f) {
            status_accum_ = 0.0f;
            const auto now = std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            std::string mode_name;
            if (auto v = net.session().global_sync_table().get("gamemode"); v && std::holds_alternative<std::string>(*v)) {
                mode_name = std::get<std::string>(*v);
            }
            write_status(status_json(net, mode_name, invite_, static_cast<std::int64_t>(now)));
        }
    }

private:
    std::filesystem::path dir_;
    std::string invite_;
    float poll_accum_ = 0.0f;
    float status_accum_ = 4.0f;
};

} // namespace psycoop
