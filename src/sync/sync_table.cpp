#include "sync/sync_table.h"

namespace psycoop {

void SyncTable::set(const std::string& key, SyncValue value, bool mark_dirty) {
    auto it = entries_.find(key);
    SyncValue old_val = (it != entries_.end()) ? it->second.value : SyncValue{std::monostate{}};
    if (it != entries_.end() && it->second.value == value) {
        return;
    }

    ++revision_;
    entries_[key] = Entry{value, revision_, mark_dirty};

    for (const auto& cb : callbacks_) {
        cb(key, old_val, value);
    }
}

std::optional<SyncValue> SyncTable::get(const std::string& key) const {
    auto it = entries_.find(key);
    if (it == entries_.end()) {
        return std::nullopt;
    }
    return it->second.value;
}

std::vector<SyncChange> SyncTable::drain_dirty() {
    std::vector<SyncChange> out;
    for (auto& [key, entry] : entries_) {
        if (entry.dirty) {
            out.push_back(SyncChange{key, entry.value, entry.revision});
            entry.dirty = false;
        }
    }
    return out;
}

std::vector<SyncChange> SyncTable::snapshot_all() const {
    std::vector<SyncChange> out;
    out.reserve(entries_.size());
    for (const auto& [key, entry] : entries_) {
        out.push_back(SyncChange{key, entry.value, entry.revision});
    }
    return out;
}

bool SyncTable::apply_remote(const SyncChange& change) {
    auto it = entries_.find(change.key);
    if (it != entries_.end() && it->second.revision >= change.revision) {
        return false;
    }

    SyncValue old_val = (it != entries_.end()) ? it->second.value : SyncValue{std::monostate{}};
    if (change.revision > revision_) {
        revision_ = change.revision;
    }
    entries_[change.key] = Entry{change.value, change.revision, false};

    for (const auto& cb : callbacks_) {
        cb(change.key, old_val, change.value);
    }
    return true;
}

void SyncTable::clear() {
    entries_.clear();
    revision_ = 0;
}

void SyncTable::on_change(ChangeCallback cb) {
    callbacks_.push_back(std::move(cb));
}

} // namespace psycoop
