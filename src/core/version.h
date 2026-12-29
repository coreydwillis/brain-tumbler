#pragma once

// The versions are compiled into version.cpp only. Each test build has its own (scripts/label_build.py), and
// a macro in a header would make every file that includes it compile again.

namespace psycoop {

const char* app_version();         // 2.1.5, or 2.1.5-alpha.0+128.7120afe in a test build
const char* multiplayer_version(); // 1.17.0

} // namespace psycoop
