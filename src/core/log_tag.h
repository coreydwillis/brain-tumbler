#pragma once

#include "net/network_manager.h"

#include <atomic>
#include <ctime>
#include <string>

namespace psycoop {

inline std::string log_time(std::time_t when, const char* format = "%H:%M:%S") {
    char text[32] = {};
    const std::tm* local = std::localtime(&when);
    return local && std::strftime(text, sizeof(text), format, local) ? text : "";
}

// What starts each line of the log: the time, and whether this player hosts or joined. Hosting from the
// menu starts long after the log does, so it's looked up for each line.
class LogTag {
public:
    void set(NetworkRole role) { role_.store(role, std::memory_order_relaxed); }

    std::string text(const std::string& started_as, std::time_t when) const {
        const NetworkRole role = role_.load(std::memory_order_relaxed);
        return "[" + log_time(when) + " " + (role == NetworkRole::Host ? "host" : role == NetworkRole::Client ? "client" : started_as) + "] ";
    }

private:
    std::atomic<NetworkRole> role_{NetworkRole::Disconnected};
};

inline LogTag& log_tag() {
    static LogTag tag;
    return tag;
}

} // namespace psycoop
