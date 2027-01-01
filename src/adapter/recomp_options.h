#pragma once

// The launcher's options in Recomp: the picture, the framerate, the camera, gameplay options, fixes and leftover levels. The Windows
// game gets the same ones from its graphics library (native/windows/d3d9_proxy.cpp), and both use the code in
// native/shared. Recomp itself does what only needs its drawing, such as anti-aliasing.

#include "adapter/recomp_plugin.h"

#include <cstdint>

namespace psycoop::recomp_options {

// Reads them from the environment. In multiplayer the host decides about gameplay, so those wait until it stops.
void load(const RecompHost* host);

// Once per frame(1)
void frame();
void apply_smart_camera(bool enabled);
void pace();

// For RecompHost::choose
std::uint32_t choices();

// For RecompPlugin::before
int before(std::uint32_t function, std::uint32_t object);

// What a controller holds, in XInput's buttons. Both sticks pressed in leave a leftover level.
void pad(std::uint32_t index, bool connected, std::uint16_t buttons);

// While a leftover level runs, nothing is saved
bool keeps_saves();
bool is_save(const char* path);

} // namespace psycoop::recomp_options
