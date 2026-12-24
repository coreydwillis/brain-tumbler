#include "ui/clipboard.h"

#include <cstddef>

#ifdef _WIN32
#include <windows.h>

#include <cstring>
#else
#include <csignal>
#include <cstdio>
#endif

namespace psycoop {

namespace {
constexpr std::size_t kMaxRead = 512;

#ifndef _WIN32
#ifdef __APPLE__
// These run on the game's thread. macOS has no timeout command, so perl sets an alarm that carries over to
// the tool and ends it after a second if it hangs.
constexpr const char* kCopy = "exec /usr/bin/perl -e 'alarm 1; exec @ARGV' /usr/bin/pbcopy";
constexpr const char* kPaste = "exec /usr/bin/perl -e 'alarm 1; exec @ARGV' /usr/bin/pbpaste 2>/dev/null";
#else
// Without LD_PRELOAD, so the tools don't load multiplayer too. When none works, the text is still read, so
// writing it can't fail halfway.
// These run on the game's thread. wl-copy, xclip and xsel go to the background once they have the text,
// and the time limit is for one that hangs, such as when the display doesn't answer.
constexpr const char* kCopy =
    "unset LD_PRELOAD; "
    "if [ -n \"$WAYLAND_DISPLAY\" ] && command -v wl-copy >/dev/null; then exec timeout 1 wl-copy >/dev/null 2>&1; "
    "elif command -v xclip >/dev/null; then exec timeout 1 xclip -selection clipboard >/dev/null 2>&1; "
    "elif command -v xsel >/dev/null; then exec timeout 1 xsel -ib >/dev/null 2>&1; fi; cat >/dev/null; exit 1";
constexpr const char* kPaste =
    "unset LD_PRELOAD; "
    "if [ -n \"$WAYLAND_DISPLAY\" ] && command -v wl-paste >/dev/null; then exec timeout 1 wl-paste -n 2>/dev/null; "
    "elif command -v xclip >/dev/null; then exec timeout 1 xclip -selection clipboard -o 2>/dev/null; "
    "elif command -v xsel >/dev/null; then exec timeout 1 xsel -ob 2>/dev/null; fi";
#endif
#endif
} // namespace

#ifdef _WIN32

bool copy_to_clipboard(const std::string& text) {
    if (!OpenClipboard(nullptr)) return false;
    bool ok = false;
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1)) {
        if (void* to = GlobalLock(mem)) {
            std::memcpy(to, text.c_str(), text.size() + 1);
            GlobalUnlock(mem);
            EmptyClipboard();
            ok = SetClipboardData(CF_TEXT, mem) != nullptr; // the clipboard owns it now
        }
        if (!ok) GlobalFree(mem);
    }
    CloseClipboard();
    return ok;
}

std::string read_clipboard() {
    std::string out;
    if (!OpenClipboard(nullptr)) return out;
    if (HANDLE mem = GetClipboardData(CF_TEXT)) {
        if (const char* from = static_cast<const char*>(GlobalLock(mem))) {
            const std::size_t size = GlobalSize(mem);
            std::size_t n = 0;
            while (n < size && n <= kMaxRead && from[n] != '\0') ++n;
            if (n <= kMaxRead) out.assign(from, n);
            GlobalUnlock(mem);
        }
    }
    CloseClipboard();
    return out;
}

#else

bool copy_to_clipboard(const std::string& text) {
    // A tool that stops early must not end the game with it
    const auto old = std::signal(SIGPIPE, SIG_IGN);
    bool ok = false;
    if (FILE* p = popen(kCopy, "w")) {
        const bool wrote = std::fwrite(text.data(), 1, text.size(), p) == text.size();
        ok = pclose(p) == 0 && wrote;
    }
    std::signal(SIGPIPE, old);
    return ok;
}

std::string read_clipboard() {
    std::string out;
    FILE* p = popen(kPaste, "r");
    if (!p) return out;
    char buf[256];
    std::size_t n = 0;
    while (out.size() <= kMaxRead && (n = std::fread(buf, 1, sizeof(buf), p)) > 0) out.append(buf, n);
    pclose(p);
    return out.size() <= kMaxRead ? out : std::string();
}

#endif

} // namespace psycoop
