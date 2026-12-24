#pragma once

// Clean-room, zero-dependency persistent multiplayer Co-op save store.
// Saves and restores the Host's Co-op world state (current level, shared PSI
// progression, collected items per level, and synced WorldEvents / story flags)
// across Linux, macOS, and Windows using atomic writes.

#include "sync/sync_types.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace psycoop {

struct CoopSaveData {
    std::string slot_id;
    std::int64_t saved_at_epoch = 0;
    std::string last_level = "CAMA";
    SavedProgression progression{};
    std::vector<std::pair<std::string, std::string>> collected_entities; // (level_code, entity_name)
    std::vector<WorldEvent> world_events;
};

// What a save slot has in it, for the menus
struct CoopStory {
    enum class State { Empty, Saved, Unreadable };
    std::string slot;
    State state = State::Empty;
    std::string last_level;
    int psi_rank = 0;
    std::int64_t saved_at = 0;
};

class CoopSaveStore {
public:
    static constexpr const char* kSlots[] = {"slot1", "slot2", "slot3"};
    static constexpr const char* kHeader = "BRAINTUMBLERSAVE1";
    static constexpr std::size_t kMaxCollected = 8192;
    static constexpr std::size_t kMaxWorldEvents = 2048;

    static std::string sanitize_slot_id(const std::string& raw) {
        std::string out;
        out.reserve(std::min<std::size_t>(raw.size(), 24));
        for (unsigned char c : raw) {
            if (out.size() >= 24) break;
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-') {
                out.push_back(static_cast<char>(c));
            } else if (c >= 'A' && c <= 'Z') {
                out.push_back(static_cast<char>(std::tolower(c)));
            }
        }
        if (out.empty() || out == "new" || out == "none" || out == "unsaved") {
            return {};
        }
        return out;
    }

    // "Slot 2" for "slot2"
    static std::string slot_name(const std::string& slot) {
        for (const char* known : kSlots) {
            if (slot == known) return std::string("Slot ") + slot.back();
        }
        return slot;
    }

    static std::vector<CoopStory> stories(const std::filesystem::path& dir) {
        std::vector<CoopStory> out;
        for (const char* slot : kSlots) {
            CoopStory story;
            story.slot = slot;
            CoopSaveData data;
            if (load(dir, slot, data)) {
                story.state = CoopStory::State::Saved;
                story.last_level = data.last_level;
                story.psi_rank = data.progression.psi_rank;
                story.saved_at = data.saved_at_epoch;
            } else if (exists(dir, slot)) {
                story.state = CoopStory::State::Unreadable;
            }
            out.push_back(std::move(story));
        }
        return out;
    }

    // The first slot with nothing in it, or "" when there isn't one
    static std::string empty_slot(const std::filesystem::path& dir) {
        for (const char* slot : kSlots) {
            if (!exists(dir, slot)) return slot;
        }
        return {};
    }

    // The slot of the story played last. With no story yet, the first empty slot.
    static std::string latest_slot(const std::vector<CoopStory>& all) {
        const CoopStory* best = nullptr;
        for (const CoopStory& story : all) {
            if (story.state == CoopStory::State::Saved && (!best || story.saved_at > best->saved_at)) best = &story;
        }
        for (const CoopStory& story : all) {
            if (!best && story.state == CoopStory::State::Empty) best = &story;
        }
        return best ? best->slot : std::string();
    }

    // Empties a slot. What was in it is kept as slot1-erased.save, until the slot is erased again.
    static bool erase(const std::filesystem::path& dir, const std::string& raw_slot) {
        const auto from = slot_path(dir, raw_slot);
        if (from.empty()) return false;
        const auto to = dir / (sanitize_slot_id(raw_slot) + "-erased.save");
        std::error_code ec;
        std::filesystem::remove(to, ec);
        ec.clear();
        std::filesystem::rename(from, to, ec);
        return !ec;
    }

    // "5 min ago". Empty when the time isn't known.
    static std::string ago(std::int64_t saved_at, std::int64_t now) {
        if (saved_at <= 0 || saved_at > now + 60) return {};
        const std::int64_t min = (now - saved_at) / 60;
        if (min < 1) return "just now";
        if (min < 60) return std::to_string(min) + " min ago";
        if (min < 24 * 60) return std::to_string(min / 60) + (min < 120 ? " hour ago" : " hours ago");
        const std::int64_t days = min / (24 * 60);
        return std::to_string(days) + (days == 1 ? " day ago" : " days ago");
    }
    static std::int64_t now_epoch() {
        return static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());
    }

    static std::filesystem::path default_saves_dir() {
        if (const char* dir = std::getenv("BRAIN_TUMBLER_SAVES_DIR"); dir && dir[0] != '\0') return std::filesystem::path(dir);
#if defined(_WIN32)
        if (const char* appdata = std::getenv("LOCALAPPDATA"); appdata && appdata[0] != '\0') {
            return std::filesystem::path(appdata) / "BrainTumblerMultiplayer" / "saves";
        }
        return std::filesystem::path("brain_tumbler_saves");
#elif defined(__APPLE__)
        if (const char* home = std::getenv("HOME"); home && home[0] != '\0') {
            return std::filesystem::path(home) / "Library" / "Application Support" / "BrainTumblerMultiplayer" / "saves";
        }
        return std::filesystem::path("brain_tumbler_saves");
#else
        if (const char* home = std::getenv("HOME"); home && home[0] != '\0') {
            return std::filesystem::path(home) / ".local" / "share" / "brain-tumbler-multiplayer" / "saves";
        }
        return std::filesystem::path("brain_tumbler_saves");
#endif
    }

    static std::filesystem::path slot_path(const std::filesystem::path& dir, const std::string& raw_slot) {
        const std::string slot = sanitize_slot_id(raw_slot);
        if (slot.empty()) return {};
        return dir / (slot + ".save");
    }

    static bool exists(const std::filesystem::path& dir, const std::string& raw_slot) {
        const auto p = slot_path(dir, raw_slot);
        if (p.empty()) return false;
        std::error_code ec;
        return std::filesystem::is_regular_file(p, ec);
    }

    static bool remove(const std::filesystem::path& dir, const std::string& raw_slot) {
        const auto p = slot_path(dir, raw_slot);
        if (p.empty()) return false;
        std::error_code ec;
        return std::filesystem::remove(p, ec);
    }

    static bool save(const std::filesystem::path& dir, const CoopSaveData& data) {
        const std::string slot = sanitize_slot_id(data.slot_id);
        if (slot.empty() || dir.empty()) return false;
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        if (ec) return false;

        const std::int64_t now_epoch = data.saved_at_epoch > 0
            ? data.saved_at_epoch
            : static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::seconds>(
                  std::chrono::system_clock::now().time_since_epoch()).count());

        std::ostringstream oss;
        oss << kHeader << "\n";
        oss << "slot=" << slot << "\n";
        oss << "saved_at=" << now_epoch << "\n";
        oss << "last_level=" << sanitize_token(data.last_level.empty() ? "CAMA" : data.last_level, 16) << "\n";
        oss << "psi_rank=" << data.progression.psi_rank << "\n";
        oss << "arrowheads=" << data.progression.arrowheads << "\n";
        oss << "psi_cards=" << data.progression.psi_cards << "\n";
        oss << "psi_cores=" << data.progression.psi_cores << "\n";
        oss << "cobwebs=" << data.progression.cobwebs << "\n";
        oss << "unlocked_powers=" << data.progression.unlocked_powers << "\n";
        oss << "unlocked_minds=" << data.progression.unlocked_minds_mask << "\n";
        oss << "collected_brains=" << data.progression.collected_brains_mask << "\n";
        oss << "scavenger_items=" << data.progression.scavenger_items_mask << "\n";
        std::ostringstream records;
        std::size_t ccount = 0;
        for (const auto& [lvl, ent] : data.collected_entities) {
            if (ccount >= kMaxCollected) break;
            const std::string sl = sanitize_token(lvl, 16);
            const std::string se = sanitize_field(ent, 96);
            if (sl.empty() || se.empty()) continue;
            records << "C|" << sl << "|" << se << "\n";
            ++ccount;
        }
        std::size_t ecount = 0;
        for (const auto& ev : data.world_events) {
            if (ecount >= kMaxWorldEvents) break;
            const std::string sk = sanitize_field(ev.key, 96);
            if (sk.empty()) continue;
            records << "E|" << static_cast<unsigned>(ev.kind)
                << "|" << sanitize_field(ev.scope, 32)
                << "|" << sk
                << "|" << (ev.is_number ? 1 : 0)
                << "|" << sanitize_field(ev.value, 96) << "\n";
            ++ecount;
        }
        // How many there really are, so a file that was cut short can be told apart
        oss << "collected_count=" << ccount << "\n";
        oss << "event_count=" << ecount << "\n";
        oss << records.str();

        const auto dst = dir / (slot + ".save");
        const auto tmp = dir / ("." + slot + ".save.tmp");
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out.is_open()) return false;
            const std::string payload = oss.str();
            out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
            out.flush();
            if (!out.good()) return false;
        }
        std::filesystem::rename(tmp, dst, ec);
        if (ec) {
            std::filesystem::remove(dst, ec);
            ec.clear();
            std::filesystem::rename(tmp, dst, ec);
            if (ec) {
                std::filesystem::remove(tmp, ec);
                return false;
            }
        }
        return true;
    }

    static bool load(const std::filesystem::path& dir, const std::string& raw_slot, CoopSaveData& out) {
        const auto path = slot_path(dir, raw_slot);
        if (path.empty()) return false;
        std::ifstream in(path);
        if (!in.is_open()) return false;

        std::string header;
        if (!std::getline(in, header)) return false;
        if (!header.empty() && header.back() == '\r') header.pop_back();
        if (header != kHeader) return false;

        CoopSaveData data{};
        data.slot_id = sanitize_slot_id(raw_slot);

        bool has_level = false;
        constexpr std::size_t kMissing = static_cast<std::size_t>(-1); // more than any save holds
        std::size_t collected_count = kMissing;
        std::size_t event_count = kMissing;
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;

            if (line.size() > 2 && line[0] == 'C' && line[1] == '|') {
                if (data.collected_entities.size() >= kMaxCollected) continue;
                const std::size_t sep = line.find('|', 2);
                if (sep == std::string::npos) continue;
                const std::string lvl = sanitize_token(line.substr(2, sep - 2), 16);
                const std::string ent = sanitize_field(line.substr(sep + 1), 96);
                if (!lvl.empty() && !ent.empty()) {
                    data.collected_entities.emplace_back(lvl, ent);
                }
                continue;
            }
            if (line.size() > 2 && line[0] == 'E' && line[1] == '|') {
                if (data.world_events.size() >= kMaxWorldEvents) continue;
                const std::size_t p1 = line.find('|', 2);
                if (p1 == std::string::npos) continue;
                const std::size_t p2 = line.find('|', p1 + 1);
                if (p2 == std::string::npos) continue;
                const std::size_t p3 = line.find('|', p2 + 1);
                if (p3 == std::string::npos) continue;
                const std::size_t p4 = line.find('|', p3 + 1);
                if (p4 == std::string::npos) continue;

                const unsigned kind_num = static_cast<unsigned>(std::strtoul(line.substr(2, p1 - 2).c_str(), nullptr, 10));
                if (kind_num > static_cast<unsigned>(WorldEventKind::InventoryItem)) continue;
                WorldEvent ev{};
                ev.kind = static_cast<WorldEventKind>(kind_num);
                ev.scope = sanitize_field(line.substr(p1 + 1, p2 - p1 - 1), 32);
                ev.key = sanitize_field(line.substr(p2 + 1, p3 - p2 - 1), 96);
                ev.is_number = (line.substr(p3 + 1, p4 - p3 - 1) == "1");
                ev.value = sanitize_field(line.substr(p4 + 1), 96);
                if (!ev.key.empty()) {
                    data.world_events.push_back(std::move(ev));
                }
                continue;
            }

            const std::size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = line.substr(0, eq);
            const std::string val = line.substr(eq + 1);

            if (key == "saved_at") {
                data.saved_at_epoch = std::strtoll(val.c_str(), nullptr, 10);
            } else if (key == "last_level") {
                const std::string lvl = sanitize_token(val, 16);
                if (!lvl.empty()) data.last_level = lvl;
                has_level = !lvl.empty();
            } else if (key == "collected_count") {
                if (!read_count(val, kMaxCollected, collected_count)) return false;
            } else if (key == "event_count") {
                if (!read_count(val, kMaxWorldEvents, event_count)) return false;
            } else if (key == "psi_rank") {
                data.progression.psi_rank = static_cast<std::uint16_t>(std::strtoul(val.c_str(), nullptr, 10));
            } else if (key == "arrowheads") {
                data.progression.arrowheads = static_cast<std::uint16_t>(std::strtoul(val.c_str(), nullptr, 10));
            } else if (key == "psi_cards") {
                data.progression.psi_cards = static_cast<std::uint16_t>(std::strtoul(val.c_str(), nullptr, 10));
            } else if (key == "psi_cores") {
                data.progression.psi_cores = static_cast<std::uint16_t>(std::strtoul(val.c_str(), nullptr, 10));
            } else if (key == "cobwebs") {
                data.progression.cobwebs = static_cast<std::uint16_t>(std::strtoul(val.c_str(), nullptr, 10));
            } else if (key == "unlocked_powers") {
                data.progression.unlocked_powers = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 10));
            } else if (key == "unlocked_minds") {
                data.progression.unlocked_minds_mask = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 10));
            } else if (key == "collected_brains") {
                data.progression.collected_brains_mask = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 10));
            } else if (key == "scavenger_items") {
                data.progression.scavenger_items_mask = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 10));
            }
        }

        // A damaged file isn't a story, so it's never saved over
        if (!has_level || data.collected_entities.size() < collected_count || data.world_events.size() < event_count) return false;
        out = std::move(data);
        return true;
    }

private:
    static bool read_count(const std::string& text, std::size_t most, std::size_t& out) {
        std::size_t n = 0;
        const char* end = text.data() + text.size();
        const auto read = std::from_chars(text.data(), end, n);
        if (read.ec != std::errc{} || read.ptr != end || n > most) return false;
        out = n;
        return true;
    }

    static std::string sanitize_token(const std::string& in, std::size_t max_len) {
        std::string out;
        out.reserve(std::min(in.size(), max_len));
        for (unsigned char c : in) {
            if (out.size() >= max_len) break;
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') {
                out.push_back(static_cast<char>(c));
            }
        }
        return out;
    }

    static std::string sanitize_field(const std::string& in, std::size_t max_len) {
        std::string out;
        out.reserve(std::min(in.size(), max_len));
        for (unsigned char c : in) {
            if (out.size() >= max_len) break;
            if (c < 0x20 || c == 0x7F || c == '|' || c == '\n' || c == '\r') continue;
            out.push_back(static_cast<char>(c));
        }
        return out;
    }
};

} // namespace psycoop
