#pragma once

#include <string>

namespace psycoop {

// Puts text on the system clipboard. False when it couldn't, such as on Linux without wl-copy, xclip or xsel.
bool copy_to_clipboard(const std::string& text);
// The text on the clipboard, or empty when there's none or it's longer than an invite could be
std::string read_clipboard();

} // namespace psycoop
