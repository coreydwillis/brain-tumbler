#pragma once

#include <algorithm>
#include <cstddef>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace psycoop {

// Keeps players' names, chat and room codes out of the log, because people post it with their problems.
// A name becomes "Player 1", "Player 2" and so on, in the order this game first heard of them.
// What's on screen isn't changed.
class LogNames {
public:
    // The launcher only puts sessions with this in their first line in a problem report. Older ones have names.
    static constexpr const char* kMark = ", names left out";

    void add_player(const std::string& name) {
        if (name.empty() || is_plain(name)) return;
        const std::lock_guard<std::mutex> lock(mutex_);
        if (knows(name)) return;
        add(name, "Player " + std::to_string(++players_));
    }

    void add_room(const std::string& code) {
        if (code.empty()) return;
        const std::lock_guard<std::mutex> lock(mutex_);
        if (!knows(code)) add(code, "(room code)");
    }

    // The line as it goes in the log
    std::string clean(const std::string& line) const {
        static constexpr std::string_view kOurs = "[multiplayer] ";
        const std::lock_guard<std::mutex> lock(mutex_);
        if (full_) return "(left out, because there were too many names)";
        if (line.compare(0, kOurs.size(), kOurs) == 0) return std::string(kOurs) + replace(line.substr(kOurs.size()));
        // Chat, and what a server's admin types
        if (line.compare(0, 9, "[Whisper ") == 0) return "[Whisper] (left out)";
        if (line.compare(0, 9, "[server] ") == 0) return "[server] (left out)";
        for (const auto& w : words_) {
            const std::string from = "[" + w.text + "] ";
            if (line.size() >= from.size() && std::equal(from.begin(), from.end(), line.begin(), same)) return "[" + w.shown + "] (left out)";
        }
        // Chat from someone who didn't pick a name
        if (const std::size_t end = line.find("] "); end != std::string::npos && line[0] == '[' && is_plain(line.substr(1, end - 1))) {
            return line.substr(0, end + 2) + "(left out)";
        }
        return replace(line);
    }

private:
    struct Word {
        std::string text;
        std::string shown;
    };

    static char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
    static bool same(char a, char b) { return lower(a) == lower(b); }
    static bool in_word(char c) {
        return (c >= '0' && c <= '9') || (lower(c) >= 'a' && lower(c) <= 'z') || static_cast<unsigned char>(c) >= 0x80;
    }

    // Names that players who didn't pick one have, which would only turn "Player 2" into "Player 1 2"
    static bool is_plain(const std::string& name) {
        if (name == "Host" || name == "Server") return true;
        // Only as many digits as a player's place has: "Player 5551234567" is a name someone picked
        if (name.compare(0, 6, "Player") != 0 || name.size() > 9) return false;
        return name.find_first_not_of(" 0123456789", 6) == std::string::npos;
    }

    bool knows(const std::string& text) const {
        return std::any_of(words_.begin(), words_.end(), [&](const Word& w) { return w.text == text; });
    }

    void add(const std::string& text, std::string shown) {
        // Forgetting one could let it into the log later, so nothing more is written instead
        if (words_.size() >= kMost) {
            full_ = true;
            return;
        }
        words_.push_back({text, std::move(shown)});
    }

    std::string replace(const std::string& line) const {
        std::string out;
        out.reserve(line.size());
        for (std::size_t at = 0; at < line.size();) {
            const Word* best = nullptr;   // the longest, so "Raz" doesn't leave the rest of "Raz the Great"
            for (const auto& w : words_) {
                if ((!best || w.text.size() > best->text.size()) && is_at(line, at, w.text)) best = &w;
            }
            if (best) {
                out += best->shown;
                at += best->text.size();
            } else {
                out.push_back(line[at++]);
            }
        }
        return out;
    }

    // Whole words only, so a player named "a" doesn't change every word
    static bool is_at(const std::string& line, std::size_t at, const std::string& text) {
        if (line.size() - at < text.size() || !std::equal(text.begin(), text.end(), line.begin() + static_cast<std::ptrdiff_t>(at), same)) return false;
        const std::size_t end = at + text.size();
        return !(at > 0 && in_word(line[at - 1]) && in_word(text.front())) &&
               !(end < line.size() && in_word(line[end]) && in_word(text.back()));
    }

    static constexpr std::size_t kMost = 4096;
    mutable std::mutex mutex_;
    std::vector<Word> words_;
    int players_ = 0;
    bool full_ = false;
};

inline LogNames& log_names() {
    static LogNames names;
    return names;
}

} // namespace psycoop
