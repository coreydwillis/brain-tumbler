#pragma once

#include <array>

namespace psycoop {

// Psychonauts has three binding slots for each of its 21 actions.
// Use an unoccupied keyboard input, and put the original slot back on exit.
struct WebPunchBinding {
    static constexpr int kAttack = 5;
    static constexpr int kActions = 21;
    static constexpr int kSlots = 3;
    int slot = -1;
    int original = 0;
    char key = 0;

    template <typename Adapter>
    bool enable(Adapter& adapter) {
        if (slot >= 0) return true;
        std::array<bool, 256> used{};
        std::array<int, kSlots> attack{};
        for (int action = 0; action < kActions; ++action) {
            for (int s = 0; s < kSlots; ++s) {
                const int input = adapter.get_input_binding(action, s);
                if (input < 0) return false;
                if (input < static_cast<int>(used.size())) used[input] = true;
                if (action == kAttack) attack[s] = input;
            }
        }
        // Prefer an empty slot. Keep gamepad bindings intact.
        int chosen = -1;
        for (int s = 0; s < kSlots; ++s) if (attack[s] == 0) { chosen = s; break; }
        if (chosen < 0) {
            for (int s = 0; s < kSlots; ++s) {
                if (attack[s] > 0 && attack[s] < 0x110) { chosen = s; break; }
            }
        }
        if (chosen < 0) return false;
        struct Candidate { char label; int input; };
        constexpr Candidate candidates[] = {{'B', 0x30}, {'G', 0x22}, {'H', 0x23}, {'J', 0x24}, {'K', 0x25}, {'L', 0x26}};
        for (const auto candidate : candidates) {
            if (used[candidate.input]) continue;
            if (!adapter.set_input_binding(kAttack, candidate.input, chosen)) return false;
            slot = chosen;
            original = attack[chosen];
            key = candidate.label;
            return true;
        }
        return false;
    }

    template <typename Adapter>
    void restore(Adapter& adapter) {
        if (slot < 0) return;
        if (adapter.set_input_binding(kAttack, original, slot)) *this = {};
    }
};

} // namespace psycoop
