#pragma once
// Who can't come back into a room, by the ID in net/player_id.h, by address on a LAN and by name online.

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace psycoop {

struct Ban {
    std::string id;       // empty for someone whose game sent none
    std::string name;     // as they asked for it, without the "(2)" that the room added
    std::string address;  // only in LAN and direct IP games
};

// A small file that only this user can read, replaced in one step
inline bool write_private_file(const std::filesystem::path& path, const std::string& text) {
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    std::filesystem::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        std::filesystem::permissions(tmp, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write, ec);
        out << text;
        out.close();
        if (!out) return false;
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        // Some Windows runtimes won't rename over an existing file
        std::filesystem::remove(path, ec);
        std::filesystem::rename(tmp, path, ec);
    }
    const bool written = !ec;
    if (!written) std::filesystem::remove(tmp, ec);
    return written;
}

// Empty when there's no such file, or it's too big to be one of ours
inline std::optional<std::string> read_small_file(const std::filesystem::path& path) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > 1024 * 1024) return std::nullopt;
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

class BanList {
public:
    static constexpr std::size_t kMax = 1000;

    const std::vector<Ban>& all() const { return bans_; }
    std::size_t size() const { return bans_.size(); }
    void clear() { bans_.clear(); }

    // The newest are kept when there are too many
    void add(const Ban& ban) {
        if (ban.id.empty() && ban.name.empty() && ban.address.empty()) return;
        std::erase_if(bans_, [&](const Ban& b) {
            return b.id == ban.id && (!b.id.empty() || (same_name(b.name, ban.name) && b.address == ban.address));
        });
        if (bans_.size() >= kMax) bans_.erase(bans_.begin());
        bans_.push_back(ban);
    }
    std::size_t remove(const std::string& name) {
        return std::erase_if(bans_, [&](const Ban& b) { return same_name(b.name, name); });
    }
    // Names count online. On a LAN the address says more, and two friends can have the same name.
    bool has(const std::string& id, const std::string& name, const std::string& address) const {
        return std::any_of(bans_.begin(), bans_.end(), [&](const Ban& b) {
            if (!id.empty() && b.id == id) return true;
            return address.empty() ? !b.name.empty() && same_name(b.name, name) : b.address == address;
        });
    }

    // One line each: "ban", the ID or -, the address or -, then the name
    std::string text() const {
        std::string out;
        for (const Ban& b : bans_) {
            out += "ban " + (b.id.empty() ? "-" : b.id) + " " + (b.address.empty() ? "-" : b.address) + " " + b.name + "\n";
        }
        return out;
    }
    static std::optional<Ban> read_line(const std::string& line) {
        std::istringstream in(line);
        std::string kind;
        Ban ban;
        if (!(in >> kind >> ban.id >> ban.address) || kind != "ban") return std::nullopt;
        if (ban.id == "-") ban.id.clear();
        if (ban.address == "-") ban.address.clear();
        in.get();
        std::getline(in, ban.name);
        while (!ban.name.empty() && ban.name.back() == '\r') ban.name.pop_back();
        return ban;
    }

private:
    static bool same_name(const std::string& a, const std::string& b) {
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
            return std::tolower(x) == std::tolower(y);
        });
    }
    std::vector<Ban> bans_;
};

} // namespace psycoop
