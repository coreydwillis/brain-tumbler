#pragma once

namespace psycoop {

// Tracks whether the current level was entered in the story or in another mode.
class ModeLevelTransition {
public:
    enum class Change { None, LeaveStory, ReturnToStory };

    bool needs_change(bool coop) const { return seen_ && coop != coop_; }

    Change observe(bool coop, bool playable) {
        if (!playable) return Change::None;
        if (!seen_) {
            seen_ = true;
            coop_ = coop;
            return Change::None;
        }
        if (coop == coop_) return Change::None;
        coop_ = coop;
        return coop ? Change::ReturnToStory : Change::LeaveStory;
    }

    void reset() { seen_ = false; }

private:
    bool seen_ = false;
    bool coop_ = true;
};

} // namespace psycoop
