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
#include <iterator>
#include <random>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace psycoop {

struct CoopSaveData {
    std::string slot_id;
    std::string story_id;   // which story it is, the same on every computer. Random, or empty from an older version
    std::string session;    // the room it was last saved in, also random
    std::string with;       // whose story it was, when it came from another player's room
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
    std::string story_id, session, with;
};

class CoopSaveStore {
public:
    static constexpr const char* kSlots[] = {"slot1", "slot2", "slot3"};
    // For a story that goes on after its host left, when every slot here has one. Shown only while they hold a story.
    static constexpr const char* kExtraSlots[] = {"extra1", "extra2", "extra3"};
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
        for (const char* known : kExtraSlots) {
            if (slot == known) return std::string("Extra Slot ") + slot.back();
        }
        return slot;
    }

    static std::vector<CoopStory> stories(const std::filesystem::path& dir) {
        std::vector<CoopStory> out;
        for (const char* slot : kSlots) out.push_back(story_in(dir, slot));
        for (const char* slot : kExtraSlots) {
            if (exists(dir, slot)) out.push_back(story_in(dir, slot));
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
    // The same, for a story that would be lost without one
    static std::string empty_or_extra_slot(const std::filesystem::path& dir) {
        std::string slot = empty_slot(dir);
        for (const char* extra : kExtraSlots) {
            if (slot.empty() && !exists(dir, extra)) slot = extra;
        }
        return slot;
    }

    static bool is_story_id(const std::string& id) {
        return id.size() == 16 && std::all_of(id.begin(), id.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
    }
    static std::string new_story_id() {
        std::random_device rd;
        std::string id;
        while (id.size() < 16) id += "0123456789abcdef"[rd() % 16];
        return id;
    }

    // What's here of a story, the newest if two slots have it. Empty when there's nothing.
    static CoopStory story_with_id(const std::filesystem::path& dir, const std::string& id) {
        CoopStory best;
        if (!is_story_id(id)) return best;
        for (const CoopStory& story : stories(dir)) {
            if (story.story_id == id && (best.slot.empty() || story.saved_at > best.saved_at)) best = story;
        }
        return best;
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

    static constexpr std::size_t kCopies = 5;   // older copies of each slot, one for each time it was played

    // An older copy of a slot
    struct Copy {
        CoopStory story;
        std::filesystem::path file;
    };

    // Keeps what's in a slot now as slot1-copy-<time>.save
    static bool keep_copy(const std::filesystem::path& dir, const std::string& raw_slot) {
        if (!copy_slot(dir, raw_slot)) return false;
        remove_old_copies(dir, raw_slot);
        return true;
    }

    // Newest first. Leaves out the one that's the same as the slot, and files that can't be read.
    static std::vector<Copy> copies(const std::filesystem::path& dir, const std::string& raw_slot) {
        const std::string slot = sanitize_slot_id(raw_slot);
        std::vector<Copy> out;
        if (slot.empty()) return out;
        const std::string now = text_in(slot_path(dir, slot));
        std::error_code ec;
        for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            if (!is_copy_name(it->path().filename().u8string(), slot)) continue;
            CoopSaveData data;
            if (!load_file(it->path(), slot, data)) continue;
            if (text_in(it->path()) == now) continue;
            out.push_back({as_story(data), it->path()});
        }
        std::sort(out.begin(), out.end(), [](const Copy& a, const Copy& b) {
            if (a.story.saved_at != b.story.saved_at) return a.story.saved_at > b.story.saved_at;
            const auto &x = a.file.native(), &y = b.file.native();   // -2 comes after the one without a number
            return x.size() != y.size() ? x.size() > y.size() : x > y;
        });
        return out;
    }
    static std::vector<Copy> all_copies(const std::filesystem::path& dir) {
        std::vector<Copy> out;
        const auto add = [&](const char* slot) {
            for (Copy& copy : copies(dir, slot)) out.push_back(std::move(copy));
        };
        for (const char* slot : kSlots) add(slot);
        for (const char* slot : kExtraSlots) add(slot);
        return out;
    }

    // Puts a copy back in its slot. What was there becomes a copy, or slot1-damaged-<time>.save if it can't be read.
    // When something fails, the slot stays as it was.
    static bool restore(const std::filesystem::path& dir, const Copy& copy) {
        const std::string& slot = copy.story.slot;
        const auto path = slot_path(dir, slot);
        CoopSaveData data;
        if (path.empty() || !load_file(copy.file, slot, data)) return false;
        data.saved_at_epoch = now_epoch();   // so Latest picks it
        std::filesystem::path aside;
        std::error_code ec;
        if (const CoopStory now = story_in(dir, slot); now.state == CoopStory::State::Saved) {
            if (!copy_slot(dir, slot)) return false;
            data.saved_at_epoch = std::max(data.saved_at_epoch, now.saved_at + 1);
        } else if (now.state == CoopStory::State::Unreadable) {
            aside = dir / (slot + "-damaged-" + std::to_string(data.saved_at_epoch) + ".save");
            if (std::filesystem::exists(aside, ec)) return false;
            std::filesystem::rename(path, aside, ec);
            if (ec) return false;
        }
        if (!save(dir, data)) {
            if (!aside.empty()) std::filesystem::rename(aside, path, ec);
            return false;
        }
        remove_old_copies(dir, slot);
        return true;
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
        if (is_story_id(data.story_id)) oss << "story=" << data.story_id << "\n";
        if (is_story_id(data.session)) oss << "session=" << data.session << "\n";
        if (!data.with.empty()) oss << "with=" << sanitize_field(data.with, 32) << "\n";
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
            const std::string sl = sanitize_token(lvl, 16);
            const std::string se = sanitize_field(ent, 96);
            if (sl.empty() || se.empty()) continue;
            // Preserve the previous save if the story cannot fit in the file.
            if (ccount >= kMaxCollected) return false;
            records << "C|" << sl << "|" << se << "\n";
            ++ccount;
        }
        std::size_t ecount = 0;
        for (const auto& ev : data.world_events) {
            const std::string sk = sanitize_field(ev.key, 96);
            if (sk.empty()) continue;
            if (ecount >= kMaxWorldEvents) return false;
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
            if (!out.good()) {
                out.close();
                std::filesystem::remove(tmp, ec);
                return false;
            }
        }
        const auto previous = dir / (slot + "-previous.save");
        if (CoopSaveData left; load_file(previous, slot, left)) {   // it's the only one of its kind, so it isn't written over
            std::filesystem::rename(previous, free_copy_path(dir, slot, left.saved_at_epoch), ec);
        }
        return replace_file(tmp, dst, previous);
    }

    static bool load(const std::filesystem::path& dir, const std::string& raw_slot, CoopSaveData& out) {
        const auto path = slot_path(dir, raw_slot);
        return !path.empty() && load_file(path, sanitize_slot_id(raw_slot), out);
    }

private:
    static bool load_file(const std::filesystem::path& path, const std::string& slot, CoopSaveData& out) {
        std::ifstream in(path);
        if (!in.is_open()) return false;

        std::string header;
        if (!std::getline(in, header)) return false;
        if (!header.empty() && header.back() == '\r') header.pop_back();
        if (header != kHeader) return false;

        CoopSaveData data{};
        data.slot_id = slot;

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

                std::size_t kind_num = 0;
                if (!read_count(line.substr(2, p1 - 2), static_cast<std::size_t>(WorldEventKind::InventoryItem), kind_num)
                    || kind_num < static_cast<std::size_t>(WorldEventKind::SavedVar)) return false;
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
            } else if (key == "story") {
                if (is_story_id(val)) data.story_id = val;
            } else if (key == "session") {
                if (is_story_id(val)) data.session = val;
            } else if (key == "with") {
                data.with = sanitize_field(val, 32);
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

    static CoopStory as_story(const CoopSaveData& data) {
        return {data.slot_id, CoopStory::State::Saved, data.last_level, data.progression.psi_rank, data.saved_at_epoch,
                data.story_id, data.session, data.with};
    }

    static CoopStory story_in(const std::filesystem::path& dir, const std::string& slot) {
        CoopStory story;
        story.slot = slot;
        CoopSaveData data;
        if (load(dir, slot, data)) {
            story = as_story(data);
        } else if (exists(dir, slot)) {
            story.state = CoopStory::State::Unreadable;
        }
        return story;
    }

    // Moves a finished file into place. Where the old one can't be replaced directly, it's set aside first and
    // put back if that fails, so there's always one that can be read.
    static bool replace_file(const std::filesystem::path& from, const std::filesystem::path& to, const std::filesystem::path& aside) {
        std::error_code ec, ignored;
        std::filesystem::rename(from, to, ec);
        if (!ec) return true;
        const bool had_one = std::filesystem::exists(to, ignored);
        if (had_one) {
            ec.clear();
            if (std::filesystem::exists(aside, ignored)) ec = std::make_error_code(std::errc::file_exists);
            else std::filesystem::rename(to, aside, ec);
            if (ec) {
                std::filesystem::remove(from, ignored);
                return false;
            }
        }
        std::filesystem::rename(from, to, ec);
        if (ec) {
            if (had_one) std::filesystem::rename(aside, to, ignored);
            std::filesystem::remove(from, ignored);
            return false;
        }
        if (had_one) std::filesystem::remove(aside, ignored);
        return true;
    }

    // slot1-copy-1790000000.save (or -1790000000-2 for another in the same second), and slot1-previous.save, which is left only if the game closed while replacing the slot
    static bool is_copy_name(const std::u8string& file, const std::string& slot) {
        const std::string name(file.begin(), file.end());
        const std::string start = slot + "-copy-", end = ".save";
        if (name == slot + "-previous" + end) return true;
        if (name.size() <= start.size() + end.size() || name.rfind(start, 0) != 0 || name.substr(name.size() - end.size()) != end) return false;
        return std::all_of(name.begin() + static_cast<std::ptrdiff_t>(start.size()), name.end() - static_cast<std::ptrdiff_t>(end.size()),
                           [](char c) { return (c >= '0' && c <= '9') || c == '-'; });
    }

    static bool copy_slot(const std::filesystem::path& dir, const std::string& raw_slot) {
        const std::string slot = sanitize_slot_id(raw_slot);
        CoopSaveData data;
        if (!load(dir, slot, data)) return false;
        const std::string text = text_in(slot_path(dir, slot));
        std::error_code ec, ignored;
        for (int n = 1; std::filesystem::exists(copy_path(dir, slot, data.saved_at_epoch, n), ec); ++n) {
            if (text_in(copy_path(dir, slot, data.saved_at_epoch, n)) == text) return true;   // it has one already
        }
        const auto tmp = dir / ("." + slot + "-copy.tmp");
        std::filesystem::copy_file(slot_path(dir, slot), tmp, std::filesystem::copy_options::overwrite_existing, ec);
        if (!ec && text_in(tmp) == text) std::filesystem::rename(tmp, free_copy_path(dir, slot, data.saved_at_epoch), ec);
        else if (!ec) ec = std::make_error_code(std::errc::no_space_on_device);   // a full disk can cut it short
        if (ec) std::filesystem::remove(tmp, ignored);
        return !ec;
    }

    static std::filesystem::path copy_path(const std::filesystem::path& dir, const std::string& slot, std::int64_t saved_at, int n) {
        return dir / (slot + "-copy-" + std::to_string(std::max<std::int64_t>(0, saved_at)) + (n > 1 ? "-" + std::to_string(n) : "") + ".save");
    }
    static std::filesystem::path free_copy_path(const std::filesystem::path& dir, const std::string& slot, std::int64_t saved_at) {
        int n = 1;
        std::error_code ec;
        while (std::filesystem::exists(copy_path(dir, slot, saved_at, n), ec)) ++n;
        return copy_path(dir, slot, saved_at, n);
    }

    static std::string text_in(const std::filesystem::path& file) {
        std::ifstream in(file, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }

    static void remove_old_copies(const std::filesystem::path& dir, const std::string& slot) {
        const std::vector<Copy> all = copies(dir, slot);
        std::error_code ec;
        for (std::size_t i = kCopies; i < all.size(); ++i) std::filesystem::remove(all[i].file, ec);
    }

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
