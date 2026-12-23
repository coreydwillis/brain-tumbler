#pragma once

// Shows the other players in the menu as characters on the brain (issue #135). They use the same models
// as players in a game, with no collision. The menu's doors only ever watch the player's own Raz.

#include "adapter/engine_adapter.h"
#include "mods/character_registry.h"
#include "net/menu_players.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace psycoop {

class MenuCrowd {
public:
    // Call every frame on the brain
    void show(const std::vector<MenuPerson>& people, float dt, EngineAdapter& adapter) {
        for (Slot& s : slots_) {
            const bool there = std::any_of(people.begin(), people.end(), [&](const MenuPerson& p) { return p.id == s.id; });
            if (!s.id.empty() && !there) remove(s, adapter);
        }
        for (const MenuPerson& p : people) {
            const auto def = CharacterRegistry::find_by_short_name(p.character);
            auto slot = std::find_if(slots_.begin(), slots_.end(), [&](const Slot& s) { return s.id == p.id; });
            if (!def) { // from a newer version
                if (slot != slots_.end()) remove(*slot, adapter);
                continue;
            }
            if (slot == slots_.end()) slot = std::find_if(slots_.begin(), slots_.end(), [](const Slot& s) { return s.id.empty(); });
            if (slot == slots_.end()) continue;
            Slot& s = *slot;
            const std::uint8_t index = index_of(s);
            if (s.id.empty() || s.at.character != def->id) {
                if (!s.id.empty()) remove(s, adapter);
                if (!adapter.ensure_remote_puppet(index, def->id)) continue;
                s.id = p.id;
                s.at = p.state;
            }
            if (s.name != p.name) {
                s.name = p.name;
                adapter.set_remote_puppet_name(index, p.name);
            }
            // Positions arrive about four times a second, so glide towards the newest one
            const float k = std::min(1.0f, dt * 7.0f);
            const auto glide = [&](float& from, float to) { from += (to - from) * k; };
            const auto turn = [&](float& from, float to) { from += std::remainder(to - from, 360.0f) * k; };
            const float dx = p.state.position.x - s.at.position.x;
            const float dy = p.state.position.y - s.at.position.y;
            const float dz = p.state.position.z - s.at.position.z;
            if (dx * dx + dy * dy + dz * dz > 1000.0f * 1000.0f) s.at.position = p.state.position;
            glide(s.at.position.x, p.state.position.x);
            glide(s.at.position.y, p.state.position.y);
            glide(s.at.position.z, p.state.position.z);
            turn(s.at.rotation_deg.x, p.state.rotation_deg.x);
            turn(s.at.rotation_deg.y, p.state.rotation_deg.y);
            turn(s.at.rotation_deg.z, p.state.rotation_deg.z);
            s.at.anim_name = p.state.anim_name;
            s.at.character = def->id;
            adapter.update_remote_puppet(index, s.at);
        }
    }
    // `spawned` is false when the level they were in is already gone, and they went with it
    void clear(EngineAdapter& adapter, bool spawned = true) {
        for (Slot& s : slots_) {
            if (s.id.empty()) continue;
            if (spawned) remove(s, adapter);
            else s = Slot{};
        }
    }

private:
    struct Slot {
        std::string id;
        std::string name;
        PlayerState at;
    };
    std::uint8_t index_of(const Slot& s) const { return static_cast<std::uint8_t>(1 + (&s - slots_.data())); }
    void remove(Slot& s, EngineAdapter& adapter) {
        adapter.despawn_remote_puppet(index_of(s));
        s = Slot{};
    }
    std::array<Slot, MenuPlayers::kShown> slots_;
};

} // namespace psycoop
