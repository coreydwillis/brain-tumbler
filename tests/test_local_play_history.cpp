#include "core/local_play_history.h"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>

using psycoop::LocalPlayHistory;

int main() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() / ("brain-history-test-" + std::to_string(stamp) + ".txt");
    LocalPlayHistory history;
    history.configure(path);
    assert(!history.enabled());
    assert(history.set_enabled(true));
    using Phase = LocalPlayHistory::Phase;
    history.observe("mental_race", 1, Phase::Active, true, nullptr, 2, 0, 0, 0);
    history.observe("mental_race", 1, Phase::Active, true, nullptr, 2, 10, 0, 0);
    history.observe("mental_race", 1, Phase::Ended, true, nullptr, 2, 10, 0, 0);
    const std::string winners = ",2,";
    history.observe("mental_race", 1, Phase::Ended, true, &winners, 2, 10, 0, 0);
    history.observe("mental_race", 1, Phase::Ended, true, &winners, 2, 10, 0, 0);
    auto t = history.totals("mental_race");
    assert(t.seconds == 2 && t.rounds == 1 && t.wins == 1);
    history.reset_observation();
    history.observe("mental_race", 1, Phase::Active, true, nullptr, 2, 0, 0, 0);
    history.observe("mental_race", 1, Phase::Ended, true, &winners, 2, 0, 0, 0);
    t = history.totals("mental_race");
    assert(t.seconds == 3 && t.rounds == 2 && t.wins == 2);
    for (int i = 0; i < 100; ++i)
        history.observe("boss_rush", 3, Phase::Active, true, nullptr, 2, 0, 0, 0);
    history.observe("boss_rush", 3, Phase::Other, false, nullptr, 2, 0, 0, 0);
    t = history.totals("boss_rush");
    assert(t.seconds == 60 && t.rounds == 0 && t.wins == 0);
    history.observe("coop", 4, Phase::Active, true, nullptr, 2, 0, 0, 0);
    history.observe("mental_race", 5, Phase::Active, false, nullptr, 2, 0, 0, 0);
    assert(history.set_enabled(false));
    LocalPlayHistory loaded;
    loaded.configure(path);
    assert(!loaded.enabled());
    t = loaded.totals();
    assert(t.seconds == 63 && t.rounds == 2 && t.wins == 2);
    assert(loaded.clear());
    loaded.configure(path);
    t = loaded.totals();
    assert(t.seconds == 0 && t.rounds == 0 && t.wins == 0);
    std::error_code ec;
    std::filesystem::remove(path, ec);
}
