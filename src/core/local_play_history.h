#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <utility>

namespace psycoop {

// Local, optional totals. No player names, identifiers or network requests are stored.
class LocalPlayHistory {
public:
    struct Totals {
        std::int64_t seconds = 0, rounds = 0, wins = 0;
    };
    enum class Phase { Other, Active, Ended };

    void configure(std::filesystem::path path) {
        flush();
        path_ = std::move(path);
        enabled_ = false;
        totals_.clear();
        pending_ = {};
        pending_mode_.clear();
        reset_round();
        if (path_.empty()) return;
        std::ifstream in(path_);
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream row(line);
            char type = 0;
            row >> type;
            if (type == 'E') {
                int value = -1;
                if (row >> value && (value == 0 || value == 1)) enabled_ = value != 0;
            } else if (type == 'S') {
                std::string mode;
                Totals delta;
                if (row >> mode >> delta.seconds >> delta.rounds >> delta.wins &&
                    valid_mode(mode) && delta.seconds >= 0 && delta.seconds <= 3600 &&
                    delta.rounds >= 0 && delta.rounds <= 1 && delta.wins >= 0 && delta.wins <= delta.rounds) {
                    add(totals_[mode], delta);
                }
            }
        }
    }

    bool enabled() const { return enabled_ && !path_.empty(); }
    void reset_observation() {
        if (flush()) reset_round();
    }
    bool set_enabled(bool value) {
        if (enabled_ == value && !path_.empty()) return true;
        if (path_.empty() || !flush() || !append(value ? "E 1\n" : "E 0\n")) return false;
        enabled_ = value;
        reset_round();
        return true;
    }
    bool clear() {
        if (path_.empty()) return false;
        std::error_code ec;
        std::filesystem::create_directories(path_.parent_path(), ec);
        std::ofstream out(path_, std::ios::trunc);
        out << "E " << (enabled_ ? 1 : 0) << '\n';
        out.close();
        if (!out) return false;
        totals_.clear();
        pending_ = {};
        pending_mode_.clear();
        reset_round();
        return true;
    }
    Totals totals(const std::string& mode = {}) const {
        Totals result;
        for (const auto& [name, value] : totals_) if (mode.empty() || mode == name) add(result, value);
        if (mode.empty() || mode == pending_mode_) add(result, pending_);
        return result;
    }

    // Call once per second while connected. A missing winner list means the host's
    // result has not arrived yet. Repeated end frames never count a second round.
    void observe(const std::string& mode, std::int64_t round, Phase phase, bool present,
                 const std::string* winners, unsigned slot, float x, float y, float z) {
        if (!enabled()) return;
        if (!valid_mode(mode) || phase == Phase::Other) {
            if (!flush()) return;
            reset_round();
            return;
        }
        if (mode != round_mode_ || round != round_) {
            if (!flush()) return;
            reset_round();
            round_mode_ = mode;
            round_ = round;
        }
        if (phase == Phase::Active && present) {
            if (finished_) return;
            participated_ = true;
            const float dx = x - x_, dy = y - y_, dz = z - z_;
            if (!position_ || dx * dx + dy * dy + dz * dz >= 25.0f) {
                idle_ = 0;
                x_ = x; y_ = y; z_ = z;
                position_ = true;
            } else if (idle_ < 61) {
                ++idle_;
            }
            if (idle_ < 60) {
                pending_mode_ = mode;
                ++pending_.seconds;
                if (pending_.seconds >= 30) flush();
            }
        } else if (phase == Phase::Ended && participated_ && !finished_ && winners) {
            pending_mode_ = mode;
            ++pending_.rounds;
            const std::string token = "," + std::to_string(slot) + ",";
            if (winners->find(token) != std::string::npos) ++pending_.wins;
            finished_ = true;
            flush();
        } else if (!present && phase == Phase::Active) {
            position_ = false;
            flush();
        }
    }

    bool flush() {
        if (!pending_.seconds && !pending_.rounds) return true;
        std::ostringstream row;
        row << "S " << pending_mode_ << ' ' << pending_.seconds << ' '
            << pending_.rounds << ' ' << pending_.wins << '\n';
        if (!append(row.str())) return false;
        add(totals_[pending_mode_], pending_);
        pending_ = {};
        pending_mode_.clear();
        return true;
    }

private:
    static bool valid_mode(const std::string& mode) {
        return !mode.empty() && mode.size() <= 48 &&
            std::all_of(mode.begin(), mode.end(), [](char c) {
                return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
            }) && mode != "coop" && mode != "freeroam" && mode.rfind("mod_", 0) != 0;
    }
    static void add(Totals& a, const Totals& b) {
        a.seconds += b.seconds; a.rounds += b.rounds; a.wins += b.wins;
    }
    bool append(const std::string& text) {
        std::error_code ec;
        std::filesystem::create_directories(path_.parent_path(), ec);
        std::ofstream out(path_, std::ios::app);
        out << text;
        out.close();
        return static_cast<bool>(out);
    }
    void reset_round() {
        round_mode_.clear(); round_ = -1; idle_ = 0;
        position_ = participated_ = finished_ = false;
    }
    std::filesystem::path path_;
    bool enabled_ = false, position_ = false, participated_ = false, finished_ = false;
    int idle_ = 0;
    float x_ = 0, y_ = 0, z_ = 0;
    std::int64_t round_ = -1;
    std::string round_mode_, pending_mode_;
    Totals pending_;
    std::map<std::string, Totals> totals_;
};

} // namespace psycoop
