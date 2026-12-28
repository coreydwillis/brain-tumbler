#pragma once

// The Show Framerate setting in multiplayer. Both overlays show it in front of the status at the top left, and
// count with the same code as single player (psyframerate.h), so the number is the same in both.

#include "../../brain-tumbler/native/shared/psyframerate.h"
#include "core/multiplayer_switch.h"

#include <chrono>
#include <cstdlib>
#include <string>

namespace psycoop {

class Framerate {
public:
    void set_shown(bool shown) { shown_ = shown; }

    // Call once for each frame that's shown. The number to show, or 0 for none.
    int count_frame() { return count_frame(std::chrono::steady_clock::now()); }
    int count_frame(std::chrono::steady_clock::time_point now) {
        if (!shown_ || starts_asleep()) return 0;   // asleep, single player shows it
        return psyfps_frame(&rate_, std::chrono::duration<double>(now.time_since_epoch()).count());
    }

    static std::string text(int fps) {
        char out[16];
        return psyfps_text(out, sizeof(out), fps);
    }

private:
    // The launcher's Show Framerate switch
    static bool wanted() {
#ifdef _MSC_VER
        char* value = nullptr;
        std::size_t size = 0;
        const bool on = _dupenv_s(&value, &size, "PSY_GFX_SHOW_FPS") == 0 && value && std::string(value) == "1";
        std::free(value);
        return on;
#else
        const char* value = std::getenv("PSY_GFX_SHOW_FPS");
        return value && std::string(value) == "1";
#endif
    }

    bool shown_ = wanted();
    PsyFramerate rate_{};
};

} // namespace psycoop
