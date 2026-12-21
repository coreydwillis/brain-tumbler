#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace psycoop {

using SyncValue = std::variant<std::monostate, bool, std::int64_t, double, std::string>;

struct SyncChange {
    std::string key;
    SyncValue value;
    std::uint64_t revision = 0;
};

// Mirrors sm64coopdx gGlobalSyncTable / gPlayerSyncTable[i]
// Tracks dirty keys so only changed fields are replicated over the network.
class SyncTable {
public:
    using ChangeCallback = std::function<void(const std::string& key, const SyncValue& old_val, const SyncValue& new_val)>;

    void set(const std::string& key, SyncValue value, bool mark_dirty = true);
    std::optional<SyncValue> get(const std::string& key) const;

    // Drains pending local changes to serialize into a network packet
    std::vector<SyncChange> drain_dirty();

    // Returns a full snapshot of all entries (used to catch up late-joining clients)
    std::vector<SyncChange> snapshot_all() const;

    // Applies an incoming remote change if revision is newer
    bool apply_remote(const SyncChange& change);

    // Resets all entries and revision counter (used on disconnect/reconnect)
    void clear();

    void on_change(ChangeCallback cb);
    std::uint64_t revision() const { return revision_; }
    std::size_t size() const { return entries_.size(); }

    // Drops the entries but keeps counting revisions, so a player who still has an old value
    // accepts what comes next.
    void clear_entries() { entries_.clear(); }

private:
    struct Entry {
        SyncValue value;
        std::uint64_t revision = 0;
        bool dirty = false;
    };

    std::unordered_map<std::string, Entry> entries_;
    std::vector<ChangeCallback> callbacks_;
    std::uint64_t revision_ = 0;
};

} // namespace psycoop
