#pragma once

#include "sync/sync_types.h"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace psycoop {

enum EntityFlags : std::uint32_t {
    kEntityActive    = 1u << 0,
    kEntityCollected = 1u << 1, // Figment, arrowhead, brain, cobweb, baggage
    kEntityOpened    = 1u << 2, // Door, gate, vault, switch
    kEntityDefeated  = 1u << 3, // Censor, boss, enemy
};

struct EntityState {
    std::uint32_t entity_id = 0; // Stable FNV-1a hash of entity name within level
    std::string level_code;
    Vec3 position{};
    Vec3 rotation_deg{};
    std::uint16_t health = 0;
    std::uint32_t flags = kEntityActive;
    std::uint32_t revision = 0;
    std::string entity_name; // Optional Psychonauts Lua script object name (for FindScriptObject)
};

// Stable 32-bit FNV-1a hash for mapping Psychonauts Lua entity names -> compact entity_id
inline std::uint32_t hash_entity_name(const std::string& name) {
    std::uint32_t h = 2166136261u;
    for (unsigned char c : name) {
        h ^= c;
        h *= 16777619u;
    }
    return h;
}

class EntitySyncStore {
public:
    bool apply(const EntityState& state) {
        const std::uint64_t key = make_key(state.level_code, state.entity_id);
        auto it = states_.find(key);
        if (it != states_.end() && it->second.revision >= state.revision) {
            return false;
        }
        states_[key] = state;
        return true;
    }

    const EntityState* find(const std::string& level_code, std::uint32_t entity_id) const {
        auto it = states_.find(make_key(level_code, entity_id));
        return (it != states_.end()) ? &it->second : nullptr;
    }

    std::vector<EntityState> list_for_level(const std::string& level_code) const {
        std::vector<EntityState> out;
        for (const auto& [_, st] : states_) {
            if (st.level_code == level_code) {
                out.push_back(st);
            }
        }
        return out;
    }

    std::vector<std::pair<std::string, std::string>> list_all_collected() const {
        std::vector<std::pair<std::string, std::string>> out;
        for (const auto& [_, st] : states_) {
            if ((st.flags & kEntityCollected) && !st.level_code.empty() && !st.entity_name.empty()) {
                out.emplace_back(st.level_code, st.entity_name);
            }
        }
        return out;
    }

    void clear() { states_.clear(); }

private:
    static std::uint64_t make_key(const std::string& level_code, std::uint32_t entity_id) {
        const std::uint32_t lvl_hash = hash_entity_name(level_code);
        return (static_cast<std::uint64_t>(lvl_hash) << 32) | entity_id;
    }

    std::unordered_map<std::uint64_t, EntityState> states_;
};

} // namespace psycoop
