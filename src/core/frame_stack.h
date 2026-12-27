#pragma once

#include <cstddef>
#include <cstdint>
#include <thread>
#include <utility>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace psycoop {

// The game gives each of its scripts a stack of 24 KB. When a script plays a movie, the movie's frames are
// drawn from there. That's too little for a tick, which would write over whatever lies below it.

inline bool is_on_stack(const void* here, const void* lowest, const void* top) {
    const auto at = reinterpret_cast<std::uintptr_t>(here);
    return at >= reinterpret_cast<std::uintptr_t>(lowest) && at < reinterpret_cast<std::uintptr_t>(top);
}

#if defined(_WIN32)
// Whether this runs on the stack that Windows gave the thread
inline bool on_this_threads_stack() {
    const char here = 0;
    const auto* tib = reinterpret_cast<const NT_TIB*>(NtCurrentTeb());
    return is_on_stack(&here, tib->StackLimit, tib->StackBase);
}
#endif

// The same question on Linux and Mac, answered from where the first frame ran. The thread's own stack is
// at most 8 MB there, and other memory is much farther away.
class FirstFrameStack {
public:
    explicit FirstFrameStack(const void* here) : first_(reinterpret_cast<std::uintptr_t>(here)) {}

    bool is_here(const void* here) const {
        const auto at = reinterpret_cast<std::uintptr_t>(here);
        return (at > first_ ? at - first_ : first_ - at) < kFar;
    }

private:
    static constexpr std::uintptr_t kFar = 16 * 1024 * 1024;
    std::uintptr_t first_;
};

// Runs `work` on a full stack and waits for it, so nothing else happens meanwhile
template <class Work>
void with_room_to_run(Work&& work) {
    std::thread(std::forward<Work>(work)).join();
}

// How often the network is looked after while a script's movie plays
constexpr float kScriptMovieTickSec = 0.05f;

} // namespace psycoop
